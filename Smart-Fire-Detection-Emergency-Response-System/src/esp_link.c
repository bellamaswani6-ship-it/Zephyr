#include "esp_link.h"
#include "usart.h"
#include "app_config.h"
#include "alert_format.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

LOG_MODULE_REGISTER(esp_link, LOG_LEVEL_INF);

#define ESP_RX_SIZE       512U
#define MQTT_PACKET_SIZE  320U
#define AT_TIMEOUT_MS    5000

static my_usart_t esp_uart;
static bool mqtt_connected;
static uint8_t mqtt_packet[MQTT_PACKET_SIZE];
static char rx_snapshot[ESP_RX_SIZE + 1U];

static int find_bytes(const uint8_t *data, size_t len, const char *needle)
{
    size_t n = strlen(needle);
    if (n == 0U || len < n) return -1;
    for (size_t i = 0U; i + n <= len; i++) {
        if (memcmp(data + i, needle, n) == 0) return (int)i;
    }
    return -1;
}

static size_t get_response(void)
{
    size_t n = usart_rx_snapshot((uint8_t *)rx_snapshot, ESP_RX_SIZE);
    rx_snapshot[n] = '\0';
    return n;
}

static int at_command(const char *cmd, const char *success,
                      const char *failure, int32_t timeout_ms)
{
    const char *tokens[2] = { success, failure };
    int ret;

    usart_rx_flush();
    ret = usart_write_string(&esp_uart, cmd);
    if (ret == 0) ret = usart_write_string(&esp_uart, "\r\n");
    if (ret < 0) return ret;

    ret = usart_wait_for(tokens, failure ? 2U : 1U, timeout_ms);
    if (ret < 0) return ret;
    return (ret == 0) ? 0 : -EIO;
}

static void escape_at_string(char *dst, size_t size, const char *src)
{
    size_t j = 0U;
    for (size_t i = 0U; src[i] != '\0' && j + 2U < size; i++) {
        if (src[i] == '"' || src[i] == '\\') dst[j++] = '\\';
        dst[j++] = src[i];
    }
    dst[j] = '\0';
}

static bool tcp_send(const uint8_t *data, size_t len)
{
    char cmd[32];
    const char *prompt[] = { ">", "ERROR" };
    const char *sent[] = { "SEND OK", "ERROR", "CLOSED" };
    int ret;

    if (len == 0U || len > 9999U) return false;
    snprintk(cmd, sizeof(cmd), "AT+CIPSEND=%u", (unsigned int)len);
    usart_rx_flush();
    if (usart_write_string(&esp_uart, cmd) < 0 ||
        usart_write_string(&esp_uart, "\r\n") < 0) return false;
    ret = usart_wait_for(prompt, 2U, 4000);
    if (ret != 0) return false;

    usart_rx_flush();
    if (usart_write_bytes(&esp_uart, data, len) < 0) return false;
    ret = usart_wait_for(sent, ARRAY_SIZE(sent), 6000);
    return ret == 0;
}

static size_t put_string(uint8_t *dst, const char *str)
{
    size_t n = strlen(str);
    dst[0] = (uint8_t)(n >> 8);
    dst[1] = (uint8_t)n;
    memcpy(dst + 2, str, n);
    return n + 2U;
}

static size_t put_remaining_length(uint8_t *dst, size_t len)
{
    size_t used = 0U;
    do {
        uint8_t digit = (uint8_t)(len % 128U);
        len /= 128U;
        if (len != 0U) digit |= 0x80U;
        dst[used++] = digit;
    } while (len != 0U && used < 4U);
    return used;
}

static size_t build_connect_packet(void)
{
    uint8_t body[200];
    char will_topic[96];
    size_t n = 0U, h = 0U;

    if (alert_build_topic(will_topic, sizeof(will_topic), MQTT_TOPIC_PREFIX,
                          ROOM_BLOCK_ID, ROOM_NUMBER, "status") < 0) return 0U;

    n += put_string(body + n, "MQTT");
    body[n++] = 4U;       /* MQTT 3.1.1 */
    body[n++] = 0x26U;    /* clean session + retained QoS 0 will */
    body[n++] = 0U;
    body[n++] = 30U;      /* keep-alive: 30 seconds */
    n += put_string(body + n, MQTT_CLIENT_ID);
    n += put_string(body + n, will_topic);
    n += put_string(body + n, "offline");

    mqtt_packet[h++] = 0x10U;
    h += put_remaining_length(mqtt_packet + h, n);
    if (h + n > sizeof(mqtt_packet)) return 0U;
    memcpy(mqtt_packet + h, body, n);
    return h + n;
}

static size_t build_publish_packet(const char *topic, const char *payload)
{
    size_t topic_len = strlen(topic), payload_len = strlen(payload);
    size_t remaining = 2U + topic_len + payload_len;
    size_t h = 0U;

    if (remaining + 5U > sizeof(mqtt_packet) || topic_len > 65535U) return 0U;
    mqtt_packet[h++] = 0x30U; /* PUBLISH, QoS 0, not retained */
    h += put_remaining_length(mqtt_packet + h, remaining);
    h += put_string(mqtt_packet + h, topic);
    memcpy(mqtt_packet + h, payload, payload_len);
    return h + payload_len;
}

