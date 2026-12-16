# STM32F401RB – temperature alarm + RTC time-stamp + ESP8266 alert

Three states, shown on the LCD and by three LEDs:

| Temperature | LCD | Green PB13 | Yellow PB15 | Red PB14 |
|---|---|:-:|:-:|:-:|
| below 55 C | `NORMAL` + temperature | ON | OFF | OFF |
| 55 C to below 60 C | `WARNING` + temperature | OFF | ON | OFF |
| 60 C and above | `DANGER` + `EXIT ->` + temperature | OFF | OFF | ON |

When the temperature **rises past the threshold** (and only then) the firmware
1. reads **hours:minutes** from the I2C RTC (your custom I2C driver),
2. queues one message for the Wi-Fi thread,
3. which publishes it as an **MQTT message (QoS 1) to a Mosquitto broker** through the
   **ESP8266 over a custom, interrupt-driven USART6 driver**. The control room just
   subscribes to the topic.

The RTC time goes **only into that message** - it is not shown on the LCD. Going back down
just steps the state down (59 C -> WARNING, 54 C -> NORMAL); no message is sent. There is no buzzer.
The threshold and the 1 C hysteresis are `TEMP_THRESHOLD_CENTI_C` / `TEMP_CLEAR_CENTI_C` in
`src/app_config.h`.

## Which driver is custom and which uses Zephyr APIs

| Block | Implementation | File |
|---|---|---|
| I2C1 (RTC) | **your custom driver, unchanged** | `src/i2c_driver.c` (+ `i2c_custom.h`) |
| ADC1 (PA0) | **your `ADCDriver`, ported to C** | `src/adc.c` |
| Green / red LEDs (PB13 / PB14) | Zephyr GPIO API | `src/gpio_custom.c` |
| USART6 → ESP8266 | **your `my_usart`, ported to C**; polling TX, RX interrupt into one flat array (no ring buffer) | `src/usart.c` |
| SPI1 → ILI9341 | **Zephyr SPI API** (`spi_write_dt`), CS by `cs-gpios` | `src/ili9341.c` |
| ILI9341 DC / RESET | Zephyr GPIO API | `src/ili9341.c` |
| Wi-Fi | ESP8266's own predefined AT command set | `src/esp8266_at.c` |
| Console (USART1) | Zephyr (unchanged) | – |

`spi1_custom.c/.h` is no longer used. The display logic in `ili9341.c`
(init sequence, font, dashboard) is yours; only the bus layer changed.

## Threads, IPC and synchronisation

| Object | Type | Direction / purpose |
|---|---|---|
| `alert_q` | `k_msgq` | sensor thread → Wi-Fi thread: one `struct alert_msg` per entry into DANGER (seq, RTC hh:mm, temp, ADC) |
| `display_q` | `k_msgq` | sensor thread → LCD thread: one `struct ili9341_dash` (temperature + state) per sample. If the LCD is slower and the queue is full, the oldest frame is replaced so the newest is always shown |
| `display_sem` | `k_sem` | sensor thread → LCD thread: "a new frame is in `display_q`". The LCD thread sleeps on it, then reads the queue and redraws (skipped if nothing changed) |
| `uart_lock` | `k_mutex` | ESP8266 / USART6: held for a whole AT sequence or MQTT session (`CONNECT` → `PUBACK` → `DISCONNECT`) so two threads can never interleave commands. Recursive, with priority inheritance. Only the Wi-Fi thread uses the link today; the lock protects it if another thread is added |
| `rx_sem` | `k_sem` | USART6 RX ISR → Wi-Fi thread: "bytes arrived" |
| `rx_buf[512]` | flat C array | filled by the USART6 RX ISR, searched by the Wi-Fi thread (IRQs locked while scanning) |

The temperature and state travel inside `display_q`, so the sensor and LCD threads share no
variable and no mutex is needed.

Priorities: sensor 5, Wi-Fi 6, display 7. The Wi-Fi thread sleeps in
`k_msgq_get()` until an alert exists, and inside `uart_custom_wait_for()` on
`rx_sem` while waiting for the ESP8266, so the sampling loop and LEDs are
never blocked by Wi-Fi. If the LCD fails to initialise, monitoring and alerts
carry on without it.

## Wiring

