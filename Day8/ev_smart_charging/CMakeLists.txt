cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(ev_smart_charging)

target_sources(app PRIVATE
    drivers/src/main.c
    drivers/gpio_driver.c
)
target_include_directories(app PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/drivers
)
