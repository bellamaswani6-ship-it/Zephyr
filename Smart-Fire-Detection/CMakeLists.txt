cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(temperature_monitor_wifi)

target_include_directories(app PRIVATE src)

target_sources(app PRIVATE
    src/main.c
    src/adc.c               # your ADC driver, C port
    src/gpio_custom.c       # custom (yours)
    src/i2c_driver.c        # custom (yours, unchanged)
    src/rtc_time.c          # RTC hh:mm helper on top of your I2C driver
    src/usart.c             # your USART driver, C port + RX interrupt
    src/esp8266_at.c        # ESP8266 Wi-Fi via its built-in AT command set
    src/ili9341.c           # ILI9341 logic, bus = Zephyr SPI + GPIO API
    src/temp_logic.c        # pure logic: 3-stage state machine (unit-tested)
    src/alert_format.c      # pure logic: payload formatting (unit-tested)
    src/rtc_decode.c        # pure logic: RTC register decoding (unit-tested)
    src/mqtt_packet.c       # pure logic: MQTT 3.1.1 encoder/decoder (unit-tested)
    src/mqtt_session.c      # pure logic: CONNECT/PUBLISH/PUBACK flow (unit-tested)
    src/at_ipd.c            # pure logic: ESP8266 +IPD frame parser (unit-tested)
    src/app_mqtt.c          # glue: ESP8266 transport + topic/JSON -> Mosquitto
)
