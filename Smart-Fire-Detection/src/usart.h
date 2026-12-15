#ifndef USART_H
#define USART_H

#include <stdint.h>
#include <stddef.h>
#include "stm32f4xx.h"

/* C port of your my_usart class. Same pin handling (GPIO port + tx/rx pin
 * numbers + USART instance), same write / read / read_string / write_string. */
#define USART_LINE_MAX  64U

typedef struct {
	GPIO_TypeDef  *g;        /* GPIO port holding the pins          */
	USART_TypeDef *port;     /* USART1 / USART2 / USART6            */
	uint32_t       tx;       /* TX pin number                       */
	uint32_t       rx;       /* RX pin number                       */
	char           buf[USART_LINE_MAX];   /* used by usart_read_string */
	uint32_t       line_i;
} my_usart_t;

void my_usart_create(my_usart_t *u, GPIO_TypeDef *g_port, USART_TypeDef *p,
		     uint32_t tx, uint32_t rx);
int  usart_init(my_usart_t *u, uint32_t baud);
/* Change the speed of an initialised port (used by the ESP8266 baud auto-detect). */
int  usart_set_baud(my_usart_t *u, uint32_t baud);

/* Polling TX (as in your driver). Return 0 or -ETIMEDOUT. */
int  usart_write(my_usart_t *u, char c);
int  usart_write_string(my_usart_t *u, const char *s);
int  usart_write_bytes(my_usart_t *u, const uint8_t *d, size_t n);

/* Polling RX (as in your driver). Only use while the RX interrupt is OFF. */
uint8_t usart_read(my_usart_t *u);
char   *usart_read_string(my_usart_t *u);

/* Interrupt RX into one flat array (no ring buffer). USART6 only. */
int  usart_rx_irq_enable(my_usart_t *u);
void usart_rx_flush(void);
/* Sleep until one of tokens[] shows up in the RX array.
 * Returns token index, or -ETIMEDOUT. */
int  usart_wait_for(const char *const *tokens, size_t ntokens, int32_t timeout_ms);
/* Binary-safe access (MQTT packets contain 0x00 bytes, strstr() cannot see them). */
size_t usart_rx_snapshot(uint8_t *dst, size_t max);   /* copy of what has arrived so far */
void   usart_rx_consume(size_t n);                    /* drop the first n bytes */
int    usart_rx_wait_activity(int32_t timeout_ms);    /* 0 = new byte, -ETIMEDOUT */
uint32_t usart_rx_error_count(void);
uint32_t usart_rx_overflow_count(void);

#endif
