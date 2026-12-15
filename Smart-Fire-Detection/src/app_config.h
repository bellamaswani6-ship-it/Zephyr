#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* ---- Wi-Fi access point the ESP8266 joins ---- */
#define WIFI_SSID               "pi"
#define WIFI_PASSWORD           "12345678"

/* ---- MQTT broker (Mosquitto on the control-room PC, see mosquitto/) ---- */
#define MQTT_BROKER_IP          "10.231.199.106"
#define MQTT_BROKER_PORT        1883U
#define MQTT_CLIENT_ID          "stm32-temp-B205"
#define MQTT_USERNAME           ""       /* "" = anonymous; else set both */
#define MQTT_PASSWORD           ""
#define MQTT_KEEPALIVE_S        60U
#define MQTT_TIMEOUT_MS         5000     /* wait for CONNACK / PUBACK */
#define MQTT_TOPIC_PREFIX       "campus" /* -> campus/blockB/room205/alert */

/* ---- Where this sensor is installed (used in topic + JSON) ---- */
#define ROOM_BLOCK_ID           "B"
#define ROOM_NUMBER             "205"

/* ---- ESP8266 UART (USART6: PC6 TX, PC7 RX) ---- */
#define ESP_UART_BAUD           115200U  /* tried first; if the module answers at another speed
                                          * (9600 / 115200 / 57600 / 38400 / 19200) it is found automatically */

/* ---- Temperature state thresholds (centi-degrees C) with hysteresis ---- */
#define TEMP_WARNING_CENTI_C     5500    /* NORMAL -> WARNING at >= 55.00 C */
#define TEMP_WARNING_CLEAR_CENTI_C 5400  /* WARNING -> NORMAL at <= 54.00 C */
#define TEMP_THRESHOLD_CENTI_C   6000    /* WARNING/NORMAL -> DANGER at >= 60.00 C */
#define TEMP_CLEAR_CENTI_C       5900    /* DANGER -> WARNING at <= 59.00 C */
#define SAMPLE_INTERVAL_MS       1000

/* ---- RTC on I2C1 (DS3231 / DS1307, 7-bit address) ---- */
#define RTC_I2C_ADDR            0x68U

/* ---- Alert delivery ---- */
#define ALERT_QUEUE_DEPTH       4
#define ALERT_SEND_RETRIES      3

#endif
