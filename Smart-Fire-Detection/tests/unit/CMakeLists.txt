cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(temperature_monitor_unit_tests)

# Only the hardware-free modules are compiled here, so the tests run on the host.
set(APP_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../src)

target_include_directories(app PRIVATE ${APP_SRC})

target_sources(app PRIVATE
    src/test_temp_logic.c
    src/test_alert_format.c
    src/test_rtc_decode.c
    src/test_mqtt_packet.c
    src/test_mqtt_session.c
    src/test_at_ipd.c
    ${APP_SRC}/temp_logic.c
    ${APP_SRC}/alert_format.c
    ${APP_SRC}/rtc_decode.c
    ${APP_SRC}/mqtt_packet.c
    ${APP_SRC}/mqtt_session.c
    ${APP_SRC}/at_ipd.c
)
