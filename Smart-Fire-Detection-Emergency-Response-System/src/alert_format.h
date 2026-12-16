#ifndef ALERT_FORMAT_H
#define ALERT_FORMAT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
struct alert_msg {
	uint32_t seq;
	bool     time_valid;
	uint8_t  hour;
	uint8_t  min;
	int32_t  temp_centi_c;
	uint16_t adc_raw;
};

int alert_format_text(char *buf, size_t size, const struct alert_msg *m,
		      const char *block, const char *room);

int alert_build_topic(char *buf, size_t size, const char *prefix,
		      const char *block, const char *room, const char *leaf);

#endif
