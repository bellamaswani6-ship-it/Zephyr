#include "at_ipd.h"

#include <errno.h>
#include <stdbool.h>

#define IPD_MAX_LEN    2048U
#define IPD_HDR_MAX    48U

static bool match_at(const unsigned char *b, size_t len, size_t pos, const char *s)
{
	for (size_t i = 0U; s[i] != '\0'; i++) {
		if ((pos + i >= len) || (b[pos + i] != (unsigned char)s[i])) {
			return false;
		}
	}
	return true;
}

int at_ipd_extract(const unsigned char *buf, size_t len,
		   size_t *data_off, size_t *data_len, size_t *consumed)
{
	for (size_t i = 0U; i + 5U <= len; i++) {
		if (!match_at(buf, len, i, "+IPD,")) {
			continue;
		}

		size_t p = i + 5U;
		size_t n = 0U;
		size_t digits = 0U;

		while ((p < len) && (buf[p] >= '0') && (buf[p] <= '9')) {
			n = (n * 10U) + (size_t)(buf[p] - '0');
			if (n > IPD_MAX_LEN) {
				return -EBADMSG;
			}
			digits++;
			p++;
		}
		if (p >= len) {
			return -EAGAIN;             /* header still arriving */
		}
		if (digits == 0U) {
			return -EBADMSG;
		}

		/* skip optional ,"ip",port up to the ':' */
		size_t hdr_start = p;

		while ((p < len) && (buf[p] != ':')) {
			if ((p - hdr_start) > IPD_HDR_MAX) {
				return -EBADMSG;
			}
			p++;
		}
		if (p >= len) {
			return -EAGAIN;
		}
		p++;                                /* skip ':' */

		if ((len - p) < n) {
			return -EAGAIN;             /* payload still arriving */
		}
		*data_off = p;
		*data_len = n;
		*consumed = p + n;
		return 0;
	}
	return -EAGAIN;
}
