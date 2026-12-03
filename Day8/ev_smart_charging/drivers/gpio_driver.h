
#define EV_GPIOD_BASE 0x40020C00U
#define EV_GPIOD_BASE 0x40020C00U

#define EV_GPIOD_MODER (*(volatile unsigned int *)(EV_GPIOD_BASE + 0x00U))
#define EV_GPIOD_ODR   (*(volatile unsigned int *)(EV_GPIOD_BASE + 0x14U))
#define RCC_AHB1ENR (*(volatile unsigned int *)0x40023830)
#define GPIO_OUTPUT 1
#define GPIO_INPUT 0
void gpio_init();
 void gpio_pin_configure(int pin,int state);
void gpio_delay();
void gpio_pin_set(int pin,int value);
void gpio_pin_toggle(int pin);