| Signal | Pin |
|---|---|
| Potentiometer wiper | PA0 (ADC1_IN0) |
| RTC SDA / SCL | PB7 / PB6 (I2C1), RTC at 0x68, external 4.7 kΩ pull-ups recommended |
| LCD CS / SCK / MISO / MOSI | PA4 / PA5 / PA6 / PA7 (SPI1) |
| LCD DC / RESET | PB0 / PB1 |
| Green LED (NORMAL) / Red LED (DANGER) | PB13 / PB14 |
| **ESP8266 RX ← STM32 TX** | **PC6 (USART6_TX)** |
| **ESP8266 TX → STM32 RX** | **PC7 (USART6_RX)** |
| ESP8266 VCC / CH_PD(EN) | 3.3 V (stable supply, ≥ 300 mA peaks) / 3.3 V |
| GND | common ground for everything |

## Configure

Edit `src/app_config.h`: `WIFI_SSID`, `WIFI_PASSWORD`, `MQTT_BROKER_IP` (the PC running
Mosquitto), `MQTT_CLIENT_ID`, `MQTT_USERNAME` / `MQTT_PASSWORD` (empty = anonymous),
`ROOM_BLOCK_ID`, `ROOM_NUMBER`, `ESP_UART_BAUD`.

`ESP_UART_BAUD` is only the speed tried **first**. If the ESP8266 does not answer, the firmware
automatically tries 115200 / 9600 / 57600 / 38400 / 19200 and tells you in the log which one
worked (then set that value to skip the search). A wrong module speed used to look exactly like
"only AT commands are sent and nothing comes back".

## MQTT / Mosquitto (control room)

The ESP8266 only needs its stock **AT firmware** (no MQTT AT commands required): the MQTT 3.1.1
packets are built by `src/mqtt_packet.c` and carried over the ESP8266's plain TCP commands
(`AT+CIPSTART` / `AT+CIPSEND` / `+IPD`). Each alert is one short session:
`CONNECT -> CONNACK -> PUBLISH (QoS 1) -> PUBACK -> DISCONNECT`.

**1. Start the broker on the control-room PC** (same network as the ESP8266):

```bash
sudo apt install mosquitto mosquitto-clients      # or: brew install mosquitto
cd mosquitto
mosquitto -c mosquitto.conf -v                    # quick start, no login
```

Mosquitto 2.x listens only on localhost and rejects anonymous clients by default; the
provided `mosquitto.conf` opens port 1883 explicitly. Open TCP 1883 in the PC firewall.

**2. Watch the alerts** (any PC / phone / Node-RED / Grafana can subscribe the same way):

```bash
./watch_alerts.sh                 # = mosquitto_sub -t 'campus/+/+/alert' -v -q 1
```

**Topic and payload**

```
campus/blockB/room205/alert
DANGER #1 | Block B Room 205 | Time 14:05 | Temp 60.00 C | ADC 2457
```

The payload is plain readable text (no JSON). `Time` is the RTC time of the moment the threshold
was crossed (`--:--` if the RTC could not be read). Subscribe to `campus/blockB/+/alert` for one block, `campus/+/+/alert` for everything.
Delivery is QoS 1 ("at least once"): if a PUBACK is lost the firmware retries, so a message can
arrive twice - use the `#<number>` to de-duplicate.

**Secure setup (user name + password + per-user permissions)**

```bash
cd mosquitto
mosquitto_passwd -c -b passwd sensor  <sensor-password>
mosquitto_passwd    -b passwd control <viewer-password>
mosquitto -c mosquitto-secure.conf -v
./watch_alerts.sh control <viewer-password>
```

then set `MQTT_USERNAME "sensor"` / `MQTT_PASSWORD "<sensor-password>"` in `app_config.h`.
The `acl` file lets `sensor` only publish alerts and `control` only read. A wrong password is
refused at CONNACK (the log says so). **Note:** if the ACL forbids a topic, MQTT 3.1.1 still
returns a PUBACK and Mosquitto silently drops the message - if the firmware logs "broker
acknowledged" but nothing shows up, check the `acl` file and the broker log.

## Build / flash

```bash
cd ~/Downloads/Zephyr_RTOS/zephyrproject
source .venv/bin/activate
export ZEPHYR_BASE="$PWD/zephyr"
west build -p always -b manu_f401/stm32f401xb \
  -s ~/Downloads/Zephyr_RTOS/temperature_monitor_wifi \
  -d ~/Downloads/Zephyr_RTOS/temperature_monitor_wifi/build
west flash -d ~/Downloads/Zephyr_RTOS/temperature_monitor_wifi/build
```

