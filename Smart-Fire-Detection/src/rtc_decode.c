#include "rtc_decode.h"
#include <errno.h>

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
