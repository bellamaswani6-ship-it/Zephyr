#include <zephyr/ztest.h>
#include <string.h>
#include <errno.h>
#include "at_ipd.h"

ZTEST_SUITE(at_ipd, NULL, NULL, NULL, NULL, NULL);

ZTEST(at_ipd, test_simple_frame)
{
	static const unsigned char b[] = "+IPD,4:\x20\x02\x00\x00";
	size_t off, dl, used;

	zassert_ok(at_ipd_extract(b, sizeof(b) - 1, &off, &dl, &used));
	zassert_equal(off, 7);
	zassert_equal(dl, 4);
	zassert_equal(used, 11);
	zassert_equal(b[off], 0x20);
	zassert_equal(b[off + 2], 0x00, "binary NUL must survive");
}

ZTEST(at_ipd, test_frame_after_send_ok_noise)
{
	static const unsigned char b[] = "\r\nRecv 15 bytes\r\n\r\nSEND OK\r\n\r\n+IPD,4:\x40\x02\x00\x01";
	size_t off, dl, used;

	zassert_ok(at_ipd_extract(b, sizeof(b) - 1, &off, &dl, &used));
	zassert_equal(dl, 4);
	zassert_equal(b[off], 0x40);
	zassert_equal(used, sizeof(b) - 1);
}

ZTEST(at_ipd, test_incomplete_payload)
{
	static const unsigned char b[] = "+IPD,4:\x20\x02";
	size_t off, dl, used;

	zassert_equal(at_ipd_extract(b, sizeof(b) - 1, &off, &dl, &used), -EAGAIN);
}

ZTEST(at_ipd, test_incomplete_header)
{
	size_t off, dl, used;

	zassert_equal(at_ipd_extract((const unsigned char *)"+IPD", 4, &off, &dl, &used), -EAGAIN);
	zassert_equal(at_ipd_extract((const unsigned char *)"+IPD,", 5, &off, &dl, &used), -EAGAIN);
	zassert_equal(at_ipd_extract((const unsigned char *)"+IPD,12", 7, &off, &dl, &used), -EAGAIN);
	zassert_equal(at_ipd_extract((const unsigned char *)"+IPD,12", 7, &off, &dl, &used), -EAGAIN);
}

ZTEST(at_ipd, test_no_frame)
{
	size_t off, dl, used;

	zassert_equal(at_ipd_extract((const unsigned char *)"SEND OK\r\n", 9, &off, &dl, &used), -EAGAIN);
	zassert_equal(at_ipd_extract((const unsigned char *)"", 0, &off, &dl, &used), -EAGAIN);
}

ZTEST(at_ipd, test_cipdinfo_header_with_ip_and_port)
{
	static const unsigned char b[] = "+IPD,4,\"192.168.1.100\",1883:\x20\x02\x00\x00";
	size_t off, dl, used;

	zassert_ok(at_ipd_extract(b, sizeof(b) - 1, &off, &dl, &used));
	zassert_equal(dl, 4);
	zassert_equal(b[off], 0x20);
}

ZTEST(at_ipd, test_malformed_headers)
{
	size_t off, dl, used;

	zassert_equal(at_ipd_extract((const unsigned char *)"+IPD,x:abcd", 11, &off, &dl, &used), -EBADMSG);
	zassert_equal(at_ipd_extract((const unsigned char *)"+IPD,99999:a", 12, &off, &dl, &used), -EBADMSG);
}

ZTEST(at_ipd, test_two_frames_returns_first_and_consumed_offset)
{
	static const unsigned char b[] = "+IPD,2:ab+IPD,2:cd";
	size_t off, dl, used;

	zassert_ok(at_ipd_extract(b, sizeof(b) - 1, &off, &dl, &used));
	zassert_equal(memcmp(b + off, "ab", 2), 0);
	zassert_equal(used, 9);

	zassert_ok(at_ipd_extract(b + used, sizeof(b) - 1 - used, &off, &dl, &used));
	zassert_equal(memcmp(b + 9 + off, "cd", 2), 0);
}

ZTEST(at_ipd, test_zero_length_frame)
{
	size_t off, dl, used;

	zassert_ok(at_ipd_extract((const unsigned char *)"+IPD,0:", 7, &off, &dl, &used));
	zassert_equal(dl, 0);
}
