#ifndef RTC_DECODE_H
#define RTC_DECODE_H

#include <stdint.h>

uint8_t rtc_bcd2bin(uint8_t v);

/* DS3231/DS1307 hours register (12 h or 24 h mode) -> 0..23, or -EIO. */
int rtc_decode_hours(uint8_t reg);

/* DS3231/DS1307 minutes register -> 0..59, or -EIO. */
int rtc_decode_minutes(uint8_t reg);

#endif
