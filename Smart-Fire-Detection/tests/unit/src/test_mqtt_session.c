#include <zephyr/ztest.h>
#include <string.h>
#include <errno.h>
#include "mqtt_session.h"
#include "mqtt_packet.h"

/* ---- mock transport: records what the client sends, replays scripted replies ---- */
#define MAX_SENT 8
#define MAX_RX   8

struct mock {
	int open_ret;
	int send_fail_at;                /* index of the send() that fails, -1 = none */
	int recv_err_at;                 /* index of the recv() that errors, -1 = none */
	int recv_err;

	uint8_t sent[MAX_SENT][320];
	size_t sent_len[MAX_SENT];
	int nsent;

	uint8_t rx[MAX_RX][16];          /* scripted replies, one per recv() call */
	size_t rx_len[MAX_RX];
	int nrx, rx_i;

	int opened, closed, recvs;
	int32_t last_timeout;
};

static struct mock mk;
static uint16_t pid_counter;

static int m_open(void *c, const char *h, uint16_t p)
{
	ARG_UNUSED(c); ARG_UNUSED(h); ARG_UNUSED(p);
	mk.opened++;
	return mk.open_ret;
}

static int m_send(void *c, const uint8_t *d, size_t n)
{
	ARG_UNUSED(c);
	if (mk.nsent == mk.send_fail_at) {
		mk.nsent++;
		return -EIO;
	}
	memcpy(mk.sent[mk.nsent], d, n);
	mk.sent_len[mk.nsent++] = n;
	return 0;
}

static int m_recv(void *c, uint8_t *b, size_t max, int32_t to)
{
	ARG_UNUSED(c);
	mk.last_timeout = to;
	int idx = mk.recvs++;

	if (idx == mk.recv_err_at) {
		return mk.recv_err;
	}
	if (mk.rx_i >= mk.nrx) {
		return -ETIMEDOUT;
	}
	size_t n = mk.rx_len[mk.rx_i];

	if (n > max) {
		return -EINVAL;
	}
	memcpy(b, mk.rx[mk.rx_i++], n);
	return (int)n;
}

static void m_close(void *c)
{
	ARG_UNUSED(c);
	mk.closed++;
}

static const struct mqtt_transport tp = {
	.open = m_open, .send = m_send, .recv = m_recv, .close = m_close,
};

static const struct mqtt_session_cfg cfg = {
	.host = "192.168.1.100", .port = 1883, .client_id = "stm32",
	.username = "", .password = "", .keepalive_s = 60, .timeout_ms = 5000,
};

static void script(const uint8_t *d, size_t n)
{
	memcpy(mk.rx[mk.nrx], d, n);
	mk.rx_len[mk.nrx++] = n;
}

static const uint8_t CONNACK_OK[]  = { 0x20, 0x02, 0x00, 0x00 };
static const uint8_t PUBACK_1[]    = { 0x40, 0x02, 0x00, 0x01 };

static void before(void *f)
{
	ARG_UNUSED(f);
	memset(&mk, 0, sizeof(mk));
	mk.send_fail_at = -1;
	mk.recv_err_at = -1;
	pid_counter = 0;
}

ZTEST_SUITE(mqtt_session, NULL, NULL, before, NULL, NULL);

static int publish(enum mqtt_stage *st)
{
	return mqtt_publish_once(&tp, &cfg, "campus/blockB/room205/alert",
				 (const uint8_t *)"{\"x\":1}", 7, false, &pid_counter, st);
}

ZTEST(mqtt_session, test_happy_path_sends_connect_publish_disconnect)
{
	enum mqtt_stage st;

	script(CONNACK_OK, 4);
	script(PUBACK_1, 4);

	zassert_ok(publish(&st));
	zassert_equal(st, MQTT_STAGE_DONE);
	zassert_equal(mk.opened, 1);
	zassert_equal(mk.closed, 1);
	zassert_equal(mk.nsent, 3);

	/* 1: CONNECT */
	zassert_equal(mk.sent[0][0], 0x10);
	zassert_equal(memcmp(&mk.sent[0][4], "MQTT", 4), 0);
	/* 2: PUBLISH QoS1 with packet id 1 and our topic + payload */
	zassert_equal(mk.sent[1][0], 0x32);
	zassert_equal(memcmp(&mk.sent[1][4], "campus/blockB/room205/alert", 27), 0);
	zassert_equal(mk.sent[1][4 + 27], 0x00);
	zassert_equal(mk.sent[1][4 + 27 + 1], 0x01);
	zassert_equal(memcmp(&mk.sent[1][4 + 27 + 2], "{\"x\":1}", 7), 0);
	/* 3: DISCONNECT */
	zassert_equal(mk.sent[2][0], 0xE0);
	zassert_equal(mk.sent_len[2], 2);
}

