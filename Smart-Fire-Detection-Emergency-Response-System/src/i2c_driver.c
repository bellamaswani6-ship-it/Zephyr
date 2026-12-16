
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/i2c.h>
#include <stm32f4xx.h>

#define I2C_TIMEOUT 100000U

/* Function declarations */

static int i2c_start(void);
static int i2c_send_address(uint8_t add, int read);
static void i2c_clear_addr(void);
static void i2c_stop(void);
static int i2c_write_byte(uint8_t data);
static int i2c_read_byte(uint8_t *data);


/* GPIO and I2C Peripheral Initialization */

void i2c_gpio_init(void)
{
    /* Enable GPIOB and I2C1 clocks */

    RCC->AHB1ENR |= (1U << 1);
    RCC->APB1ENR |= (1U << 21);

    /* PB6 - SCL */

    GPIOB->MODER &= ~(3U << 12);
    GPIOB->MODER |= (2U << 12);

    /* PB7 - SDA */

    GPIOB->MODER &= ~(3U << 14);
    GPIOB->MODER |= (2U << 14);

    /* Open drain */

    GPIOB->OTYPER |= (1U << 6);
    GPIOB->OTYPER |= (1U << 7);

    /* High speed */

    GPIOB->OSPEEDR &= ~(3U << 12);
    GPIOB->OSPEEDR |= (2U << 12);

    GPIOB->OSPEEDR &= ~(3U << 14);
    GPIOB->OSPEEDR |= (2U << 14);

    /* Pull-up */

    GPIOB->PUPDR &= ~(3U << 12);
    GPIOB->PUPDR |= (1U << 12);

    GPIOB->PUPDR &= ~(3U << 14);
    GPIOB->PUPDR |= (1U << 14);

    /* Alternate function AF4 */

    GPIOB->AFR[0] &= ~(0xFU << 24);
    GPIOB->AFR[0] |= (0x4U << 24);

    GPIOB->AFR[0] &= ~(0xFU << 28);
    GPIOB->AFR[0] |= (0x4U << 28);

    /* Reset I2C1 peripheral */

    RCC->APB1RSTR |= (1U << 21);
    RCC->APB1RSTR &= ~(1U << 21);

    /* Configure I2C1 for 100 kHz, assuming PCLK1 = 16 MHz */

    I2C1->CR1 &= ~(1U << 0);

    I2C1->CR2 = 16U;
    I2C1->CCR = 80U;
    I2C1->TRISE = 17U;

    I2C1->CR1 |= (1U << 0);
}


/* START Condition */

static int i2c_start(void)
{
    uint32_t timeout = I2C_TIMEOUT;

    I2C1->CR1 |= (1U << 8);

    while (!(I2C1->SR1 & (1U << 0)))
    {
        if (--timeout == 0)
            return -ETIMEDOUT;
    }

    return 0;
}


/* Send Slave Address */

static int i2c_send_address(uint8_t add, int read)
{
    uint32_t timeout = I2C_TIMEOUT;

    add = (uint8_t)(add << 1);

    if (read)
        add |= 1U;

    I2C1->DR = add;

    while (!(I2C1->SR1 & (1U << 1)))
    {
        if (I2C1->SR1 & (1U << 10))
        {
            I2C1->SR1 &= ~(1U << 10);
            return -EIO;
        }

        if (--timeout == 0)
            return -ETIMEDOUT;
    }

    return 0;
}


/* Clear ADDR Flag */

static void i2c_clear_addr(void)
{
    volatile uint32_t temp;

    temp = I2C1->SR1;
    temp = I2C1->SR2;

    (void)temp;
}


/* Write One Byte */

static int i2c_write_byte(uint8_t data)
{
    uint32_t timeout = I2C_TIMEOUT;

    while (!(I2C1->SR1 & (1U << 7)))
    {
        if (I2C1->SR1 & (1U << 10))
        {
            I2C1->SR1 &= ~(1U << 10);
            return -EIO;
        }

        if (--timeout == 0)
            return -ETIMEDOUT;
    }

    I2C1->DR = data;

    timeout = I2C_TIMEOUT;

    while (!(I2C1->SR1 & (1U << 2)))
    {
        if (I2C1->SR1 & (1U << 10))
        {
            I2C1->SR1 &= ~(1U << 10);
            return -EIO;
        }

        if (--timeout == 0)
            return -ETIMEDOUT;
    }

    return 0;
}


/* Read One Byte */

static int i2c_read_byte(uint8_t *data)
{
    uint32_t timeout = I2C_TIMEOUT;

    if (data == NULL)
        return -EINVAL;

    while (!(I2C1->SR1 & (1U << 6)))
    {
        if (--timeout == 0)
            return -ETIMEDOUT;
    }

    *data = (uint8_t)I2C1->DR;

    return 0;
}


/* STOP Condition */

static void i2c_stop(void)
{
    I2C1->CR1 |= (1U << 9);
}


/* Master Write */

int i2c_master_write(uint8_t add,
                     uint8_t reg,
                     uint8_t data)
{
    int ret;

    ret = i2c_start();

    if (ret < 0)
        goto error;

    ret = i2c_send_address(add, 0);

    if (ret < 0)
        goto error;

    i2c_clear_addr();

    ret = i2c_write_byte(reg);

    if (ret < 0)
        goto error;

    ret = i2c_write_byte(data);

    if (ret < 0)
        goto error;

    i2c_stop();

    return 0;

error:

    i2c_stop();

    return ret;
}


/* Master Read */

int i2c_master_read(uint8_t add,
                    uint8_t reg,
                    uint8_t *data)
{
    int ret;

    if (data == NULL)
        return -EINVAL;

    /* Send register address */

    ret = i2c_start();

    if (ret < 0)
        goto error;

    ret = i2c_send_address(add, 0);

    if (ret < 0)
        goto error;

    i2c_clear_addr();

    ret = i2c_write_byte(reg);

    if (ret < 0)
        goto error;

    /* Repeated START */

    ret = i2c_start();

    if (ret < 0)
        goto error;

    ret = i2c_send_address(add, 1);

    if (ret < 0)
        goto error;

    /* Disable ACK for one-byte reception */

    I2C1->CR1 &= ~(1U << 10);

    i2c_clear_addr();

    /* Generate STOP */

    I2C1->CR1 |= (1U << 9);

    ret = i2c_read_byte(data);

    if (ret < 0)
        goto error;

    I2C1->CR1 |= (1U << 10);

    return 0;

error:

    i2c_stop();

    I2C1->CR1 |= (1U << 10);

    return ret;
}

