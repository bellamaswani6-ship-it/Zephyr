/*
 * Host simulation of the whole ESP8266 path.
 *
 *   firmware code (REAL, unmodified logic):  usart.c, esp8266_at.c, app_mqtt.c,
 *                                            mqtt_session.c, mqtt_packet.c, at_ipd.c, alert_format.c
 *   fake hardware (this file):               a UART + an ESP8266 AT firmware that opens a
 *                                            real TCP connection to a real MQTT broker.
 *
 * It reproduces the nasty details of a real module: command echo, a boot banner full of
 * 0x00 bytes before "ready", "WIFI CONNECTED/GOT IP" chatter, "+IPD" framing, "SEND OK",
 * and a module that is simply running at a different baud rate than the firmware.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>

#include "stm32f4xx.h"
#include "alert_format.h"
#include "app_mqtt.h"
#include "esp8266_at.h"
#include "app_config.h"

/* ---------- fake registers / irq ---------- */
GPIO_TypeDef sim_gpioc;
USART_TypeDef sim_usart1, sim_usart2, sim_usart6 = { .SR = 0xC0U };
RCC_TypeDef sim_rcc;
pthread_mutex_t sim_irq_mutex = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
void (*sim_isr)(const void *);

static int64_t t0_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static int64_t start_ms;

void sim_log(const char *lvl, const char *mod, const char *fmt, ...)
{
	va_list ap;
	printf("[%6.2fs] <%s> %-8s ", (double)(t0_ms() - start_ms) / 1000.0, lvl, mod);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	printf("\n");
	fflush(stdout);
}

/* ---------- scenario ---------- */
static uint32_t esp_baud = 115200;
static uint32_t fw_baud = 115200;
static const char *esp_ssid = WIFI_SSID;
static const char *esp_pass = WIFI_PASSWORD;
static int broker_port = 1883;
static bool verbose_wire = false;
static int count = 1;

/* ---------- byte pipes ---------- */
static pthread_mutex_t txq_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t txq_c = PTHREAD_COND_INITIALIZER;
static uint8_t txq[8192];
static size_t txq_w, txq_r;
static volatile uint8_t rx_byte_reg;
static pthread_mutex_t esp_out_m = PTHREAD_MUTEX_INITIALIZER;

void sim_uart_tx(uint8_t b)         /* called by usart_write(): STM32 -> ESP */
{
	pthread_mutex_lock(&txq_m);
	txq[txq_w++ % sizeof(txq)] = b;
	pthread_cond_signal(&txq_c);
	pthread_mutex_unlock(&txq_m);
}

uint8_t sim_uart_rx_dr(void)        /* called by the ISR: reads DR */
{
	return rx_byte_reg;
}

static void deliver(uint8_t b)      /* ESP -> STM32 through the real ISR */
{
	pthread_mutex_lock(&sim_irq_mutex);
	rx_byte_reg = b;
	sim_usart6.SR = 0xC0U | USART_SR_RXNE;
	if (sim_isr != NULL) { sim_isr(NULL); }
	sim_usart6.SR = 0xC0U;
	pthread_mutex_unlock(&sim_irq_mutex);
}

static void esp_out(const void *d, size_t n)
{
	const uint8_t *p = d;
	pthread_mutex_lock(&esp_out_m);
	for (size_t i = 0; i < n; i++) { deliver(p[i]); }
	pthread_mutex_unlock(&esp_out_m);
}
static void esp_str(const char *s) { esp_out(s, strlen(s)); }

/* ---------- the fake ESP8266 ---------- */
static int sock = -1;
static bool joined, echo = true, autoconnect;
static pthread_t reader_th;

