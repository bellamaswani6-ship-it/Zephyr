#include <zephyr/ztest.h>
#include <string.h>
#include <errno.h>
#include "alert_format.h"

ZTEST_SUITE(alert_format, NULL, NULL, NULL, NULL, NULL);

static struct alert_msg make(bool tv, uint8_t h, uint8_t m, int32_t t, uint16_t adc)
{
	struct alert_msg a = {
		.seq = 1, .time_valid = tv,
		.hour = h, .min = m, .temp_centi_c = t, .adc_raw = adc,
	};
	return a;
}

ZTEST(alert_format, test_json_danger)
{
	char buf[192];
	struct alert_msg a = make(true, 14, 5, 6000, 2457);
	int n = alert_format_json(buf, sizeof(buf), &a, "B", "205");

	zassert_str_equal(buf,
		"{\"type\":\"DANGER\",\"seq\":1,\"time\":\"14:05\","
		"\"temp_c\":60.00,\"adc\":2457,\"block\":\"B\",\"room\":\"205\"}");
	zassert_equal(n, (int)strlen(buf));
}

ZTEST(alert_format, test_json_fields)
{
	char buf[192];
	struct alert_msg a = make(true, 9, 3, 6005, 2048);

	zassert_true(alert_format_json(buf, sizeof(buf), &a, "B", "205") > 0);
	zassert_not_null(strstr(buf, "\"type\":\"DANGER\""));
	zassert_not_null(strstr(buf, "\"time\":\"09:03\""), "got: %s", buf);
	zassert_not_null(strstr(buf, "\"temp_c\":60.05"));
	zassert_null(strstr(buf, "severity"), "old ALERT/severity field is gone");
}

ZTEST(alert_format, test_json_time_is_null_without_rtc)
{
	char buf[192];
	struct alert_msg a = make(false, 0, 0, 6123, 2500);

	zassert_true(alert_format_json(buf, sizeof(buf), &a, "B", "205") > 0);
	zassert_not_null(strstr(buf, "\"time\":null"), "got: %s", buf);
	zassert_not_null(strstr(buf, "\"temp_c\":61.23"));
}

ZTEST(alert_format, test_json_negative_temperature)
{
	char buf[192];
	struct alert_msg a = make(true, 1, 1, -250, 0);

	zassert_true(alert_format_json(buf, sizeof(buf), &a, "B", "205") > 0);
	zassert_not_null(strstr(buf, "\"temp_c\":-2.50"), "got: %s", buf);
}

ZTEST(alert_format, test_json_braces_and_quotes_balanced)
{
	char buf[192];
	struct alert_msg a = make(true, 14, 5, 6000, 2457);
	int quotes = 0;

	zassert_true(alert_format_json(buf, sizeof(buf), &a, "B", "205") > 0);
	zassert_equal(buf[0], '{');
	zassert_equal(buf[strlen(buf) - 1], '}');
	for (const char *p = buf; *p; p++) {
		quotes += (*p == '"');
	}
	zassert_equal(quotes % 2, 0);
}

ZTEST(alert_format, test_json_worst_case_fits_app_buffer)
{
	char buf[192];   /* same size as json[] in app_mqtt.c */
	struct alert_msg a = make(true, 23, 59, 10000, 4095);

	a.seq = 4294967295U;
	zassert_true(alert_format_json(buf, sizeof(buf), &a, "B", "205") > 0);
}

ZTEST(alert_format, test_json_buffer_too_small)
{
	char buf[16];
	struct alert_msg a = make(true, 14, 5, 6000, 2457);

	zassert_equal(alert_format_json(buf, sizeof(buf), &a, "B", "205"), -EMSGSIZE);
}

ZTEST(alert_format, test_json_rejects_unsafe_strings_and_bad_args)
{
	char buf[192];
	struct alert_msg a = make(true, 1, 1, 5000, 1);

	zassert_equal(alert_format_json(buf, sizeof(buf), &a, "B\"", "205"), -EINVAL);
	zassert_equal(alert_format_json(buf, sizeof(buf), &a, "B", "2\\5"), -EINVAL);
	zassert_equal(alert_format_json(NULL, 192, &a, "B", "205"), -EINVAL);
	zassert_equal(alert_format_json(buf, 0, &a, "B", "205"), -EINVAL);
	zassert_equal(alert_format_json(buf, sizeof(buf), NULL, "B", "205"), -EINVAL);
	zassert_equal(alert_format_json(buf, sizeof(buf), &a, NULL, "205"), -EINVAL);
}

ZTEST(alert_format, test_topic)
{
	char t[64];
	int n = alert_build_topic(t, sizeof(t), "campus", "B", "205", "alert");

	zassert_str_equal(t, "campus/blockB/room205/alert");
	zassert_equal(n, (int)strlen(t));
}

ZTEST(alert_format, test_topic_has_no_wildcards_and_fits_app_buffer)
{
	char t[64];

	zassert_true(alert_build_topic(t, sizeof(t), "campus", "B", "205", "alert") > 0);
	zassert_null(strchr(t, '#'));
	zassert_null(strchr(t, '+'));
}

ZTEST(alert_format, test_topic_rejects_wildcards_and_slashes)
{
	char t[64];

	zassert_equal(alert_build_topic(t, sizeof(t), "cam#pus", "B", "205", "alert"), -EINVAL);
	zassert_equal(alert_build_topic(t, sizeof(t), "campus", "B+", "205", "alert"), -EINVAL);
	zassert_equal(alert_build_topic(t, sizeof(t), "campus", "B", "2/5", "alert"), -EINVAL);
	zassert_equal(alert_build_topic(t, sizeof(t), "campus", "B", "205", "a#"), -EINVAL);
	zassert_equal(alert_build_topic(t, sizeof(t), "", "B", "205", "alert"), -EINVAL);
}

ZTEST(alert_format, test_topic_overflow)
{
	char t[10];

	zassert_equal(alert_build_topic(t, sizeof(t), "campus", "B", "205", "alert"), -EMSGSIZE);
}