ZTEST(mqtt_session, test_uses_configured_timeout_for_replies)
{
	script(CONNACK_OK, 4);
	script(PUBACK_1, 4);
	zassert_ok(publish(NULL));
	zassert_equal(mk.last_timeout, 5000);
}

ZTEST(mqtt_session, test_open_failure_reports_stage_and_does_not_close)
{
	enum mqtt_stage st;

	mk.open_ret = -ECONNREFUSED;
	zassert_equal(publish(&st), -ECONNREFUSED);
	zassert_equal(st, MQTT_STAGE_OPEN);
	zassert_equal(mk.nsent, 0);
}

ZTEST(mqtt_session, test_connect_send_failure)
{
	enum mqtt_stage st;

	mk.send_fail_at = 0;
	zassert_equal(publish(&st), -EIO);
	zassert_equal(st, MQTT_STAGE_CONNECT);
	zassert_equal(mk.closed, 1, "transport must be closed on every error path");
}

ZTEST(mqtt_session, test_no_connack_times_out)
{
	enum mqtt_stage st;

	zassert_equal(publish(&st), -ETIMEDOUT);
	zassert_equal(st, MQTT_STAGE_CONNACK);
	zassert_equal(mk.nsent, 1, "PUBLISH must not be sent without CONNACK");
	zassert_equal(mk.closed, 1);
}

ZTEST(mqtt_session, test_broker_refuses_not_authorized)
{
	static const uint8_t refused[] = { 0x20, 0x02, 0x00, 0x05 };
	enum mqtt_stage st;

	script(refused, 4);
	zassert_equal(publish(&st), -ECONNREFUSED);
	zassert_equal(st, MQTT_STAGE_CONNACK);
	zassert_equal(mk.nsent, 1);
	zassert_equal(mk.closed, 1);
}

ZTEST(mqtt_session, test_garbage_instead_of_connack)
{
	static const uint8_t junk[] = { 0xDE, 0xAD, 0xBE, 0xEF };
	enum mqtt_stage st;

	script(junk, 4);
	zassert_equal(publish(&st), -EPROTO);
	zassert_equal(st, MQTT_STAGE_CONNACK);
}

ZTEST(mqtt_session, test_connack_split_across_two_reads)
{
	static const uint8_t a[] = { 0x20, 0x02 };
	static const uint8_t b[] = { 0x00, 0x00 };

	script(a, 2);
	script(b, 2);
	script(PUBACK_1, 4);
	zassert_ok(publish(NULL));
}

ZTEST(mqtt_session, test_puback_split_across_reads_one_byte_at_a_time)
{
	script(CONNACK_OK, 4);
	for (int i = 0; i < 4; i++) {
		script(&PUBACK_1[i], 1);
	}
	zassert_ok(publish(NULL));
}

ZTEST(mqtt_session, test_no_puback_times_out)
{
	enum mqtt_stage st;

	script(CONNACK_OK, 4);
	zassert_equal(publish(&st), -ETIMEDOUT);
	zassert_equal(st, MQTT_STAGE_PUBACK);
	zassert_equal(mk.closed, 1);
	zassert_equal(mk.nsent, 2, "no DISCONNECT is sent after a failure");
}

ZTEST(mqtt_session, test_puback_with_wrong_packet_id_is_rejected)
{
	static const uint8_t wrong[] = { 0x40, 0x02, 0x00, 0x63 };
	enum mqtt_stage st;

	script(CONNACK_OK, 4);
	script(wrong, 4);
	zassert_equal(publish(&st), -EPROTO);
	zassert_equal(st, MQTT_STAGE_PUBACK);
}

