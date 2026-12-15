#include "gpio_custom.h"
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>

static const struct gpio_dt_spec green_led = GPIO_DT_SPEC_GET(DT_NODELABEL(app_green_led), gpios);
static const struct gpio_dt_spec warning_led = GPIO_DT_SPEC_GET(DT_NODELABEL(app_warning_led), gpios);
static const struct gpio_dt_spec red_led = GPIO_DT_SPEC_GET(DT_NODELABEL(app_danger_led), gpios);

void gpio_custom_init(void)
{
    if (gpio_is_ready_dt(&green_led)) (void)gpio_pin_configure_dt(&green_led, GPIO_OUTPUT_INACTIVE);
    if (gpio_is_ready_dt(&warning_led)) (void)gpio_pin_configure_dt(&warning_led, GPIO_OUTPUT_INACTIVE);
    if (gpio_is_ready_dt(&red_led)) (void)gpio_pin_configure_dt(&red_led, GPIO_OUTPUT_INACTIVE);
    gpio_led_set_level(TEMP_NORMAL);
}

void gpio_led_set_level(enum temp_level level)
{
    if (gpio_is_ready_dt(&green_led)) (void)gpio_pin_set_dt(&green_led, level == TEMP_NORMAL);
    if (gpio_is_ready_dt(&warning_led)) (void)gpio_pin_set_dt(&warning_led, level == TEMP_WARNING);
    if (gpio_is_ready_dt(&red_led)) (void)gpio_pin_set_dt(&red_led, level == TEMP_DANGER);
}
