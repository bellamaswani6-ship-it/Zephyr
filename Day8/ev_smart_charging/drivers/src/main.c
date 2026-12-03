#include<stdio.h>
#include "gpio_driver.h"
#include<zephyr/kernel.h>
int main(void)
{
    gpio_init();
    gpio_pin_configure(12, GPIO_OUTPUT);
    gpio_pin_configure(13, GPIO_OUTPUT);
    gpio_pin_configure(14, GPIO_OUTPUT);
    gpio_pin_configure(15, GPIO_OUTPUT);

    while (1)
    {
        gpio_pin_set(12, 1);
        k_sleep(K_SECONDS(2));
        gpio_pin_set(12, 0);
        gpio_pin_set(13, 1);
            k_sleep(K_SECONDS(2));
        gpio_pin_set(13, 0);
        gpio_pin_set(14, 1);
         k_sleep(K_SECONDS(2));
        gpio_pin_set(14, 0);
        gpio_pin_set(15, 1);
   k_sleep(K_SECONDS(2));
        gpio_pin_set(15, 0);
    }
    }
