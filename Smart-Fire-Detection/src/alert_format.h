#ifndef ALERT_FORMAT_H
#define ALERT_FORMAT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One control-room event (sensor thread -> Wi-Fi thread). */
struct alert_msg {
	uint32_t seq;
	bool     time_valid;
	uint8_t  hour;
	uint8_t  min;
	int32_t  temp_centi_c;
	uint16_t adc_raw;
};

/*
 * MQTT payload (JSON), e.g.
 * {"type":"DANGER","seq":1,"time":"14:05","temp_c":60.00,
 *  "adc":2457,"block":"B","room":"205"}
 * "time" is null when the RTC could not be read. block/room must not contain
 * quotes or backslashes (they are fixed build-time constants).
 * Returns the length, or -EINVAL / -EMSGSIZE.
 */
int alert_format_json(char *buf, size_t size, const struct alert_msg *m,
		      const char *block, const char *room);

/* "<prefix>/block<B>/room<205>/<leaf>"  ->  "campus/blockB/room205/alert"
 * Returns the length, or -EINVAL / -EMSGSIZE. MQTT wildcards are rejected. */
int alert_build_topic(char *buf, size_t size, const char *prefix,
		      const char *block, const char *room, const char *leaf);

#endif
