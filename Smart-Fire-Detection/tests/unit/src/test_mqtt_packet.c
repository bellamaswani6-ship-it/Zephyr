#include <zephyr/ztest.h>
#include <string.h>
#include <errno.h>
#include "mqtt_packet.h"

ZTEST_SUITE(mqtt_packet, NULL, NULL, NULL, NULL, NULL);

#define EXPECT_BYTES(buf, n, ...)                                         \
	do {                                                              \
		static const uint8_t _e[] = { __VA_ARGS__ };              \
		zassert_equal((n), (int)sizeof(_e), "length %d != %d",    \
			      (int)(n), (int)sizeof(_e));                 \
		zassert_equal(memcmp((buf), _e, sizeof(_e)), 0, "bytes differ"); \
	} while (0)

/* ---- remaining length (spec 2.2.3 examples) ---- */
ZTEST(mqtt_packet, test_varint_encode_spec_vectors)
{
	uint8_t o[4];

	zassert_equal(mqtt_varint_encode(0, o), 1);        zassert_equal(o[0], 0x00);
	zassert_equal(mqtt_varint_encode(127, o), 1);      zassert_equal(o[0], 0x7F);
	zassert_equal(mqtt_varint_encode(128, o), 2);      zassert_equal(o[0], 0x80); zassert_equal(o[1], 0x01);
	zassert_equal(mqtt_varint_encode(16383, o), 2);    zassert_equal(o[0], 0xFF); zassert_equal(o[1], 0x7F);
	zassert_equal(mqtt_varint_encode(16384, o), 3);    zassert_equal(o[2], 0x01);
	zassert_equal(mqtt_varint_encode(268435455UL, o), 4);
	zassert_equal(mqtt_varint_encode(268435456UL, o), -EINVAL);
}

ZTEST(mqtt_packet, test_varint_roundtrip)
{
	static const uint32_t vals[] = { 0, 1, 127, 128, 321, 16383, 16384, 2097151, 2097152, 268435455UL };

	for (size_t i = 0; i < ARRAY_SIZE(vals); i++) {
		uint8_t o[4];
		uint32_t back = 0;
		size_t nb = 0;
		int n = mqtt_varint_encode(vals[i], o);

		zassert_ok(mqtt_varint_decode(o, (size_t)n, &back, &nb));
		zassert_equal(back, vals[i]);
		zassert_equal(nb, (size_t)n);
	}
}

ZTEST(mqtt_packet, test_varint_decode_incomplete_and_malformed)
{
	static const uint8_t cont[] = { 0x80 };
	static const uint8_t bad[] = { 0x80, 0x80, 0x80, 0x80, 0x01 };
	uint32_t v;
	size_t nb;

	zassert_equal(mqtt_varint_decode(cont, 1, &v, &nb), -EAGAIN);
	zassert_equal(mqtt_varint_decode(cont, 0, &v, &nb), -EAGAIN);
	zassert_equal(mqtt_varint_decode(bad, sizeof(bad), &v, &nb), -EBADMSG);
}

/* ---- CONNECT ---- */
ZTEST(mqtt_packet, test_connect_exact_bytes_anonymous)
{
	uint8_t b[64];
	struct mqtt_connect c = { .client_id = "c1", .keepalive_s = 60, .clean_session = true };
	int n = mqtt_encode_connect(b, sizeof(b), &c);

	EXPECT_BYTES(b, n,
		0x10, 0x0E,                          /* CONNECT, remaining length 14 */
		0x00, 0x04, 'M', 'Q', 'T', 'T',      /* protocol name */
		0x04,                                /* level 3.1.1 */
		0x02,                                /* clean session */
		0x00, 0x3C,                          /* keepalive 60 */
		0x00, 0x02, 'c', '1');               /* client id */
}

ZTEST(mqtt_packet, test_connect_with_username_and_password)
{
	uint8_t b[64];
	struct mqtt_connect c = {
		.client_id = "c1", .username = "u", .password = "p",
		.keepalive_s = 60, .clean_session = true,
	};
	int n = mqtt_encode_connect(b, sizeof(b), &c);

	EXPECT_BYTES(b, n,
		0x10, 0x14,
		0x00, 0x04, 'M', 'Q', 'T', 'T', 0x04,
		0xC2,                                /* user + password + clean session */
		0x00, 0x3C,
		0x00, 0x02, 'c', '1',
		0x00, 0x01, 'u',
		0x00, 0x01, 'p');
}