static bool wait_for_connack(void)
{
    const char *token[] = { "+IPD," };
    int ret = usart_wait_for(token, 1U, 4000);
    if (ret < 0) return false;
    k_msleep(100);

    size_t n = get_response();
    int p = find_bytes((const uint8_t *)rx_snapshot, n, "+IPD,");
    if (p < 0) return false;
    size_t colon = (size_t)p;
    while (colon < n && rx_snapshot[colon] != ':') colon++;
    if (colon + 4U >= n || rx_snapshot[colon] != ':') return false;
    /* MQTT CONNACK: 20 02 00 00 (may follow an ASCII +IPD header). */
    const uint8_t *packet = (const uint8_t *)&rx_snapshot[colon + 1U];
    return packet[0] == 0x20U && packet[1] == 0x02U &&
           packet[2] == 0x00U && packet[3] == 0x00U;
}

static bool connect_link(void)
{
    char cmd[192], ssid[64], password[96];
    const char *ok_error[] = { "OK", "ERROR" };
    bool alive = false;

    mqtt_connected = false;
    LOG_INF("ESP8266: starting AT connection");
    for (int i = 0; i < 3; i++) {
        if (at_command("AT", "OK", "ERROR", 1000) == 0) { alive = true; break; }
        k_msleep(300);
    }
    if (!alive) {
        LOG_ERR("ESP8266 did not respond to AT");
        return false;
    }

    (void)at_command("ATE0", "OK", "ERROR", 1000);
    if (at_command("AT+CWMODE=1", "OK", "ERROR", 2000) < 0) return false;

    /* Check whether the module is already associated with an access point. */
    (void)at_command("AT+CWJAP?", "OK", "ERROR", 3000);
    size_t response_len = get_response();
    bool joined = find_bytes((const uint8_t *)rx_snapshot, response_len, "+CWJAP:") >= 0;
    if (!joined) {
        escape_at_string(ssid, sizeof(ssid), WIFI_SSID);
        escape_at_string(password, sizeof(password), WIFI_PASSWORD);
        snprintk(cmd, sizeof(cmd), "AT+CWJAP=\"%s\",\"%s\"", ssid, password);
        LOG_INF("ESP8266: joining Wi-Fi %s", WIFI_SSID);
        if (at_command(cmd, "OK", "FAIL", 25000) < 0) {
            LOG_ERR("ESP8266 Wi-Fi connection failed");
            return false;
        }
    }

    (void)at_command("AT+CIPMUX=0", "OK", "ERROR", 2000);
    (void)at_command("AT+CIPCLOSE", "OK", "ERROR", 1500);
    snprintk(cmd, sizeof(cmd), "AT+CIPSTART=\"TCP\",\"%s\",%u",
             MQTT_BROKER_IP, (unsigned int)MQTT_BROKER_PORT);
    if (at_command(cmd, "OK", "ERROR", 12000) < 0) {
        LOG_ERR("ESP8266 could not open TCP connection to broker");
        return false;
    }

    size_t packet_len = build_connect_packet();
    if (packet_len == 0U || !tcp_send(mqtt_packet, packet_len) || !wait_for_connack()) {
        LOG_ERR("MQTT broker did not accept CONNECT");
        return false;
    }

    mqtt_connected = true;
    LOG_INF("Wi-Fi, TCP and MQTT connected");
    return true;
}

int esp_link_init(void)
{
    int ret;
    my_usart_create(&esp_uart, GPIOC, USART6, 6U, 7U);
    ret = usart_init(&esp_uart, ESP_UART_BAUD);
    if (ret < 0) return ret;
    return usart_rx_irq_enable(&esp_uart);
}

void esp_link_start(void)
{
    if (!connect_link()) LOG_ERR("ESP8266 link initialization failed; will retry on alert");
}

int esp_link_send_alert(const struct alert_msg *msg)
{
    char topic[96], payload[160];
    int ret;

    if (msg == NULL) return -EINVAL;
    ret = alert_build_topic(topic, sizeof(topic), MQTT_TOPIC_PREFIX,
                            ROOM_BLOCK_ID, ROOM_NUMBER, "alert");
    if (ret < 0) return ret;
    ret = alert_format_text(payload, sizeof(payload), msg, ROOM_BLOCK_ID, ROOM_NUMBER);
    if (ret < 0) return ret;

    if (!mqtt_connected && !connect_link()) return -ENOTCONN;
    size_t packet_len = build_publish_packet(topic, payload);
    if (packet_len != 0U && tcp_send(mqtt_packet, packet_len)) {
        LOG_INF("Alert published to %s", topic);
        return 0;
    }

    mqtt_connected = false;
    if (!connect_link()) return -EIO;
    packet_len = build_publish_packet(topic, payload);
    if (packet_len == 0U || !tcp_send(mqtt_packet, packet_len)) {
        mqtt_connected = false;
        return -EIO;
    }
    LOG_INF("Alert published after reconnect");
    return 0;
}
