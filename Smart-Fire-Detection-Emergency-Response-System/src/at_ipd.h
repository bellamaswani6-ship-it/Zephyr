#ifndef AT_IPD_H
#define AT_IPD_H

#include <stddef.h>
int at_ipd_extract(const unsigned char *buf, size_t len,
		   size_t *data_off, size_t *data_len, size_t *consumed);

#endif
