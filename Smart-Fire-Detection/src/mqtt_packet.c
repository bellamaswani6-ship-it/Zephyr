#include "mqtt_packet.h"

#include <errno.h>
#include <string.h>

#define MQTT_VARINT_MAX 268435455UL

int mqtt_varint_encode(uint32_t value, uint8_t out[4])
{
	int n = 0;

	if (value > MQTT_VARINT_MAX) {
		return -EINVAL;
	}
	do {
		uint8_t b = (uint8_t)(value % 128U);

		value /= 128U;
		if (value > 0U) {
			b |= 0x80U;
		}
		out[n++] = b;
	} while (value > 0U);
	return n;
}

int mqtt_varint_decode(const uint8_t *in, size_t len, uint32_t *value, size_t *nbytes)
{
	uint32_t v = 0U;
	uint32_t mult = 1U;

	for (size_t i = 0U; i < 4U; i++) {
		if (i >= len) {
			return -EAGAIN;
		}
		v += (uint32_t)(in[i] & 0x7FU) * mult;
		if ((in[i] & 0x80U) == 0U) {
			*value = v;
			*nbytes = i + 1U;
			return 0;
		}
		mult *= 128U;
	}
	return -EBADMSG;   /* 4 continuation bytes: malformed */
}

/* ---- small writer helper ---- */
struct wr {
	uint8_t *p;
	size_t   size;
	size_t   pos;
	bool     overflow;
};

static void put_u8(struct wr *w, uint8_t v)
{
	if (w->pos < w->size) {
		w->p[w->pos] = v;
	} else {
		w->overflow = true;
	}
	w->pos++;
}

static void put_u16(struct wr *w, uint16_t v)
{
	put_u8(w, (uint8_t)(v >> 8));
	put_u8(w, (uint8_t)(v & 0xFFU));
}

static void put_bytes(struct wr *w, const uint8_t *d, size_t n)
{
	for (size_t i = 0U; i < n; i++) {
		put_u8(w, d[i]);
	}
}

static int put_str(struct wr *w, const char *s)
{
	size_t n = strlen(s);

	if (n > 0xFFFFU) {
		return -EINVAL;
	}
	put_u16(w, (uint16_t)n);
	put_bytes(w, (const uint8_t *)s, n);
	return 0;
}

static bool nonempty(const char *s)
{
	return (s != NULL) && (s[0] != '\0');
}

static int finish(struct wr *w)
{
	if (w->overflow) {
		return -EMSGSIZE;
	}
	return (int)w->pos;
}

int mqtt_encode_connect(uint8_t *buf, size_t size, const struct mqtt_connect *c)
{
	uint8_t flags = 0U;
	uint8_t vi[4];
	size_t rem;
	struct wr w = { .p = buf, .size = size };
	int vn;

	if ((buf == NULL) || (c == NULL) || (c->client_id == NULL)) {
		return -EINVAL;
	}
	if ((c->client_id[0] == '\0') && !c->clean_session) {
		return -EINVAL;     /* [MQTT-3.1.3-8] */
	}
	if (!nonempty(c->username) && nonempty(c->password)) {
		return -EINVAL;     /* password without user name is illegal in 3.1.1 */
	}

	if (c->clean_session) {
		flags |= 0x02U;
	}
	if (nonempty(c->username)) {
		flags |= 0x80U;
	}
	if (nonempty(c->password)) {
		flags |= 0x40U;
	}

	/* variable header (10) + client id + [user] + [password] */
	rem = 10U + 2U + strlen(c->client_id);
	if (flags & 0x80U) {
		rem += 2U + strlen(c->username);
	}
	if (flags & 0x40U) {
		rem += 2U + strlen(c->password);
	}

	vn = mqtt_varint_encode((uint32_t)rem, vi);
	if (vn < 0) {
		return vn;
	}

	put_u8(&w, (MQTT_PKT_CONNECT << 4));
	put_bytes(&w, vi, (size_t)vn);
	put_u16(&w, 4U);
	put_bytes(&w, (const uint8_t *)"MQTT", 4U);
	put_u8(&w, 4U);                       /* protocol level 3.1.1 */
	put_u8(&w, flags);
	put_u16(&w, c->keepalive_s);
	if (put_str(&w, c->client_id) < 0) {
		return -EINVAL;
	}
	if ((flags & 0x80U) && (put_str(&w, c->username) < 0)) {
		return -EINVAL;
	}
	if ((flags & 0x40U) && (put_str(&w, c->password) < 0)) {
		return -EINVAL;
	}
	return finish(&w);
}