`app.overlay` (picked up automatically) does three things: adds the ILI9341
child node on `&spi1`, and sets `&i2c1` and `&usart6` to `disabled` so Zephyr's
own drivers do not touch the peripherals your custom drivers own.

## Notes

* Control-room events are sent only when entering DANGER (60 °C). WARNING is a local indication.
* Changes from your drivers: USART6 now uses AF8 (your class used AF7 for
  every port, which is wrong for USART6); BRR is computed from the baud rate;
  timeouts added to TX; RX pin gets a pull-up; UART4/5 branches removed (not on
  the F401). ADC: `readChannel()` returned scaled distance/speed floats for
  channels 11/12 only; it now returns the raw 12-bit value for any channel and
  the pot→simulated-temperature conversion is a separate function.
* `usart_read()` / `usart_read_string()` are polling and only valid while the
  RX interrupt is off; the ESP8266 link uses the interrupt path.
* The USART6 baud rate divisor uses PCLK2 taken from the board devicetree
  (16 MHz HSI, prescalers 1). Change the clock tree and it follows.
* The I2C driver still assumes PCLK1 = 16 MHz, as in your original.
* If the RTC hour rolls over between the separate register reads, the read is
  repeated (your driver reads one register per transaction).


## Temperature logic (in `adc.c`)

`NORMAL -> WARNING` at 55 C (clears at 54 C), `WARNING -> DANGER` at `>= TEMP_THRESHOLD_CENTI_C`
(60.00 C), `DANGER -> WARNING` at `<= TEMP_CLEAR_CENTI_C` (59.00 C). The gaps are hysteresis, so a
reading that wobbles around a threshold does not flicker the LEDs/LCD or flood the broker.
One MQTT message per entry into DANGER; WARNING is local only.

## Logging

All `printk` calls were replaced by Zephyr's logging subsystem (`CONFIG_LOG=y`,
deferred mode, output on the USART1 console). Modules: `app` (main), `app_mqtt`, `esp8266`,
`usart`, `rtc_time`. Levels: `ERR` failures, `WRN` state transitions / retries,
`INF` normal flow and the 1 Hz sample line, `DBG` AT-level details (payload,
connect, byte counts, RX error counters).

**No dropped log messages:** `prj.conf` uses an 8 KB log buffer, turns off overwrite-oldest
(`CONFIG_LOG_MODE_OVERFLOW=n`) and lets a thread wait briefly for space
(`CONFIG_LOG_BLOCK_IN_THREAD=y`) instead of losing the `--- N messages dropped ---` lines.
Also `ALERT_QUEUE_DEPTH` is 8, so alerts are not lost while a delivery is retrying.

To see debug output, change the module's `LOG_MODULE_REGISTER(..., LOG_LEVEL_INF)`
to `LOG_LEVEL_DBG`, or build with `-DCONFIG_LOG_OVERRIDE_LEVEL=4`.
No logging is done inside the USART RX interrupt; error/overflow counts are
reported from thread context instead.

## Test cases checked from the log

Each behaviour is verified by reading the Zephyr log on the USART1 console (115200 baud):

| Test case | What the log shows |
|---|---|
| Temperature conversion | `ADC=<raw> \| Temperature=<t> C \| <STATE> \| LED=<colour>` every second (INF) |
| State transitions | `NORMAL -> WARNING at 55.xx C`, `WARNING -> DANGER at 60.xx C` (WRN) |
| Hysteresis | `DANGER -> WARNING at 59.xx C`, `WARNING -> NORMAL at 54.xx C`; no repeated switching |
| Alert generation | `DANGER #n at hh:mm (RTC)` and `DANGER #n queued for the Wi-Fi thread`, once per entry into DANGER |
| RTC timestamp | the hh:mm above; `RTC read failed` / `RTC returned invalid time` (ERR) if the RTC fails |
| Display and LEDs | `LED=GREEN / YELLOW / RED` in the sample line; `LCD now shows <STATE>` on each state change |
| MQTT delivery | `MQTT publish <topic>: <text>` then `broker acknowledged (PUBACK id=n)` and `DANGER #n delivered to the broker` |
| Delivery failures | the cause is named: ESP8266 wiring/baud, Wi-Fi password, broker unreachable, login rejected; `attempt k/3 failed` on retries |
