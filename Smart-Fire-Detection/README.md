# STM32F401RB – temperature alarm + RTC time-stamp + ESP8266 alert

Two states only, shown on the LCD and by two LEDs:

| Temperature | LCD | Green LED PB13 | Red LED PB14 |
|---|---|:-:|:-:|
| below the threshold (default 60.00 C) | `NORMAL` + temperature | ON | OFF |
| at / above the threshold | `DANGER` + `EXIT ->` + temperature | OFF | ON |

When the temperature **rises past the threshold** (and only then) the firmware
1. reads **hours:minutes** from the I2C RTC (your custom I2C driver),
2. queues one message for the Wi-Fi thread,
3. which publishes it as an **MQTT message (QoS 1) to a Mosquitto broker** through the
   **ESP8266 over a custom, interrupt-driven USART6 driver**. The control room just
   subscribes to the topic.

The RTC time goes **only into that message** - it is not shown on the LCD. Going back down
below the threshold just returns to NORMAL (green LED); no message is sent. There is no buzzer.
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
| `alert_q` | `k_msgq` | sensor thread → Wi-Fi thread: one `struct alert_msg` per threshold crossing (seq, RTC hh:mm, temp, ADC) |
| `state_lock` | `k_mutex` | protects the shared state read by the display |
| `display_sem` | `k_sem` | sensor thread → display: "redraw" (skipped if nothing changed) |
| `rx_sem` | `k_sem` | USART6 RX ISR → Wi-Fi thread: "bytes arrived" |
| `rx_buf[512]` | flat C array | filled by the USART6 RX ISR, searched by the Wi-Fi thread (IRQs locked while scanning) |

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
{"type":"DANGER","seq":1,"time":"14:05","temp_c":60.00,"adc":2457,"block":"B","room":"205"}
```

`time` is the RTC time of the moment the threshold was crossed (`null` if the RTC could not be
read). Subscribe to `campus/blockB/+/alert` for one block, `campus/+/+/alert` for everything.
Delivery is QoS 1 ("at least once"): if a PUBACK is lost the firmware retries, so a message can
arrive twice - use `seq` to de-duplicate.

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

* Control-room events are sent when entering ALERT and when escalating to DANGER. The 59 °C / 60 °C
  hysteresis is unchanged.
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


## Temperature logic (two states)

`NORMAL -> DANGER` at `>= TEMP_THRESHOLD_CENTI_C` (60.00 C), `DANGER -> NORMAL` at
`<= TEMP_CLEAR_CENTI_C` (59.00 C). The 1 C gap is hysteresis, so a reading that wobbles around
60 C does not flicker the LEDs/LCD or flood the broker. One message per upward crossing.
(The earlier 50 C "ALERT" stage and the buzzer were removed.)

## Logging

All `printk` calls were replaced by Zephyr's logging subsystem (`CONFIG_LOG=y`,
deferred mode, output on the USART1 console). Modules: `app` (main), `esp8266`,
`usart`, `rtc_time`. Levels: `ERR` failures, `WRN` state transitions / retries,
`INF` normal flow and the 1 Hz sample line, `DBG` AT-level details (payload,
connect, byte counts, RX error counters).

To see debug output, change the module's `LOG_MODULE_REGISTER(..., LOG_LEVEL_INF)`
to `LOG_LEVEL_DBG`, or build with `-DCONFIG_LOG_OVERRIDE_LEVEL=4`.
No logging is done inside the USART RX interrupt; error/overflow counts are
reported from thread context instead.

## Unit tests (ztest)

The hardware-free logic was split into three modules so it can be tested on the host:

| Module | Contents |
|---|---|
| `src/temp_logic.c` | 3-stage state machine with hysteresis, event generation, ADC -> temperature |
| `src/alert_format.c` | MQTT topic + JSON payload |
| `src/mqtt_packet.c` | MQTT 3.1.1 CONNECT / PUBLISH / DISCONNECT encoders, CONNACK / PUBACK decoders |
| `src/mqtt_session.c` | the CONNECT -> PUBLISH -> PUBACK flow over any transport (mocked in tests) |
| `src/at_ipd.c` | binary-safe parser for the ESP8266 `+IPD,<n>:<data>` frames |
| `src/rtc_decode.c` | BCD + DS3231/DS1307 hours/minutes decoding (12 h / 24 h) |

`main.c`, `esp8266_at.c`, `rtc_time.c` and `adc.c` now call these modules, so the
tests cover the same code that runs on the board.

Run (from the zephyrproject directory, venv active):

```bash
west twister -T ~/Downloads/Zephyr_RTOS/temperature_monitor_wifi/tests -p native_sim -v
# or directly:
west build -b native_sim -p always \
  -s ~/Downloads/Zephyr_RTOS/temperature_monitor_wifi/tests/unit \
  -d /tmp/tm_tests -t run
```

87 test cases: threshold at exactly 60.00 C, the old 50 C stage is gone, one message per upward
crossing, hysteresis at 59.00 C, no chatter around the threshold, JSON payload and topic (null time,
negative temp, wildcards rejected, buffer limits), RTC 12 h/24 h decoding, MQTT packets checked
byte-for-byte against the spec, the session flow against a mock broker (refused/missing CONNACK,
missing or wrong PUBACK, replies split across reads, transport always closed, packet id never 0)
and the `+IPD` parser (binary payloads with 0x00, partial frames, `CIPDINFO` headers).

## Host simulation of the ESP8266 + real Mosquitto (`tests/sim/`)

`./tests/sim/run_sim.sh` (needs `gcc`, `mosquitto`, `mosquitto-clients`) compiles the firmware's
real `usart.c`, `esp8266_at.c`, `app_mqtt.c` and MQTT code against a **fake ESP8266** that speaks
the AT protocol (echo, boot banner full of 0x00 bytes, `WIFI GOT IP` chatter, `+IPD`, `SEND OK`)
and opens a real TCP connection to a real Mosquitto. Scenarios: everything correct (two alerts in
a row), module and firmware at different baud rates (both directions), wrong Wi-Fi password,
broker not running, module not answering. Each run shows the firmware log and what a subscriber
actually received, so a "no message" problem can be reproduced and diagnosed without hardware.
