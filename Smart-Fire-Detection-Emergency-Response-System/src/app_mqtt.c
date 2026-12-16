#include "app_mqtt.h"
#include "app_config.h"
#include "esp8266_at.h"
#include "mqtt_session.h"
#include "mqtt_packet.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <errno.h>
#include <string.h>

LOG_MODULE_REGISTER(app_mqtt, LOG_LEVEL_INF);

/* ---- ESP8266 AT driver as an MQTT byte-stream transport ---- */
static int tp_open(void *ctx, const char *host, uint16_t port)
{
	ARG_UNUSED(ctx);
	return esp8266_tcp_open(host, port);
}

static int tp_send(void *ctx, const uint8_t *d, size_t n)
{
	ARG_UNUSED(ctx);
	return esp8266_tcp_write(d, n);
}

static int tp_recv(void *ctx, uint8_t *b, size_t max, int32_t to)
{
	ARG_UNUSED(ctx);
	return esp8266_tcp_read(b, max, to);
}

static void tp_close(void *ctx)
{
	ARG_UNUSED(ctx);
	esp8266_tcp_close();
}

static const struct mqtt_transport esp_transport = {
	.ctx = NULL,
	.open = tp_open,
	.send = tp_send,
	.recv = tp_recv,
	.close = tp_close,
};

static bool esp_ready;

static int link_up_locked(void);

int app_mqtt_link_up(void)
{
	int ret;

	esp8266_lock();
	ret = link_up_locked();
	esp8266_unlock();
	return ret;
}

static int link_up_locked(void)
{
	int ret;

	if (!esp_ready) {
		ret = esp8266_init();
		if (ret < 0) {
			LOG_ERR("ESP8266 not ready (%d)", ret);
			return ret;
		}
		esp_ready = true;
	}
	if (!esp8266_is_joined()) {
		ret = esp8266_join_ap(WIFI_SSID, WIFI_PASSWORD);
		if (ret < 0) {
			LOG_ERR("cannot join Wi-Fi \"%s\" (%d) - check WIFI_SSID / WIFI_PASSWORD "
				"in app_config.h (2.4 GHz network only)", WIFI_SSID, ret);
			return ret;
		}
		LOG_INF("Wi-Fi connected");
	}
	return 0;
}

static int publish_locked(const struct alert_msg *m);

int app_mqtt_publish_alert(const struct alert_msg *m)
{
	int ret;

	esp8266_lock();   /* the whole CONNECT -> PUBLISH -> PUBACK -> DISCONNECT session */
	ret = publish_locked(m);
	esp8266_unlock();
	return ret;
}

static int publish_locked(const struct alert_msg *m)
{
	static uint16_t packet_id;      /* survives between calls */
	char topic[64];
	char text[128];
	enum mqtt_stage stage = MQTT_STAGE_OPEN;
	int n, ret;

	const struct mqtt_session_cfg cfg = {
		.host = MQTT_BROKER_IP,
		.port = MQTT_BROKER_PORT,
		.client_id = MQTT_CLIENT_ID,
		.username = MQTT_USERNAME,
		.password = MQTT_PASSWORD,
		.keepalive_s = MQTT_KEEPALIVE_S,
		.timeout_ms = MQTT_TIMEOUT_MS,
	};

	n = alert_build_topic(topic, sizeof(topic), MQTT_TOPIC_PREFIX,
			      ROOM_BLOCK_ID, ROOM_NUMBER, "alert");
	if (n < 0) {
		LOG_ERR("bad topic: %d", n);
		return n;
	}
	n = alert_format_text(text, sizeof(text), m, ROOM_BLOCK_ID, ROOM_NUMBER);
	if (n < 0) {
		LOG_ERR("cannot format alert text: %d", n);
		return n;
	}

	LOG_INF("MQTT publish %s: %s", topic, text);
	ret = mqtt_publish_once(&esp_transport, &cfg, topic,
				(const uint8_t *)text, (size_t)n,
				false, &packet_id, &stage);
	if (ret == 0) {
		LOG_INF("broker acknowledged (PUBACK id=%u)", (unsigned int)packet_id);
	} else if (stage == MQTT_STAGE_OPEN) {
		/* the TCP connection itself failed: nothing is listening / not reachable */
		LOG_ERR("cannot reach the broker at %s:%u - is Mosquitto running, on the same "
			"network as the ESP8266, and port %u open in the PC firewall?",
			MQTT_BROKER_IP, (unsigned int)MQTT_BROKER_PORT, (unsigned int)MQTT_BROKER_PORT);
	} else if (ret == -ECONNREFUSED) {
		/* TCP is fine, the broker answered CONNACK with an error code */
		LOG_ERR("broker rejected the login (stage %s) - check MQTT_USERNAME / "
			"MQTT_PASSWORD and the mosquitto ACL", mqtt_stage_name(stage));
	} else {
		LOG_ERR("MQTT publish failed at stage %s: %d", mqtt_stage_name(stage), ret);
	}
	return ret;
}

int app_mqtt_deliver(const struct alert_msg *m)
{
	int ret = -EIO;

	for (int attempt = 1; attempt <= ALERT_SEND_RETRIES; attempt++) {
		esp8266_lock();   /* one attempt = link-up + publish (+ recovery) as one unit */
		ret = app_mqtt_link_up();
		if (ret == 0) {
			ret = app_mqtt_publish_alert(m);
			if (ret == 0) {
				esp8266_unlock();
				return 0;
			}
		}

		LOG_WRN("DANGER #%u: attempt %d/%d failed (%d)", (unsigned int)m->seq,
			attempt, ALERT_SEND_RETRIES, ret);

		esp8266_drop_join();
		if ((ret == -ENODEV) || (ret == -ETIMEDOUT)) {
			esp_ready = false;
		}
		esp8266_unlock();
		if (attempt < ALERT_SEND_RETRIES) {
			k_sleep(K_SECONDS(attempt));
		}
	}
	return ret;
}
