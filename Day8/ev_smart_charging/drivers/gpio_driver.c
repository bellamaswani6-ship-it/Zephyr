#include<stdio.h>
#include "gpio_driver.h"
void gpio_init()
{
 RCC_AHB1ENR|=(1<<3);
 }
  void gpio_pin_configure(int pin,int state)
  {
EV_GPIOD_MODER&=~(3<<(2*pin));
EV_GPIOD_MODER|=(state<<(2*pin));
}
void gpio_delay()
{
for(int i=0;i<30000000000;i++);
}
void gpio_pin_set(int pin,int value)
{
  if(value==1)
 EV_GPIOD_ODR |=(1<<pin);
  else
 EV_GPIOD_ODR &=~(1<<pin);
}
void gpio_pin_toggle(int pin)
{
EV_GPIOD_ODR ^=(1<<pin);
}