static void *sock_reader(void *arg)
{
	int fd = (int)(intptr_t)arg;
	uint8_t buf[256];
	for (;;) {
		ssize_t n = read(fd, buf, sizeof(buf));
		if (n <= 0) { break; }
		char hdr[32];
		int h = snprintf(hdr, sizeof(hdr), "\r\n+IPD,%d:", (int)n);
		pthread_mutex_lock(&esp_out_m);          /* keep the frame contiguous */
		for (int i = 0; i < h; i++) { deliver((uint8_t)hdr[i]); }
		for (ssize_t i = 0; i < n; i++) { deliver(buf[i]); }
		pthread_mutex_unlock(&esp_out_m);
	}
	return NULL;
}

static void esp_command(const char *cmd)
{
	int a, b, c, d, port;
	char ip[64], ssid[64], pw[64];

	if (verbose_wire) { printf("            wire> %s\n", cmd); fflush(stdout); }

	if (strcmp(cmd, "AT") == 0) {
		esp_str("\r\nOK\r\n");
	} else if (strcmp(cmd, "AT+RST") == 0) {
		esp_str("\r\nOK\r\n");
		if (sock >= 0) { close(sock); sock = -1; }
		echo = true;
		usleep(300 * 1000);
		/* boot banner at 74880 baud, read at the wrong speed: garbage incl. 0x00 bytes */
		static const uint8_t junk[] = { 0xFA, 0x00, 0x9E, 0x00, 0xFE, 0x00, 'e', 't', 's', ' ',
			0x00, 0x1C, 0x00, 'r', 's', 't', 0x00, 0xE0, 0x00, '\r', '\n' };
		esp_out(junk, sizeof(junk));
		esp_str("\r\nready\r\n");
		if (autoconnect) { usleep(100 * 1000); esp_str("WIFI CONNECTED\r\nWIFI GOT IP\r\n"); joined = true; }
	} else if (strcmp(cmd, "ATE0") == 0) {
		echo = false;
		esp_str("\r\nOK\r\n");
	} else if ((strcmp(cmd, "AT+CWMODE=1") == 0) || (strcmp(cmd, "AT+CIPMUX=0") == 0)) {
		esp_str("\r\nOK\r\n");
	} else if (sscanf(cmd, "AT+CWJAP=\"%63[^\"]\",\"%63[^\"]\"", ssid, pw) == 2) {
		usleep(400 * 1000);
		if (!strcmp(ssid, esp_ssid) && !strcmp(pw, esp_pass)) {
			joined = true; autoconnect = true;
			esp_str("WIFI CONNECTED\r\nWIFI GOT IP\r\n\r\nOK\r\n");
		} else {
			esp_str("+CWJAP:1\r\n\r\nFAIL\r\n");
		}
	} else if (strcmp(cmd, "AT+CIPCLOSE") == 0) {
		if (sock >= 0) { close(sock); sock = -1; esp_str("CLOSED\r\n\r\nOK\r\n"); }
		else { esp_str("link is not valid\r\n\r\nERROR\r\n"); }
	} else if (sscanf(cmd, "AT+CIPSTART=\"TCP\",\"%63[^\"]\",%d", ip, &port) == 2) {
		(void)a; (void)b; (void)c; (void)d;
		if (!joined) { esp_str("ERROR\r\n"); return; }
		if (sock >= 0) { esp_str("ALREADY CONNECTED\r\n\r\nERROR\r\n"); return; }
		int fd = socket(AF_INET, SOCK_STREAM, 0);
		struct sockaddr_in sa = { .sin_family = AF_INET, .sin_port = htons((uint16_t)broker_port) };
		inet_pton(AF_INET, "127.0.0.1", &sa.sin_addr);       /* every IP maps to the local broker */
		if (connect(fd, (void *)&sa, sizeof(sa)) < 0) {
			close(fd);
			esp_str("ERROR\r\nCLOSED\r\n");
		} else {
			sock = fd;
			pthread_create(&reader_th, NULL, sock_reader, (void *)(intptr_t)fd);
			esp_str("CONNECT\r\n\r\nOK\r\n");
		}
	} else {
		esp_str("\r\nERROR\r\n");
	}
}

