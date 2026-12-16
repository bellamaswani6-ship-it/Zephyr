#ifndef USART_H
#define USART_H

#include <stdint.h>
#include <stddef.h>
#include "stm32f4xx.h"
#define USART_LINE_MAX  64U

typedef struct {
	GPIO_TypeDef  *g;        
	USART_TypeDef *port;     
	uint32_t       tx;      
	uint32_t       rx;      
	char           buf[USART_LINE_MAX];   
	uint32_t       line_i;
} my_usart_t;

void my_usart_create(my_usart_t *u, GPIO_TypeDef *g_port, USART_TypeDef *p,
		     uint32_t tx, uint32_t rx);
int  usart_init(my_usart_t *u, uint32_t baud);
int  usart_set_baud(my_usart_t *u, uint32_t baud);


int  usart_write(my_usart_t *u, char c);
int  usart_write_string(my_usart_t *u, const char *s);
int  usart_write_bytes(my_usart_t *u, const uint8_t *d, size_t n);

uint8_t usart_read(my_usart_t *u);
char   *usart_read_string(my_usart_t *u);

int  usart_rx_irq_enable(my_usart_t *u);
void usart_rx_flush(void);

int  usart_wait_for(const char *const *tokens, size_t ntokens, int32_t timeout_ms);

size_t usart_rx_snapshot(uint8_t *dst, size_t max);   
void   usart_rx_consume(size_t n);                    
int    usart_rx_wait_activity(int32_t timeout_ms);   
uint32_t usart_rx_error_count(void);
uint32_t usart_rx_overflow_count(void);

#endif
