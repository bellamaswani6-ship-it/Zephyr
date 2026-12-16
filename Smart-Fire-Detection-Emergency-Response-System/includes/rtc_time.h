#ifndef RTC_TIME_H
#define RTC_TIME_H

#include <stdint.h>

/* Read hours (0-23) and minutes (0-59) from the I2C RTC using the custom
 * I2C driver. Returns 0 on success or a negative errno. */
int rtc_get_hhmm(uint8_t *hour, uint8_t *minute);

/* Register decoding (this used to live in rtc_decode.c). */
uint8_t rtc_bcd2bin(uint8_t v);

/* DS3231/DS1307 hours register (12 h or 24 h mode) -> 0..23, or -EIO. */
int rtc_decode_hours(uint8_t reg);

/* DS3231/DS1307 minutes register -> 0..59, or -EIO. */
int rtc_decode_minutes(uint8_t reg);

#endif
