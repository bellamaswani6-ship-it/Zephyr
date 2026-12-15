#include <zephyr/ztest.h>
#include <string.h>
#include "temp_logic.h"
#include "app_config.h"
#define C(x) ((int32_t)((x) * 100))
static struct temp_state st;
static void before(void *f) { ARG_UNUSED(f); temp_state_init(&st); }
ZTEST_SUITE(temp_logic, NULL, NULL, before, NULL, NULL);

ZTEST(temp_logic, test_starts_normal) {
    zassert_equal(temp_state_level(&st), TEMP_NORMAL);
}
ZTEST(temp_logic, test_warning_threshold_and_recovery) {
    struct temp_result r = temp_state_update(&st, C(55));
    zassert_equal(r.level, TEMP_WARNING);
    zassert_false(r.crossed_up);
    zassert_equal(temp_state_update(&st, C(54.01)).level, TEMP_WARNING);
    zassert_equal(temp_state_update(&st, C(54)).level, TEMP_NORMAL);
}
ZTEST(temp_logic, test_danger_transition_alerts_once) {
    (void)temp_state_update(&st, C(55));
    struct temp_result r = temp_state_update(&st, C(60));
    zassert_equal(r.prev, TEMP_WARNING);
    zassert_equal(r.level, TEMP_DANGER);
    zassert_true(r.crossed_up);
    zassert_false(temp_state_update(&st, C(61)).crossed_up);
}
ZTEST(temp_logic, test_danger_cools_to_warning_then_normal) {
    (void)temp_state_update(&st, C(65));
    zassert_equal(temp_state_update(&st, C(59.01)).level, TEMP_DANGER);
    zassert_equal(temp_state_update(&st, C(59)).level, TEMP_WARNING);
    zassert_equal(temp_state_update(&st, C(54)).level, TEMP_NORMAL);
}
ZTEST(temp_logic, test_jump_directly_to_danger) {
    struct temp_result r = temp_state_update(&st, C(95));
    zassert_equal(r.level, TEMP_DANGER);
    zassert_true(r.crossed_up);
}
ZTEST(temp_logic, test_warning_does_not_send_mqtt_alert) {
    struct temp_result r = temp_state_update(&st, C(58));
    zassert_equal(r.level, TEMP_WARNING);
    zassert_false(r.crossed_up);
}
ZTEST(temp_logic, test_danger_alert_again_after_full_recovery) {
    (void)temp_state_update(&st, C(65));
    (void)temp_state_update(&st, C(59));
    (void)temp_state_update(&st, C(54));
    zassert_true(temp_state_update(&st, C(60)).crossed_up);
}
ZTEST(temp_logic, test_level_names) {
    zassert_str_equal(temp_level_name(TEMP_NORMAL), "NORMAL");
    zassert_str_equal(temp_level_name(TEMP_WARNING), "WARNING");
    zassert_str_equal(temp_level_name(TEMP_DANGER), "DANGER");
}
ZTEST(temp_logic, test_adc_to_temperature)
{
	int32_t t;

	zassert_ok(temp_from_adc_raw(0, &t));
	zassert_equal(t, 0);

	zassert_ok(temp_from_adc_raw(4095, &t));
	zassert_equal(t, 10000, "full scale = 100.00 C");

	zassert_ok(temp_from_adc_raw(2048, &t));
	zassert_within(t, 5000, 1, "mid scale ~ 50.00 C");
}

ZTEST(temp_logic, test_adc_to_temperature_is_monotonic)
{
	int32_t prev = -1, t;

	for (uint16_t raw = 0; raw <= 4095; raw++) {
		zassert_ok(temp_from_adc_raw(raw, &t));
		zassert_true(t >= prev, "not monotonic at raw=%u", raw);
		prev = t;
	}
}

ZTEST(temp_logic, test_adc_to_temperature_rejects_bad_input)
{
	int32_t t;

	zassert_equal(temp_from_adc_raw(4096, &t), -EINVAL);
	zassert_equal(temp_from_adc_raw(100, NULL), -EINVAL);
}
