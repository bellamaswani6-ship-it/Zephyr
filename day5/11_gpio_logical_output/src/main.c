/* SPDX-License-Identifier: Apache-2.0 */
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/atomic.h>
#include <errno.h>

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#if !DT_NODE_HAS_STATUS_OKAY(DT_ALIAS(led0))
#error "Define an enabled led0 GPIO alias for this board"
#endif
static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);
int main(void)
{
    if (!gpio_is_ready_dt(&led)) { return -ENODEV; }
    int ret = gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);
    if (ret < 0) { return ret; }
    for (int i = 0; i < 6; ++i) {
        int active = i % 2;
        ret = gpio_pin_set_dt(&led, active);
        if (ret < 0) { return ret; }
        printk("Requested logical active=%d\n", active);
        k_msleep(400);
    }
    return gpio_pin_set_dt(&led, 0);
}
