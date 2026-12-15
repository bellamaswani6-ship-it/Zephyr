#include "rtc_time.h"
#include "i2c_custom.h"
#include "app_config.h"
#include "rtc_decode.h"
#include <zephyr/logging/log.h>
#include <stddef.h>
#include <errno.h>

LOG_MODULE_REGISTER(rtc_time, LOG_LEVEL_INF);

#define RTC_REG_MINUTES  0x01U
#define RTC_REG_HOURS    0x02U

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
