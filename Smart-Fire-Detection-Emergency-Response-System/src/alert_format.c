#include "alert_format.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

int alert_format_text(char *buf, size_t size, const struct alert_msg *m,
		      const char *block, const char *room)
{
	char tbuf[8];
	const char *sign;
	int32_t t, whole, frac;
	int n;

	if ((buf == NULL) || (size == 0U) || (m == NULL) || (block == NULL) || (room == NULL)) {
		return -EINVAL;
	}

	if (m->time_valid) {
		snprintf(tbuf, sizeof(tbuf), "%02u:%02u",
			 (unsigned int)m->hour, (unsigned int)m->min);
	} else {
		snprintf(tbuf, sizeof(tbuf), "--:--");
	}

	sign = (m->temp_centi_c < 0) ? "-" : "";
	t = (m->temp_centi_c < 0) ? -m->temp_centi_c : m->temp_centi_c;
	whole = t / 100;
	frac = t % 100;

	n = snprintf(buf, size,
		     "DANGER #%u | Block %s Room %s | Time %s | Temp %s%d.%02d C | ADC %u",
		     (unsigned int)m->seq, block, room, tbuf, sign, (int)whole, (int)frac,
		     (unsigned int)m->adc_raw);
	if (n < 0) {
		return -EINVAL;
	}
	if ((size_t)n >= size) {
		return -EMSGSIZE;
	}
	return n;
}

int alert_build_topic(char *buf, size_t size, const char *prefix,
		      const char *block, const char *room, const char *leaf)
{
	int n;

	if ((buf == NULL) || (size == 0U) || (prefix == NULL) || (block == NULL) ||
	    (room == NULL) || (leaf == NULL) || (prefix[0] == '\0') || (leaf[0] == '\0')) {
		return -EINVAL;
	}
	if ((strpbrk(prefix, "#+") != NULL) || (strpbrk(block, "#+/") != NULL) ||
	    (strpbrk(room, "#+/") != NULL) || (strpbrk(leaf, "#+") != NULL)) {
		return -EINVAL;
	}

	n = snprintf(buf, size, "%s/block%s/room%s/%s", prefix, block, room, leaf);
	if (n < 0) {
		return -EINVAL;
	}
	if ((size_t)n >= size) {
		return -EMSGSIZE;
	}
	return n;
}
