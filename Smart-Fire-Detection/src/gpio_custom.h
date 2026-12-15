#ifndef GPIO_CUSTOM_H
#define GPIO_CUSTOM_H
#include "temp_logic.h"
void gpio_custom_init(void);
void gpio_led_set_level(enum temp_level level);
#endif
