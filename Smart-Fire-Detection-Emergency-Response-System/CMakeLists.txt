cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(smart_fire_detection)

target_include_directories(app PRIVATE includes)

target_sources(app PRIVATE
    src/main.c
    src/adc.c
    src/gpio_custom.c
    src/i2c_driver.c
    src/rtc_time.c
    src/usart.c
    src/ili9341.c
    src/alert_format.c
    src/esp_link.c
)