static void *esp_thread(void *arg)
{
	char line[256];
	size_t li = 0, need = 0, got = 0;
	uint8_t data[2048];
	bool in_data = false;

	(void)arg;
	for (;;) {
		pthread_mutex_lock(&txq_m);
		while (txq_r == txq_w) { pthread_cond_wait(&txq_c, &txq_m); }
		uint8_t b = txq[txq_r++ % sizeof(txq)];
		pthread_mutex_unlock(&txq_m);

		/* wrong baud rate -> the module sees garbage and answers with garbage */
		uint32_t want = (16000000U + esp_baud / 2U) / esp_baud;
		if (sim_usart6.BRR != want) {
			if (b == '\n') { static const uint8_t g[] = { 0xFE, 0x00, 0x80, 0x00 }; esp_out(g, sizeof(g)); }
			continue;
		}

		if (in_data) {
			data[got++] = b;
			if (got == need) {
				in_data = false;
				if (sock >= 0) { (void)write(sock, data, got); }
				char r[64];
				snprintf(r, sizeof(r), "\r\nRecv %zu bytes\r\n\r\nSEND OK\r\n", got);
				esp_str(r);
			}
			continue;
		}

		if (echo) { esp_out(&b, 1); }
		if (b == '\n') {
			line[li] = '\0';
			li = 0;
			if (line[0] == '\0') { continue; }
			size_t n;
			if (sscanf(line, "AT+CIPSEND=%zu", &n) == 1) {
				if (sock < 0) { esp_str("link is not valid\r\n\r\nERROR\r\n"); continue; }
				if (verbose_wire) { printf("            wire> %s (then %zu data bytes)\n", line, n); fflush(stdout); }
				esp_str("\r\nOK\r\n> ");
				in_data = true; need = n; got = 0;
			} else {
				esp_command(line);
			}
		} else if ((b != '\r') && (li < sizeof(line) - 1)) {
			line[li++] = (char)b;
		}
	}
	return NULL;
}

/* ---------- test driver ---------- */
int main(int argc, char **argv)
{
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--esp-baud") && i + 1 < argc) { esp_baud = (uint32_t)atoi(argv[++i]); }
		else if (!strcmp(argv[i], "--fw-baud") && i + 1 < argc) { fw_baud = (uint32_t)atoi(argv[++i]); }
		else if (!strcmp(argv[i], "--esp-pass") && i + 1 < argc) { esp_pass = argv[++i]; }
		else if (!strcmp(argv[i], "--broker-port") && i + 1 < argc) { broker_port = atoi(argv[++i]); }
		else if (!strcmp(argv[i], "--count") && i + 1 < argc) { count = atoi(argv[++i]); }
		else if (!strcmp(argv[i], "--wire")) { verbose_wire = true; }
	}
	start_ms = t0_ms();

	pthread_t th;
	pthread_create(&th, NULL, esp_thread, NULL);

	printf("scenario: module at %u baud, firmware configured for %u baud, broker port %d, wifi password %s\n",
	       esp_baud, fw_baud, broker_port, strcmp(esp_pass, WIFI_PASSWORD) ? "REJECTED" : "ok");

	int r = esp8266_uart_init(fw_baud);
	if (r < 0) { printf("uart init failed %d\n", r); return 2; }

	int failures = 0;

	for (int k = 1; k <= count; k++) {
		struct alert_msg m = { .seq = (uint32_t)k, .time_valid = true, .hour = 14, .min = (uint8_t)(4 + k),
				       .temp_centi_c = 6000 + k, .adc_raw = 2457 };
		int64_t t = t0_ms();

		r = app_mqtt_deliver(&m);
		printf("RESULT #%d: app_mqtt_deliver() = %d (%s) after %.1f s\n", k, r,
		       r == 0 ? "DELIVERED" : "FAILED", (double)(t0_ms() - t) / 1000.0);
		failures += (r != 0);
		if (k < count) { sleep(1); }
	}
	return failures ? 1 : 0;
}
