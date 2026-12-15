#include "usart.h"

#include <zephyr/kernel.h>
#include <zephyr/devicetree.h>
#include <zephyr/irq.h>
#include <zephyr/logging/log.h>
#include <errno.h>
#include <stdbool.h>
#include <string.h>

LOG_MODULE_REGISTER(usart, LOG_LEVEL_INF);

#define USART_IRQ_PRIO   2
#define RX_BUF_SIZE      512U
#define TX_TIMEOUT       200000U

/* PCLK from the board DTS (16 MHz HSI, prescalers 1) */
#define PCLK2_HZ (DT_PROP(DT_NODELABEL(rcc), clock_frequency) / \
		  DT_PROP(DT_NODELABEL(rcc), ahb_prescaler) /   \
		  DT_PROP(DT_NODELABEL(rcc), apb2_prescaler))
#define PCLK1_HZ (DT_PROP(DT_NODELABEL(rcc), clock_frequency) / \
		  DT_PROP(DT_NODELABEL(rcc), ahb_prescaler) /   \
		  DT_PROP(DT_NODELABEL(rcc), apb1_prescaler))

/* ---- single flat receive array, filled by the ISR ---- */
static char rx_buf[RX_BUF_SIZE];
static volatile uint32_t rx_len;
static volatile uint32_t err_cnt, ovf_cnt;
static K_SEM_DEFINE(rx_sem, 0, 1);
static my_usart_t *irq_owner;

void my_usart_create(my_usart_t *u, GPIO_TypeDef *g_port, USART_TypeDef *p,
		     uint32_t tx, uint32_t rx)
{
	u->g = g_port;
	u->port = p;
	u->tx = tx;
	u->rx = rx;
	u->line_i = 0U;
}

static uint32_t usart_pclk(const my_usart_t *u)
{
	return (u->port == USART2) ? PCLK1_HZ : PCLK2_HZ;
}

int usart_set_baud(my_usart_t *u, uint32_t baud)
{
	if ((u == NULL) || (baud == 0U)) {
		return -EINVAL;
	}
	u->port->BRR = (usart_pclk(u) + (baud / 2U)) / baud;   /* 16 MHz, 9600 -> 0x0683 */
	return 0;
}

int usart_init(my_usart_t *u, uint32_t baud)
{
	uint8_t i, j;
	uint32_t pclk;

	if ((u == NULL) || (baud == 0U)) {
		return -EINVAL;
	}

	/* GPIO clock (same formula as your driver) */
	RCC->AHB1ENR |= (1U << (((uint32_t)u->g - AHB1PERIPH_BASE) / 0x400U));

	if (u->port == USART1) {
		RCC->APB2ENR |= (1U << 4);
		pclk = PCLK2_HZ;
	} else if (u->port == USART2) {
		RCC->APB1ENR |= (1U << 17);
		pclk = PCLK1_HZ;
	} else if (u->port == USART6) {
		RCC->APB2ENR |= (1U << 5);
		pclk = PCLK2_HZ;
	} else {
		return -ENOTSUP;
	}
	(void)RCC->APB2ENR;

	i = (u->tx > 7U) ? 1U : 0U;          /* AFR[0] or AFR[1] */
	/* USART1/2 = AF7, USART6 = AF8 (your driver used AF7 for USART6) */
	j = (u->port == USART6) ? 8U : 7U;

	u->g->MODER &= ~(3U << (2U * u->tx));
	u->g->MODER |=  (2U << (2U * u->tx));
	u->g->AFR[i] &= ~(0xFU << (4U * (u->tx % 8U)));
	u->g->AFR[i] |=  ((uint32_t)j << (4U * (u->tx % 8U)));

	u->g->MODER &= ~(3U << (2U * u->rx));
	u->g->MODER |=  (2U << (2U * u->rx));
	u->g->PUPDR &= ~(3U << (2U * u->rx));
	u->g->PUPDR |=  (1U << (2U * u->rx)); /* RX pull-up: idle high */
	u->g->AFR[i] &= ~(0xFU << (4U * (u->rx % 8U)));
	u->g->AFR[i] |=  ((uint32_t)j << (4U * (u->rx % 8U)));

	u->port->CR1 = 0U;
	u->port->CR2 = 0U;
	u->port->CR3 = 0U;
	(void)usart_set_baud(u, baud);
	u->port->CR1 |= (1U << 2);    /* RE */
	u->port->CR1 |= (1U << 3);    /* TE */
	u->port->CR1 |= (1U << 13);   /* UE */
	u->line_i = 0U;
	LOG_INF("USART init: baud=%u BRR=0x%04x pclk=%u Hz",
		(unsigned int)baud, (unsigned int)u->port->BRR, (unsigned int)pclk);
	return 0;
}

/* ---------------- polling TX (your write / write_string) ---------------- */
int usart_write(my_usart_t *u, char c)
{
	uint32_t t = TX_TIMEOUT;

	while (!((u->port->SR >> 7) & 1U)) {          /* TXE */
		if (--t == 0U) {
			return -ETIMEDOUT;
		}
	}
	u->port->DR = (uint8_t)c;
	t = TX_TIMEOUT;
	while (!((u->port->SR >> 6) & 1U)) {          /* TC  */
		if (--t == 0U) {
			return -ETIMEDOUT;
		}
	}
	return 0;
}

