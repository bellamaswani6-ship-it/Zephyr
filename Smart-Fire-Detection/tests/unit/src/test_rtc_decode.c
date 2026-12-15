#include <zephyr/ztest.h>
#include <string.h>
#include <errno.h>
#include "rtc_decode.h"

ZTEST_SUITE(rtc_decode, NULL, NULL, NULL, NULL, NULL);

ZTEST(rtc_decode, test_bcd)
{
	zassert_equal(rtc_bcd2bin(0x00), 0);
	zassert_equal(rtc_bcd2bin(0x09), 9);
	zassert_equal(rtc_bcd2bin(0x10), 10);
	zassert_equal(rtc_bcd2bin(0x59), 59);
}

ZTEST(rtc_decode, test_hours_24h)
{
	zassert_equal(rtc_decode_hours(0x00), 0);
	zassert_equal(rtc_decode_hours(0x09), 9);
	zassert_equal(rtc_decode_hours(0x14), 14);
	zassert_equal(rtc_decode_hours(0x23), 23);
}

ZTEST(rtc_decode, test_hours_24h_invalid)
{
	zassert_equal(rtc_decode_hours(0x24), -EIO);
	zassert_equal(rtc_decode_hours(0x30), -EIO);
}

ZTEST(rtc_decode, test_hours_12h_am)
{
	zassert_equal(rtc_decode_hours(0x40 | 0x01), 1);     /* 1 AM  */
	zassert_equal(rtc_decode_hours(0x40 | 0x11), 11);    /* 11 AM */
	zassert_equal(rtc_decode_hours(0x40 | 0x12), 0);     /* 12 AM = midnight */
}

ZTEST(rtc_decode, test_hours_12h_pm)
{
	zassert_equal(rtc_decode_hours(0x60 | 0x01), 13);    /* 1 PM  */
	zassert_equal(rtc_decode_hours(0x60 | 0x11), 23);    /* 11 PM */
	zassert_equal(rtc_decode_hours(0x60 | 0x12), 12);    /* 12 PM = noon */
}

ZTEST(rtc_decode, test_hours_12h_invalid)
{
	zassert_equal(rtc_decode_hours(0x40 | 0x00), -EIO);
	zassert_equal(rtc_decode_hours(0x40 | 0x13), -EIO);
}

ZTEST(rtc_decode, test_minutes)
{
	zassert_equal(rtc_decode_minutes(0x00), 0);
	zassert_equal(rtc_decode_minutes(0x05), 5);
	zassert_equal(rtc_decode_minutes(0x59), 59);
}

ZTEST(rtc_decode, test_minutes_invalid)
{
	zassert_equal(rtc_decode_minutes(0x60), -EIO);
	zassert_equal(rtc_decode_minutes(0x79), -EIO);
}

ZTEST(rtc_decode, test_minutes_ignores_bit7)
{
	zassert_equal(rtc_decode_minutes(0x80 | 0x30), 30);
}
