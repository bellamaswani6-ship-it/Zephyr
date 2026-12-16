#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* ---- Wi-Fi access point the ESP8266 joins ---- */
#define WIFI_SSID               "pi"
#define WIFI_PASSWORD           "12345678"

/* ---- MQTT broker (Mosquitto on the control-room PC, see mosquitto/) ---- */
#define MQTT_BROKER_IP          "10.231.199.106"
#define MQTT_BROKER_PORT        1883U
#define MQTT_CLIENT_ID          "stm32-temp-B205"
#define MQTT_USERNAME           ""      
#define MQTT_PASSWORD           ""
#define MQTT_KEEPALIVE_S        60U
#define MQTT_TIMEOUT_MS         5000    
#define MQTT_TOPIC_PREFIX       "campus" 
#define ROOM_BLOCK_ID           "B"
#define ROOM_NUMBER             "205"

#define ESP_UART_BAUD           115200U  
#define TEMP_WARNING_CENTI_C     5500   
#define TEMP_WARNING_CLEAR_CENTI_C 5400 
#define TEMP_THRESHOLD_CENTI_C   6000  
#define SAMPLE_INTERVAL_MS       1000
#define RTC_I2C_ADDR            0x68U
#define ALERT_QUEUE_DEPTH       8     
#define DISPLAY_QUEUE_DEPTH     4    
#define ALERT_SEND_RETRIES      3

#endif