ZTEST(mqtt_packet, test_connect_empty_credentials_mean_anonymous)
{
	uint8_t b[64];
	struct mqtt_connect c = { .client_id = "c1", .username = "", .password = "",
				  .keepalive_s = 60, .clean_session = true };
	int n = mqtt_encode_connect(b, sizeof(b), &c);

	zassert_equal(n, 16);
	zassert_equal(b[9], 0x02, "flags must be clean-session only");
}

ZTEST(mqtt_packet, test_connect_rejects_illegal_combinations)
{
	uint8_t b[64];
	struct mqtt_connect pw_only = { .client_id = "c1", .password = "p", .clean_session = true };
	struct mqtt_connect empty_id_persistent = { .client_id = "", .clean_session = false };
	struct mqtt_connect no_id = { .client_id = NULL, .clean_session = true };

	zassert_equal(mqtt_encode_connect(b, sizeof(b), &pw_only), -EINVAL);
	zassert_equal(mqtt_encode_connect(b, sizeof(b), &empty_id_persistent), -EINVAL);
	zassert_equal(mqtt_encode_connect(b, sizeof(b), &no_id), -EINVAL);
	zassert_equal(mqtt_encode_connect(b, sizeof(b), NULL), -EINVAL);
}

ZTEST(mqtt_packet, test_connect_buffer_too_small)
{
	uint8_t b[8];
	struct mqtt_connect c = { .client_id = "c1", .keepalive_s = 60, .clean_session = true };

	zassert_equal(mqtt_encode_connect(b, sizeof(b), &c), -EMSGSIZE);
}

/* ---- PUBLISH ---- */
ZTEST(mqtt_packet, test_publish_qos1_exact_bytes)
{
	uint8_t b[64];
	struct mqtt_publish p = {
		.topic = "a/b", .payload = (const uint8_t *)"hi", .payload_len = 2,
		.qos = 1, .packet_id = 1,
	};
	int n = mqtt_encode_publish(b, sizeof(b), &p);

	EXPECT_BYTES(b, n,
		0x32, 0x09,                          /* PUBLISH, QoS1; remaining 9 */
		0x00, 0x03, 'a', '/', 'b',
		0x00, 0x01,                          /* packet id */
		'h', 'i');
}

ZTEST(mqtt_packet, test_publish_qos0_has_no_packet_id)
{
	uint8_t b[64];
	struct mqtt_publish p = {
		.topic = "a/b", .payload = (const uint8_t *)"hi", .payload_len = 2, .qos = 0,
	};
	int n = mqtt_encode_publish(b, sizeof(b), &p);

	EXPECT_BYTES(b, n, 0x30, 0x07, 0x00, 0x03, 'a', '/', 'b', 'h', 'i');
}

ZTEST(mqtt_packet, test_publish_flags_retain_dup)
{
	uint8_t b[64];
	struct mqtt_publish p = {
		.topic = "t", .payload = (const uint8_t *)"x", .payload_len = 1,
		.qos = 1, .packet_id = 0x1234, .retain = true, .dup = true,
	};

	zassert_true(mqtt_encode_publish(b, sizeof(b), &p) > 0);
	zassert_equal(b[0], 0x3B);                       /* 0011 1011 */
	zassert_equal(b[5], 0x12);
	zassert_equal(b[6], 0x34);
}

ZTEST(mqtt_packet, test_publish_empty_payload_allowed)
{
	uint8_t b[64];
	struct mqtt_publish p = { .topic = "t", .payload = NULL, .payload_len = 0, .qos = 0 };

	zassert_equal(mqtt_encode_publish(b, sizeof(b), &p), 5);
}

ZTEST(mqtt_packet, test_publish_long_payload_uses_two_byte_length)
{
	uint8_t b[400];
	uint8_t data[200];
	struct mqtt_publish p = { .topic = "t", .payload = data, .payload_len = sizeof(data), .qos = 0 };

	memset(data, 'z', sizeof(data));
	int n = mqtt_encode_publish(b, sizeof(b), &p);

	/* remaining = 2 + 1 + 200 = 203 -> 0xCB 0x01 */
	zassert_equal(n, 1 + 2 + 203);
	zassert_equal(b[1], 0xCB);
	zassert_equal(b[2], 0x01);
}