int usart_write_string(my_usart_t *u, const char *s)
{
	while (*s) {
		int r = usart_write(u, *s++);

		if (r < 0) {
			return r;
		}
	}
	return 0;
}

int usart_write_bytes(my_usart_t *u, const uint8_t *d, size_t n)
{
	for (size_t k = 0U; k < n; k++) {
		int r = usart_write(u, (char)d[k]);

		if (r < 0) {
			return r;
		}
	}
	return 0;
}

/* ---------------- polling RX (your read / read_string) ---------------- */
uint8_t usart_read(my_usart_t *u)
{
	while (!((u->port->SR >> 5) & 1U)) {          /* RXNE */
	}
	return (uint8_t)u->port->DR;
}

char *usart_read_string(my_usart_t *u)
{
	uint8_t c = usart_read(u);

	if ((c == '\r') || (c == '\n')) {
		u->buf[u->line_i] = '\0';
		u->line_i = 0U;
		return u->buf;
	}
	if (u->line_i < (USART_LINE_MAX - 1U)) {
		u->buf[u->line_i++] = (char)c;
	}
	return NULL;
}

/* ---------------- interrupt RX into the flat array ---------------- */
static void usart_rx_isr(const void *arg)
{
	ARG_UNUSED(arg);
	USART_TypeDef *p = irq_owner->port;
	uint32_t sr = p->SR;

	if (sr & (USART_SR_RXNE | USART_SR_ORE)) {
		uint8_t b = (uint8_t)p->DR;      /* SR then DR read clears ORE/FE/NE */

		if (sr & (USART_SR_ORE | USART_SR_FE | USART_SR_NE)) {
			err_cnt++;
		}
		if (!(sr & (USART_SR_FE | USART_SR_NE))) {
			if (rx_len < (RX_BUF_SIZE - 1U)) {
				rx_buf[rx_len++] = (char)b;
				rx_buf[rx_len] = '\0';
			} else {
				ovf_cnt++;           /* full: newest bytes dropped */
			}
		}
		k_sem_give(&rx_sem);                 /* wake the waiting thread */
	}
}

int usart_rx_irq_enable(my_usart_t *u)
{
	if (u->port != USART6) {
		return -ENOTSUP;                      /* USART1/2 belong to Zephyr console */
	}
	irq_owner = u;
	usart_rx_flush();
	IRQ_CONNECT(USART6_IRQn, USART_IRQ_PRIO, usart_rx_isr, NULL, 0);
	irq_enable(USART6_IRQn);
	u->port->CR1 |= USART_CR1_RXNEIE;
	return 0;
}

void usart_rx_flush(void)
{
	unsigned int key = irq_lock();

	rx_len = 0U;
	rx_buf[0] = '\0';
	irq_unlock(key);
	k_sem_reset(&rx_sem);
}

/* memcmp-based (not strstr): the ESP8266 boot banner / noise contains 0x00 bytes,
 * and strstr() stops at the first one, hiding "ready" / "OK" that follows it. */
static bool buf_has(const char *buf, size_t len, const char *tok)
{
	size_t tl = strlen(tok);

	if ((tl == 0U) || (len < tl)) {
		return false;
	}
	for (size_t i = 0U; i + tl <= len; i++) {
		if (memcmp(buf + i, tok, tl) == 0) {
			return true;
		}
	}
	return false;
}

int usart_wait_for(const char *const *tokens, size_t ntokens, int32_t timeout_ms)
{
	int64_t end = k_uptime_get() + timeout_ms;
	char snap[RX_BUF_SIZE];

	for (;;) {
		int found = -1;
		unsigned int key = irq_lock();        /* short: just copy, scan outside the lock */
		size_t n = rx_len;

		memcpy(snap, rx_buf, n);
		irq_unlock(key);

		for (size_t i = 0U; i < ntokens; i++) {
			if (buf_has(snap, n, tokens[i])) {
				found = (int)i;
				break;
			}
		}
		if (found >= 0) {
			return found;
		}

		int64_t left = end - k_uptime_get();

		if (left <= 0) {
			LOG_WRN("timeout waiting for \"%s\" (%u bytes received, %u rx errors)",
				tokens[0], (unsigned int)n, (unsigned int)err_cnt);
			return -ETIMEDOUT;
		}
		(void)k_sem_take(&rx_sem, K_MSEC((int32_t)left));
	}
}

size_t usart_rx_snapshot(uint8_t *dst, size_t max)
{
	unsigned int key = irq_lock();
	size_t n = (rx_len < max) ? rx_len : max;

	memcpy(dst, rx_buf, n);
	irq_unlock(key);
	return n;
}

void usart_rx_consume(size_t n)
{
	unsigned int key = irq_lock();

	if (n >= rx_len) {
		rx_len = 0U;
		rx_buf[0] = '\0';
	} else {
		memmove(rx_buf, rx_buf + n, rx_len - n);
		rx_len -= (uint32_t)n;
		rx_buf[rx_len] = '\0';
	}
	irq_unlock(key);
}

int usart_rx_wait_activity(int32_t timeout_ms)
{
	return (k_sem_take(&rx_sem, K_MSEC(timeout_ms)) == 0) ? 0 : -ETIMEDOUT;
}

uint32_t usart_rx_error_count(void)    { return err_cnt; }
uint32_t usart_rx_overflow_count(void) { return ovf_cnt; }
