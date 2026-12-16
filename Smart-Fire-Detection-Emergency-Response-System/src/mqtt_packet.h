#ifndef MQTT_PACKET_H
#define MQTT_PACKET_H

/*
 * Minimal MQTT 3.1.1 packet encoder/decoder (OASIS standard), enough to talk
 * to a Mosquitto broker: CONNECT, PUBLISH (QoS 0/1), DISCONNECT and to read
 * CONNACK / PUBACK. No hardware or RTOS dependencies -> easy to test on the host.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MQTT_PKT_CONNECT     1
#define MQTT_PKT_CONNACK     2
#define MQTT_PKT_PUBLISH     3
#define MQTT_PKT_PUBACK      4
#define MQTT_PKT_DISCONNECT 14

/* CONNACK return codes */
#define MQTT_CONNACK_ACCEPTED            0
#define MQTT_CONNACK_BAD_PROTOCOL        1
#define MQTT_CONNACK_ID_REJECTED         2
#define MQTT_CONNACK_SERVER_UNAVAILABLE  3
#define MQTT_CONNACK_BAD_CREDENTIALS     4
#define MQTT_CONNACK_NOT_AUTHORIZED      5

struct mqtt_connect {
	const char *client_id;
	const char *username;     /* NULL or "" = no authentication */
	const char *password;     /* NULL or "" = none (needs a username) */
	uint16_t    keepalive_s;
	bool        clean_session;
};

struct mqtt_publish {
	const char    *topic;     /* no '+' / '#' wildcards */
	const uint8_t *payload;
	size_t         payload_len;
	uint8_t        qos;       /* 0 or 1 */
	bool           retain;
	bool           dup;
	uint16_t       packet_id; /* required (non-zero) for QoS 1 */
};

/* "Remaining length" variable-byte integer (1..4 bytes). */
int mqtt_varint_encode(uint32_t value, uint8_t out[4]);          /* bytes used or -EINVAL */
int mqtt_varint_decode(const uint8_t *in, size_t len,
		       uint32_t *value, size_t *nbytes);          /* 0, -EAGAIN, -EBADMSG */

/* Encoders return the packet length, or -EINVAL / -EMSGSIZE. */
int mqtt_encode_connect(uint8_t *buf, size_t size, const struct mqtt_connect *c);
int mqtt_encode_publish(uint8_t *buf, size_t size, const struct mqtt_publish *p);
int mqtt_encode_disconnect(uint8_t *buf, size_t size);

/* Decoders: 0 on success, -EAGAIN if more bytes are needed, -EBADMSG if the
 * bytes are not that packet. */
int mqtt_decode_connack(const uint8_t *buf, size_t len, uint8_t *return_code,
			bool *session_present);
int mqtt_decode_puback(const uint8_t *buf, size_t len, uint16_t *packet_id);

const char *mqtt_connack_text(uint8_t return_code);

#endif
