#ifndef I2C_CUSTOM_H
#define I2C_CUSTOM_H

#include <stdint.h>

/* Your register-level I2C1 driver (i2c_driver.c, unchanged). */
void i2c_gpio_init(void);
int  i2c_master_read(uint8_t add, uint8_t reg, uint8_t *data);
int  i2c_master_write(uint8_t add, uint8_t reg, uint8_t data);

#endif
