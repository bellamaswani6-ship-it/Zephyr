#include "mqtt_session.h"
#include "mqtt_packet.h"

#include <errno.h>

#define PKT_MAX  320U      /* CONNECT / PUBLISH build buffer */
#define ACK_MAX  16U

const char *mqtt_stage_name(enum mqtt_stage s)
{
	switch (s) {
	case MQTT_STAGE_OPEN:    return "open";
	case MQTT_STAGE_CONNECT: return "connect";
	case MQTT_STAGE_CONNACK: return "connack";
	case MQTT_STAGE_PUBLISH: return "publish";
	case MQTT_STAGE_PUBACK:  return "puback";
	case MQTT_STAGE_DONE:    return "done";
	default:                 return "?";
	}
}

uint16_t mqtt_next_packet_id(uint16_t *counter)
{
	(*counter)++;
	if (*counter == 0U) {
		*counter = 1U;
	}
	return *counter;
}

/* Read from the transport until `decode` stops asking for more bytes. */
typedef int (*decode_fn)(const uint8_t *buf, size_t len, void *out);

static int dec_connack(const uint8_t *b, size_t n, void *out)
{
	return mqtt_decode_connack(b, n, (uint8_t *)out, NULL);
}

static int dec_puback(const uint8_t *b, size_t n, void *out)
{
	return mqtt_decode_puback(b, n, (uint16_t *)out);
}

static int wait_packet(const struct mqtt_transport *t, int32_t timeout_ms,
		       decode_fn dec, void *out)
{
	uint8_t rx[ACK_MAX];
	size_t have = 0U;

	for (int guard = 0; guard < 8; guard++) {
		int n = t->recv(t->ctx, rx + have, sizeof(rx) - have, timeout_ms);

		if (n < 0) {
			return n;
		}
		if (n == 0) {
			return -ETIMEDOUT;
		}
		have += (size_t)n;

		int r = dec(rx, have, out);

		if (r == 0) {
			return 0;
		}
		if (r == -EBADMSG) {
			return -EPROTO;
		}
		/* -EAGAIN: need more bytes */
		if (have >= sizeof(rx)) {
			return -EPROTO;
		}
	}
	return -ETIMEDOUT;
}

int mqtt_publish_once(const struct mqtt_transport *t,
		      const struct mqtt_session_cfg *cfg,
		      const char *topic, const uint8_t *payload, size_t len,
		      bool retain, uint16_t *packet_id_counter,
		      enum mqtt_stage *stage)
{
	uint8_t pkt[PKT_MAX];
	enum mqtt_stage st = MQTT_STAGE_OPEN;
	int n, ret;

	if ((t == NULL) || (cfg == NULL) || (topic == NULL) ||
	    (packet_id_counter == NULL) || (t->open == NULL) || (t->send == NULL) ||
	    (t->recv == NULL) || (t->close == NULL)) {
		return -EINVAL;
	}

	/* Build both packets first: nothing is sent if they do not fit. */
	struct mqtt_connect c = {
		.client_id = cfg->client_id,
		.username = cfg->username,
		.password = cfg->password,
		.keepalive_s = cfg->keepalive_s,
		.clean_session = true,
	};
	struct mqtt_publish p = {
		.topic = topic,
		.payload = payload,
		.payload_len = len,
		.qos = 1U,
		.retain = retain,
		.dup = false,
		.packet_id = 0U,
	};
	uint8_t pub[PKT_MAX];
	int pub_len;
	uint16_t pid = mqtt_next_packet_id(packet_id_counter);

	p.packet_id = pid;
	pub_len = mqtt_encode_publish(pub, sizeof(pub), &p);
	if (pub_len < 0) {
		if (stage != NULL) {
			*stage = MQTT_STAGE_PUBLISH;
		}
		return pub_len;
	}
	n = mqtt_encode_connect(pkt, sizeof(pkt), &c);
	if (n < 0) {
		if (stage != NULL) {
			*stage = MQTT_STAGE_CONNECT;
		}
		return n;
	}

	ret = t->open(t->ctx, cfg->host, cfg->port);
	if (ret < 0) {
		goto out;
	}

	st = MQTT_STAGE_CONNECT;
	ret = t->send(t->ctx, pkt, (size_t)n);
	if (ret < 0) {
		goto close_out;
	}

	st = MQTT_STAGE_CONNACK;
	{
		uint8_t rc = 0xFFU;

		ret = wait_packet(t, cfg->timeout_ms, dec_connack, &rc);
		if (ret < 0) {
			goto close_out;
		}
		if (rc != MQTT_CONNACK_ACCEPTED) {
			ret = -ECONNREFUSED;
			goto close_out;
		}
	}

	st = MQTT_STAGE_PUBLISH;
	ret = t->send(t->ctx, pub, (size_t)pub_len);
	if (ret < 0) {
		goto close_out;
	}

	st = MQTT_STAGE_PUBACK;
	{
		uint16_t acked = 0U;

		ret = wait_packet(t, cfg->timeout_ms, dec_puback, &acked);
		if (ret < 0) {
			goto close_out;
		}
		if (acked != pid) {
			ret = -EPROTO;
			goto close_out;
		}
	}

	st = MQTT_STAGE_DONE;
	ret = 0;

close_out:
	/* polite shutdown; failures here do not matter */
	{
		int dn = mqtt_encode_disconnect(pkt, sizeof(pkt));

		if ((ret == 0) && (dn > 0)) {
			(void)t->send(t->ctx, pkt, (size_t)dn);
		}
	}
	t->close(t->ctx);
out:
	if (stage != NULL) {
		*stage = st;
	}
	return ret;
}
