# Smart Fire Detection - ESP8266 AT + TCP + MQTT

## Project structure
- `src/`: C implementation files, including the existing ADC, GPIO, I2C, RTC, USART and ILI9341 drivers.
- `includes/`: corresponding header files.
- `src/esp_link.c`: ESP8266 AT commands, TCP connection and manually constructed MQTT 3.1.1 packets, following Rakesh's approach.
- `src/alert_format.c`: formats the alert payload and MQTT topic.

## Communication flow
1. The STM32 reads the sensor through the existing ADC driver.
2. When the temperature enters DANGER, the existing application queues an alert.
3. `esp_link.c` sends AT commands to the external ESP8266 over the existing custom USART6 driver (PC6 TX / PC7 RX).
4. ESP8266 joins Wi-Fi and opens a TCP connection to the configured broker.
5. The STM32 builds MQTT CONNECT and PUBLISH packets and sends them over TCP using `AT+CIPSEND`.

The ESP8266 uses its stock AT firmware. No Zephyr MQTT library, Zephyr socket layer, or ESP8266 reprogramming is used.

## Configure before building
Edit `includes/app_config.h`:
- `WIFI_SSID` and `WIFI_PASSWORD`: 2.4 GHz Wi-Fi credentials.
- `MQTT_BROKER_IP`: IP address of the machine running an MQTT broker.
- `MQTT_BROKER_PORT`: normally 1883 for a plain TCP MQTT listener.
- `MQTT_CLIENT_ID`, `MQTT_TOPIC_PREFIX`, `ROOM_BLOCK_ID`, `ROOM_NUMBER`: device and topic details.

An MQTT broker is still required somewhere on the network. The Mosquitto application/configuration is not part of this STM32 firmware project. A subscriber can listen to `campus/blockB/room205/alert` (adjust to your configured values).

## Build
From this project directory, use your normal Zephyr workspace environment:

```sh
west build -p always -b jag_f401rb .
west flash
```

Check that the board definition matches your installed Zephyr board name.
