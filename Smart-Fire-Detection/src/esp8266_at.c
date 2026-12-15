
#include "esp8266_at.h"
#include "usart.h"
#include "app_config.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "at_ipd.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

LOG_MODULE_REGISTER(esp8266, LOG_LEVEL_INF);

static my_usart_t esp_uart;
static bool joined;
static uint32_t cfg_baud;

int esp8266_uart_init(uint32_t baud)
{
    int r;

    cfg_baud = baud;
    my_usart_create(&esp_uart, GPIOC, USART6, 6U, 7U);

    r = usart_init(&esp_uart, baud);
    if (r < 0) {
        return r;
    }

    return usart_rx_irq_enable(&esp_uart);
}

static int at_cmd(const char *cmd,
                  const char *const *tokens,
                  size_t n,
                  int32_t timeout_ms)
{
    int ret;

    usart_rx_flush();

    ret = usart_write_string(&esp_uart, cmd);

    if (ret == 0) {
        ret = usart_write_string(&esp_uart, "\r\n");
    }

    if (ret < 0) {
        return ret;
    }

    return usart_wait_for(tokens, n, timeout_ms);
}

static int at_ok(const char *cmd, int32_t timeout_ms)
{
    static const char *const t[] = {
        "OK", "ERROR", "FAIL"
    };

    int r = at_cmd(cmd, t, ARRAY_SIZE(t), timeout_ms);

    if (r == 0) {
        return 0;
    }

    return (r < 0) ? r : -EIO;
}

/* Speeds a stock ESP8266 AT firmware is commonly found at. */
static const uint32_t baud_candidates[] = { 115200U, 9600U, 57600U, 38400U, 19200U };

/* Is there an ESP8266 answering "AT" with "OK" at this speed? */
static bool probe_baud(uint32_t baud)
{
    (void)usart_set_baud(&esp_uart, baud);
    k_msleep(20);

    for (int i = 0; i < 2; i++) {
        if (at_ok("AT", 600) == 0) {
            return true;
        }
    }
    return false;
}

/*
 * A wrong UART speed is the classic reason for "the firmware only sends AT
 * commands and nothing ever comes back": the module (default 115200 on most
 * AT firmwares, 9600 on older ones) simply cannot understand us. Try the
 * configured speed first, then the usual ones.
 */
static int find_baud(void)
{
    if (probe_baud(cfg_baud)) {
        return 0;
    }
    for (size_t i = 0U; i < ARRAY_SIZE(baud_candidates); i++) {
        if (baud_candidates[i] == cfg_baud) {
            continue;
        }
        if (probe_baud(baud_candidates[i])) {
            LOG_WRN("ESP8266 answers at %u baud, not the configured %u - using %u "
                    "(set ESP_UART_BAUD to %u to skip the search)",
                    (unsigned int)baud_candidates[i], (unsigned int)cfg_baud,
                    (unsigned int)baud_candidates[i], (unsigned int)baud_candidates[i]);
            cfg_baud = baud_candidates[i];
            return 0;
        }
    }
    (void)usart_set_baud(&esp_uart, cfg_baud);
    return -ENODEV;
}

int esp8266_init(void)
{
    static const char *const ready[] = {
        "ready"
    };

    int ret;

    joined = false;

    if (find_baud() < 0) {
        LOG_ERR("ESP8266 does not answer 'AT' at any speed - check: PC6 -> ESP RX, "
                "PC7 <- ESP TX (not swapped), common GND, 3.3 V supply >= 300 mA, "
                "CH_PD/EN pulled high");
        return -ENODEV;
    }
    LOG_INF("ESP8266 answers at %u baud", (unsigned int)cfg_baud);

    /* clean start; the boot banner is noise, so a missing "ready" is not fatal */
    (void)at_cmd("AT+RST", ready, ARRAY_SIZE(ready), 6000);
    k_msleep(500);

    ret = -ENODEV;
    for (int i = 0; i < 5; i++) {
        ret = at_ok("AT", 1000);

        if (ret == 0) {
            break;
        }

        k_msleep(300);
    }

    if ((ret < 0) && (find_baud() < 0)) {     /* reset can fall back to the default speed */
        LOG_ERR("no reply to AT after reset");
        return -ENODEV;
    }

    ret = at_ok("ATE0", 1000);

    if (ret < 0) {
        return ret;
    }

    ret = at_ok("AT+CWMODE=1", 2000);

    if (ret < 0) {
        return ret;
    }

    return at_ok("AT+CIPMUX=0", 2000);
}