ZTEST(mqtt_packet, test_publish_rejects_bad_input)
{
	uint8_t b[64];
	struct mqtt_publish wild1 = { .topic = "a/#", .qos = 0 };
	struct mqtt_publish wild2 = { .topic = "a/+/b", .qos = 0 };
	struct mqtt_publish empty = { .topic = "", .qos = 0 };
	struct mqtt_publish qos2 = { .topic = "t", .qos = 2, .packet_id = 1 };
	struct mqtt_publish no_id = { .topic = "t", .qos = 1, .packet_id = 0 };

	zassert_equal(mqtt_encode_publish(b, sizeof(b), &wild1), -EINVAL);
	zassert_equal(mqtt_encode_publish(b, sizeof(b), &wild2), -EINVAL);
	zassert_equal(mqtt_encode_publish(b, sizeof(b), &empty), -EINVAL);
	zassert_equal(mqtt_encode_publish(b, sizeof(b), &qos2), -EINVAL);
	zassert_equal(mqtt_encode_publish(b, sizeof(b), &no_id), -EINVAL);
	zassert_equal(mqtt_encode_publish(b, sizeof(b), NULL), -EINVAL);
}

ZTEST(mqtt_packet, test_publish_buffer_too_small)
{
	uint8_t b[6];
	struct mqtt_publish p = { .topic = "a/b", .payload = (const uint8_t *)"hi",
				  .payload_len = 2, .qos = 0 };

	zassert_equal(mqtt_encode_publish(b, sizeof(b), &p), -EMSGSIZE);
}

ZTEST(mqtt_packet, test_disconnect)
{
	uint8_t b[4];
	int n = mqtt_encode_disconnect(b, sizeof(b));

	EXPECT_BYTES(b, n, 0xE0, 0x00);
	zassert_equal(mqtt_encode_disconnect(b, 1), -EMSGSIZE);
}

/* ---- CONNACK / PUBACK ---- */
ZTEST(mqtt_packet, test_connack_accepted)
{
	static const uint8_t p[] = { 0x20, 0x02, 0x00, 0x00 };
	uint8_t rc = 0xFF;
	bool sp = true;

	zassert_ok(mqtt_decode_connack(p, sizeof(p), &rc, &sp));
	zassert_equal(rc, 0);
	zassert_false(sp);
}

ZTEST(mqtt_packet, test_connack_refused_and_session_present)
{
	static const uint8_t p[] = { 0x20, 0x02, 0x01, 0x05 };
	uint8_t rc = 0;
	bool sp = false;

	zassert_ok(mqtt_decode_connack(p, sizeof(p), &rc, &sp));
	zassert_equal(rc, MQTT_CONNACK_NOT_AUTHORIZED);
	zassert_true(sp);
}

ZTEST(mqtt_packet, test_connack_incomplete_and_wrong)
{
	static const uint8_t full[] = { 0x20, 0x02, 0x00, 0x00 };
	static const uint8_t puback[] = { 0x40, 0x02, 0x00, 0x01 };
	static const uint8_t badlen[] = { 0x20, 0x03, 0x00, 0x00 };
	uint8_t rc;

	zassert_equal(mqtt_decode_connack(full, 0, &rc, NULL), -EAGAIN);
	zassert_equal(mqtt_decode_connack(full, 1, &rc, NULL), -EAGAIN);
	zassert_equal(mqtt_decode_connack(full, 3, &rc, NULL), -EAGAIN);
	zassert_equal(mqtt_decode_connack(puback, 4, &rc, NULL), -EBADMSG);
	zassert_equal(mqtt_decode_connack(badlen, 4, &rc, NULL), -EBADMSG);
}

ZTEST(mqtt_packet, test_puback)
{
	static const uint8_t p[] = { 0x40, 0x02, 0x12, 0x34 };
	uint16_t id = 0;

	zassert_ok(mqtt_decode_puback(p, sizeof(p), &id));
	zassert_equal(id, 0x1234);
	zassert_equal(mqtt_decode_puback(p, 3, &id), -EAGAIN);
	zassert_equal(mqtt_decode_puback(p, 0, &id), -EAGAIN);
}

ZTEST(mqtt_packet, test_puback_wrong_packet)
{
	static const uint8_t connack[] = { 0x20, 0x02, 0x00, 0x00 };
	uint16_t id;

	zassert_equal(mqtt_decode_puback(connack, 4, &id), -EBADMSG);
}

ZTEST(mqtt_packet, test_connack_texts)
{
	zassert_str_equal(mqtt_connack_text(0), "accepted");
	zassert_str_equal(mqtt_connack_text(4), "bad user name or password");
	zassert_str_equal(mqtt_connack_text(5), "not authorized");
	zassert_str_equal(mqtt_connack_text(99), "unknown return code");
}
