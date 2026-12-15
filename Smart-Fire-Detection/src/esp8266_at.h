#ifndef ESP8266_AT_H
#define ESP8266_AT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Wi-Fi through an ESP8266 running the stock AT firmware. All Wi-Fi work
 * (association, DHCP, TCP) is done by the ESP8266's own predefined AT
 * command set; this file only drives it over the custom UART driver.
 */

int  esp8266_uart_init(uint32_t baud);                     /* USART6 + RX interrupt */
int  esp8266_init(void);                                   /* reset + AT + station mode */
int  esp8266_join_ap(const char *ssid, const char *password);
bool esp8266_is_joined(void);
void esp8266_drop_join(void);   /* forget the join: the next send re-associates first */

/* Raw TCP client (used as the MQTT transport). */
int  esp8266_tcp_open(const char *ip, uint16_t port);
int  esp8266_tcp_write(const uint8_t *data, size_t len);          /* CIPSEND + data, waits SEND OK */
/* Waits for one "+IPD" frame; returns bytes copied, -ETIMEDOUT, -ECONNRESET ("CLOSED"). */
int  esp8266_tcp_read(uint8_t *buf, size_t max, int32_t timeout_ms);
void esp8266_tcp_close(void);

#endif