ZTEST(mqtt_session, test_publish_send_failure)
{
	enum mqtt_stage st;

	script(CONNACK_OK, 4);
	mk.send_fail_at = 1;
	zassert_equal(publish(&st), -EIO);
	zassert_equal(st, MQTT_STAGE_PUBLISH);
	zassert_equal(mk.closed, 1);
}

ZTEST(mqtt_session, test_peer_reset_while_waiting)
{
	enum mqtt_stage st;

	mk.recv_err_at = 0;
	mk.recv_err = -ECONNRESET;
	zassert_equal(publish(&st), -ECONNRESET);
	zassert_equal(st, MQTT_STAGE_CONNACK);
}

ZTEST(mqtt_session, test_packet_id_increments_between_publishes)
{
	static const uint8_t ack2[] = { 0x40, 0x02, 0x00, 0x02 };

	script(CONNACK_OK, 4);
	script(PUBACK_1, 4);
	zassert_ok(publish(NULL));
	zassert_equal(pid_counter, 1);

	mk.nsent = 0; mk.rx_i = 0; mk.nrx = 0; mk.closed = 0;
	script(CONNACK_OK, 4);
	script(ack2, 4);
	zassert_ok(publish(NULL));
	zassert_equal(pid_counter, 2);
	zassert_equal(mk.sent[1][4 + 27 + 1], 0x02, "second PUBLISH uses packet id 2");
}

ZTEST(mqtt_session, test_packet_id_never_zero_on_wrap)
{
	uint16_t c = 0xFFFE;

	zassert_equal(mqtt_next_packet_id(&c), 0xFFFF);
	zassert_equal(mqtt_next_packet_id(&c), 1, "0 is not a valid packet id");
	zassert_equal(mqtt_next_packet_id(&c), 2);
}

ZTEST(mqtt_session, test_oversized_payload_is_rejected_before_any_io)
{
	enum mqtt_stage st;
	static uint8_t big[400];

	memset(big, 'a', sizeof(big));
	zassert_equal(mqtt_publish_once(&tp, &cfg, "t", big, sizeof(big), false,
					&pid_counter, &st), -EMSGSIZE);
	zassert_equal(mk.opened, 0, "must not even connect");
}

ZTEST(mqtt_session, test_wildcard_topic_rejected_before_any_io)
{
	zassert_equal(mqtt_publish_once(&tp, &cfg, "a/#", (const uint8_t *)"x", 1, false,
					&pid_counter, NULL), -EINVAL);
	zassert_equal(mk.opened, 0);
}

ZTEST(mqtt_session, test_credentials_are_sent_in_connect)
{
	struct mqtt_session_cfg c = cfg;

	c.username = "sensor";
	c.password = "secret";
	script(CONNACK_OK, 4);
	script(PUBACK_1, 4);

	zassert_ok(mqtt_publish_once(&tp, &c, "t", (const uint8_t *)"x", 1, false,
				     &pid_counter, NULL));
	zassert_equal(mk.sent[0][9], 0xC2, "user+password+clean-session flags");
	zassert_not_null(memmem(mk.sent[0], mk.sent_len[0], "secret", 6));
}

ZTEST(mqtt_session, test_bad_arguments)
{
	zassert_equal(mqtt_publish_once(NULL, &cfg, "t", NULL, 0, false, &pid_counter, NULL), -EINVAL);
	zassert_equal(mqtt_publish_once(&tp, NULL, "t", NULL, 0, false, &pid_counter, NULL), -EINVAL);
	zassert_equal(mqtt_publish_once(&tp, &cfg, NULL, NULL, 0, false, &pid_counter, NULL), -EINVAL);
	zassert_equal(mqtt_publish_once(&tp, &cfg, "t", NULL, 0, false, NULL, NULL), -EINVAL);
}

ZTEST(mqtt_session, test_stage_names)
{
	zassert_str_equal(mqtt_stage_name(MQTT_STAGE_OPEN), "open");
	zassert_str_equal(mqtt_stage_name(MQTT_STAGE_CONNACK), "connack");
	zassert_str_equal(mqtt_stage_name(MQTT_STAGE_PUBACK), "puback");
}
