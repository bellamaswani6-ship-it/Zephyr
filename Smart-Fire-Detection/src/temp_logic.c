#include "temp_logic.h"
#include "app_config.h"

#include <errno.h>
#include <stddef.h>

#define ADC_RAW_MAX 4095U

void temp_state_init(struct temp_state *s)
{
	s->level = TEMP_NORMAL;
}

enum temp_level temp_state_level(const struct temp_state *s)
{
	return s->level;
}

const char *temp_level_name(enum temp_level l)
{
	switch (l) {
	case TEMP_WARNING: return "WARNING";
	case TEMP_DANGER: return "DANGER";
	default: return "NORMAL";
	}
}

struct temp_result temp_state_update(struct temp_state *s, int32_t temp)
{
	struct temp_result r;

	r.prev = temp_state_level(s);

	switch (s->level) {
	case TEMP_NORMAL:
		if (temp >= TEMP_THRESHOLD_CENTI_C) s->level = TEMP_DANGER;
		else if (temp >= TEMP_WARNING_CENTI_C) s->level = TEMP_WARNING;
		break;
	case TEMP_WARNING:
		if (temp >= TEMP_THRESHOLD_CENTI_C) s->level = TEMP_DANGER;
		else if (temp <= TEMP_WARNING_CLEAR_CENTI_C) s->level = TEMP_NORMAL;
		break;
	case TEMP_DANGER:
		if (temp <= TEMP_CLEAR_CENTI_C) s->level = TEMP_WARNING;
		break;
	default:
		s->level = TEMP_NORMAL;
		break;
	}

	r.level = temp_state_level(s);
	r.crossed_up = (r.prev != TEMP_DANGER) && (r.level == TEMP_DANGER);
	return r;
}

int temp_from_adc_raw(uint16_t raw, int32_t *centi_c)
{
	if ((centi_c == NULL) || (raw > ADC_RAW_MAX)) {
		return -EINVAL;
	}
	*centi_c = ((int32_t)raw * 10000L + (int32_t)(ADC_RAW_MAX / 2U)) / (int32_t)ADC_RAW_MAX;
	return 0;
}