int esp8266_join_ap(const char *ssid, const char *password)
{
    char cmd[128];

    int n = snprintf(cmd, sizeof(cmd),
                     "AT+CWJAP=\"%s\",\"%s\"",
                     ssid, password);

    int ret;

    if ((n < 0) || ((size_t)n >= sizeof(cmd))) {
        return -EINVAL;
    }

    LOG_INF("joining AP \"%s\"", ssid);
    ret = at_ok(cmd, 25000);

    joined = (ret == 0);
    if (ret < 0) {
        LOG_WRN("CWJAP failed: %d", ret);
    }

    return ret;
}

bool esp8266_is_joined(void)
{
    return joined;
}

void esp8266_drop_join(void)
{
    joined = false;      /* force a new AT+CWJAP before the next send */
}

int esp8266_tcp_open(const char *ip, uint16_t port)
{
    char cmd[96];
    int n, ret;

    if (ip == NULL) {
        return -EINVAL;
    }

    /* close a stale connection, ignore "ERROR" if there was none */
    (void)at_ok("AT+CIPCLOSE", 1000);

    n = snprintf(cmd, sizeof(cmd), "AT+CIPSTART=\"TCP\",\"%s\",%u",
                 ip, (unsigned int)port);
    if ((n < 0) || ((size_t)n >= sizeof(cmd))) {
        return -EINVAL;
    }

    LOG_DBG("TCP connect %s:%u", ip, (unsigned int)port);
    ret = at_ok(cmd, 10000);
    if (ret < 0) {
        LOG_ERR("CIPSTART failed (%d) - is the broker reachable on %s:%u?",
                ret, ip, (unsigned int)port);
        return (ret == -EIO) ? -ECONNREFUSED : ret;
    }
    return 0;
}

int esp8266_tcp_write(const uint8_t *data, size_t len)
{
    static const char *const prompt[] = { ">", "ERROR" };
    static const char *const sent[]   = { "SEND OK", "SEND FAIL", "ERROR" };

    char cmd[32];
    int n, ret;

    if ((data == NULL) || (len == 0U) || (len > 2048U)) {
        return -EINVAL;
    }

    n = snprintf(cmd, sizeof(cmd), "AT+CIPSEND=%u", (unsigned int)len);
    if ((n < 0) || ((size_t)n >= sizeof(cmd))) {
        return -EINVAL;
    }

    ret = at_cmd(cmd, prompt, ARRAY_SIZE(prompt), 3000);
    if (ret != 0) {
        LOG_ERR("no '>' prompt after CIPSEND (%d)", ret);
        return (ret < 0) ? ret : -EIO;
    }

    LOG_DBG("sending %u bytes", (unsigned int)len);
    ret = usart_write_bytes(&esp_uart, data, len);
    if (ret < 0) {
        LOG_ERR("UART write failed (%d)", ret);
        return ret;
    }

    ret = usart_wait_for(sent, ARRAY_SIZE(sent), 5000);
    if (ret != 0) {
        LOG_ERR("data not confirmed with SEND OK (%d)", ret);
        return (ret < 0) ? ret : -EIO;
    }
    return 0;
}

int esp8266_tcp_read(uint8_t *buf, size_t max, int32_t timeout_ms)
{
    static const uint8_t closed[] = { 'C', 'L', 'O', 'S', 'E', 'D' };
    uint8_t snap[512];
    int64_t end = k_uptime_get() + timeout_ms;

    if ((buf == NULL) || (max == 0U)) {
        return -EINVAL;
    }

    for (;;) {
        size_t n = usart_rx_snapshot(snap, sizeof(snap));
        size_t off, dlen, used;
        int r = at_ipd_extract(snap, n, &off, &dlen, &used);

        if (r == 0) {
            size_t copy = (dlen < max) ? dlen : max;

            memcpy(buf, snap + off, copy);
            usart_rx_consume(used);
            if (dlen > max) {
                LOG_WRN("received %u bytes, only %u fit", (unsigned int)dlen,
                        (unsigned int)max);
            }
            return (int)copy;
        }
        if (r == -EBADMSG) {
            usart_rx_consume(n);
            return -EBADMSG;
        }
        /* no data frame yet: did the peer hang up? */
        for (size_t i = 0U; (n >= sizeof(closed)) && (i <= n - sizeof(closed)); i++) {
            if (memcmp(snap + i, closed, sizeof(closed)) == 0) {
                return -ECONNRESET;
            }
        }

        int64_t left = end - k_uptime_get();

        if (left <= 0) {
            return -ETIMEDOUT;
        }
        (void)usart_rx_wait_activity((int32_t)left);
    }
}

void esp8266_tcp_close(void)
{
    (void)at_ok("AT+CIPCLOSE", 1000);
    LOG_DBG("rx errors=%u overflows=%u",
            (unsigned int)usart_rx_error_count(),
            (unsigned int)usart_rx_overflow_count());
}