int mqtt_encode_publish(uint8_t *buf, size_t size, const struct mqtt_publish *p)
{
	uint8_t vi[4];
	size_t tlen, rem;
	struct wr w = { .p = buf, .size = size };
	int vn;

	if ((buf == NULL) || (p == NULL) || (p->topic == NULL) ||
	    ((p->payload == NULL) && (p->payload_len > 0U))) {
		return -EINVAL;
	}
	tlen = strlen(p->topic);
	if ((tlen == 0U) || (tlen > 0xFFFFU) ||
	    (strchr(p->topic, '#') != NULL) || (strchr(p->topic, '+') != NULL)) {
		return -EINVAL;
	}
	if (p->qos > 1U) {
		return -EINVAL;
	}
	if ((p->qos == 1U) && (p->packet_id == 0U)) {
		return -EINVAL;     /* [MQTT-2.3.1-1] */
	}

	rem = 2U + tlen + ((p->qos > 0U) ? 2U : 0U) + p->payload_len;
	vn = mqtt_varint_encode((uint32_t)rem, vi);
	if (vn < 0) {
		return vn;
	}

	put_u8(&w, (uint8_t)((MQTT_PKT_PUBLISH << 4) |
			     (p->dup ? 0x08U : 0U) |
			     (p->qos << 1) |
			     (p->retain ? 0x01U : 0U)));
	put_bytes(&w, vi, (size_t)vn);
	put_u16(&w, (uint16_t)tlen);
	put_bytes(&w, (const uint8_t *)p->topic, tlen);
	if (p->qos > 0U) {
		put_u16(&w, p->packet_id);
	}
	put_bytes(&w, p->payload, p->payload_len);
	return finish(&w);
}

int mqtt_encode_disconnect(uint8_t *buf, size_t size)
{
	if (buf == NULL) {
		return -EINVAL;
	}
	if (size < 2U) {
		return -EMSGSIZE;
	}
	buf[0] = (MQTT_PKT_DISCONNECT << 4);
	buf[1] = 0x00U;
	return 2;
}

int mqtt_decode_connack(const uint8_t *buf, size_t len, uint8_t *return_code,
			bool *session_present)
{
	if ((buf == NULL) || (return_code == NULL)) {
		return -EINVAL;
	}
	if (len < 1U) {
		return -EAGAIN;
	}
	if (buf[0] != (MQTT_PKT_CONNACK << 4)) {
		return -EBADMSG;
	}
	if (len < 2U) {
		return -EAGAIN;
	}
	if (buf[1] != 2U) {
		return -EBADMSG;
	}
	if (len < 4U) {
		return -EAGAIN;
	}
	if ((buf[2] & 0xFEU) != 0U) {
		return -EBADMSG;
	}
	if (session_present != NULL) {
		*session_present = (buf[2] & 0x01U) != 0U;
	}
	*return_code = buf[3];
	return 0;
}

int mqtt_decode_puback(const uint8_t *buf, size_t len, uint16_t *packet_id)
{
	if ((buf == NULL) || (packet_id == NULL)) {
		return -EINVAL;
	}
	if (len < 1U) {
		return -EAGAIN;
	}
	if (buf[0] != (MQTT_PKT_PUBACK << 4)) {
		return -EBADMSG;
	}
	if (len < 2U) {
		return -EAGAIN;
	}
	if (buf[1] != 2U) {
		return -EBADMSG;
	}
	if (len < 4U) {
		return -EAGAIN;
	}
	*packet_id = (uint16_t)(((uint16_t)buf[2] << 8) | buf[3]);
	return 0;
}

const char *mqtt_connack_text(uint8_t rc)
{
	switch (rc) {
	case MQTT_CONNACK_ACCEPTED:           return "accepted";
	case MQTT_CONNACK_BAD_PROTOCOL:       return "unacceptable protocol version";
	case MQTT_CONNACK_ID_REJECTED:        return "client id rejected";
	case MQTT_CONNACK_SERVER_UNAVAILABLE: return "server unavailable";
	case MQTT_CONNACK_BAD_CREDENTIALS:    return "bad user name or password";
	case MQTT_CONNACK_NOT_AUTHORIZED:     return "not authorized";
	default:                              return "unknown return code";
	}
}
