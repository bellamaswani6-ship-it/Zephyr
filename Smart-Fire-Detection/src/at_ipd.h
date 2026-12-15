#ifndef AT_IPD_H
#define AT_IPD_H

#include <stddef.h>

/*
 * The ESP8266 AT firmware delivers received TCP data as
 *     +IPD,<len>:<len raw bytes>          (single-connection mode)
 *     +IPD,<len>,"ip",port:<raw bytes>    (when AT+CIPDINFO=1)
 * mixed with other lines such as "SEND OK". This finds the first complete
 * frame in a raw byte buffer (binary-safe, MQTT packets contain 0x00).
 *
 * Returns 0 and fills data_off/data_len/consumed (consumed = offset just past
 * the frame, i.e. how many bytes may be dropped), -EAGAIN if no complete
 * frame is present yet, -EBADMSG if a "+IPD," header is malformed.
 */
int at_ipd_extract(const unsigned char *buf, size_t len,
		   size_t *data_off, size_t *data_len, size_t *consumed);

#endif
