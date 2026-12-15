#ifndef TEMP_LOGIC_H
#define TEMP_LOGIC_H

#include <stdbool.h>
#include <stdint.h>

/* Three-level temperature logic with hysteresis.
 * NORMAL -> WARNING at >= 55 C; WARNING -> NORMAL at <= 54 C.
 * WARNING -> DANGER at >= 60 C; DANGER -> WARNING at <= 59 C.
 * crossed_up is true only when entering DANGER, so one MQTT alert is queued
 * for each new danger event.
 */
enum temp_level { TEMP_NORMAL = 0, TEMP_WARNING = 1, TEMP_DANGER = 2 };

struct temp_state {
	enum temp_level level;
};

struct temp_result {
	enum temp_level prev;
	enum temp_level level;
	bool            crossed_up;
};

void               temp_state_init(struct temp_state *s);
enum temp_level    temp_state_level(const struct temp_state *s);
const char        *temp_level_name(enum temp_level l);

/* Feed one sample (centi-degrees C). */
struct temp_result temp_state_update(struct temp_state *s, int32_t temp_centi_c);

/* Potentiometer test mapping: 0..4095 -> 0.00..100.00 C (centi-degrees).
 * Returns 0, or -EINVAL for a NULL pointer / raw > 4095. */
int temp_from_adc_raw(uint16_t raw, int32_t *centi_c);

#endif
