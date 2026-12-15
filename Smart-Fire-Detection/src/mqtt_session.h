#ifndef MQTT_SESSION_H
#define MQTT_SESSION_H

/*
 * One complete MQTT exchange over any byte-stream transport:
 *   open -> CONNECT -> CONNACK -> PUBLISH (QoS 1) -> PUBACK -> DISCONNECT -> close
 * The transport is a small function table, so the same code runs over the
 * ESP8266 AT driver on the board and over a mock / real socket on the host.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct mqtt_transport {
	void *ctx;
	int  (*open)(void *ctx, const char *host, uint16_t port);
	int  (*send)(void *ctx, const uint8_t *data, size_t len);        /* 0 or -errno */
	/* returns number of bytes (>0), -ETIMEDOUT, or another -errno */
	int  (*recv)(void *ctx, uint8_t *buf, size_t max, int32_t timeout_ms);
	void (*close)(void *ctx);
};

struct mqtt_session_cfg {
	const char *host;
	uint16_t    port;
	const char *client_id;
	const char *username;      /* NULL / "" = anonymous */
	const char *password;
	uint16_t    keepalive_s;
	int32_t     timeout_ms;    /* wait for CONNACK / PUBACK */
};

enum mqtt_stage {
	MQTT_STAGE_OPEN = 0,
	MQTT_STAGE_CONNECT,
	MQTT_STAGE_CONNACK,
	MQTT_STAGE_PUBLISH,
	MQTT_STAGE_PUBACK,
	MQTT_STAGE_DONE,
};

const char *mqtt_stage_name(enum mqtt_stage s);

/* Allocate the next packet id (1..65535, never 0). */
uint16_t mqtt_next_packet_id(uint16_t *counter);

/*
 * Publish one message with QoS 1 and wait for the broker's PUBACK.
 * Returns 0, -ECONNREFUSED (CONNACK != accepted), -EPROTO (unexpected reply),
 * or the transport's error. *stage (optional) reports where it stopped.
 * The transport is always closed again once it was opened.
 */
int mqtt_publish_once(const struct mqtt_transport *t,
		      const struct mqtt_session_cfg *cfg,
		      const char *topic, const uint8_t *payload, size_t len,
		      bool retain, uint16_t *packet_id_counter,
		      enum mqtt_stage *stage);

#endif
