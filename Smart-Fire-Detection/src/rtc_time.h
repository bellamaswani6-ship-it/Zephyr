#ifndef RTC_TIME_H
#define RTC_TIME_H

#include <stdint.h>

/* Read hours (0-23) and minutes (0-59) from the I2C RTC using the custom
 * I2C driver. Returns 0 on success or a negative errno. */
int rtc_get_hhmm(uint8_t *hour, uint8_t *minute);

#endif
