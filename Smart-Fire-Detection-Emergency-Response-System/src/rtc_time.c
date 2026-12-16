#include "rtc_time.h"
#include "i2c_custom.h"
#include "app_config.h"
#include <zephyr/logging/log.h>
#include <stddef.h>
#include <errno.h>

LOG_MODULE_REGISTER(rtc_time, LOG_LEVEL_INF);

#define RTC_REG_MINUTES  0x01U
#define RTC_REG_HOURS    0x02U

/* ------------------------------------------------------------------ */
/* Register decoding                                                   */
/* ------------------------------------------------------------------ */
uint8_t rtc_bcd2bin(uint8_t v)
{
	return (uint8_t)(((v >> 4) * 10U) + (v & 0x0FU));
}

/* bit6 = 12 h mode, bit5 = PM (12 h) or 20-hour bit (24 h). */
int rtc_decode_hours(uint8_t reg)
{
	int h;

	if (reg & 0x40U) {                       /* 12-hour format */
		h = rtc_bcd2bin(reg & 0x1FU);
		if (h < 1 || h > 12) {
			return -EIO;
		}
		if (h == 12) {
			h = 0;
		}
		if (reg & 0x20U) {
			h += 12;
		}
	} else {                                 /* 24-hour format */
		h = rtc_bcd2bin(reg & 0x3FU);
	}
	return (h <= 23) ? h : -EIO;
}

int rtc_decode_minutes(uint8_t reg)
{
	int m = rtc_bcd2bin(reg & 0x7FU);

	return (m <= 59) ? m : -EIO;
}

/* ------------------------------------------------------------------ */
/* Read hh:mm through the custom I2C driver                            */
/* ------------------------------------------------------------------ */
int rtc_get_hhmm(uint8_t *hour, uint8_t *minute)
{
	uint8_t h1, h2, m;
	int ret;

	if ((hour == NULL) || (minute == NULL)) {
		return -EINVAL;
	}

	/* The driver reads one register per transaction. Read hours, minutes,
	 * hours again: if the hour changed in between (e.g. 13:59 -> 14:00) the
	 * pair is inconsistent, so try again. */
	for (int attempt = 0; attempt < 3; attempt++) {
		ret = i2c_master_read(RTC_I2C_ADDR, RTC_REG_HOURS, &h1);
		if (ret < 0) {
			LOG_ERR("RTC I2C read (hours) failed: %d", ret);
			return ret;
		}
		ret = i2c_master_read(RTC_I2C_ADDR, RTC_REG_MINUTES, &m);
		if (ret < 0) {
			return ret;
		}
		ret = i2c_master_read(RTC_I2C_ADDR, RTC_REG_HOURS, &h2);
		if (ret < 0) {
			return ret;
		}
		if (h1 != h2) {
			LOG_DBG("hour rolled over during read, retry %d", attempt + 1);
			continue;
		}

		int h = rtc_decode_hours(h1);
		int mm = rtc_decode_minutes(m);

		if ((h < 0) || (mm < 0)) {
			LOG_ERR("RTC returned invalid time (hours=0x%02x minutes=0x%02x)", h1, m);
			return -EIO;
		}
		*hour = (uint8_t)h;
		*minute = (uint8_t)mm;
		return 0;
	}
	LOG_WRN("RTC time unstable after 3 attempts");
	return -EAGAIN;
}
