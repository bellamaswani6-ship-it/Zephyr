#include "adc.h"
#include "temp_logic.h"
#include <errno.h>
#include <stddef.h>

#define ADC_RAW_MAX 4095U   /* 12-bit */

void adc_create(adc_driver_t *d, ADC_TypeDef *adc_instance)
{
	d->adc = adc_instance;
}

static void adc_delay(void)
{
	for (volatile int i = 0; i < 50000; i++) {
	}
}

static void adc_enable_adc_clock(adc_driver_t *d)
{
	if (d->adc == ADC1) {
		RCC->APB2ENR |= (1U << 8);
	}
}

static void adc_enable_gpio_clock(GPIO_TypeDef *port)
{
	if (port == GPIOA) {
		RCC->AHB1ENR |= (1U << 0);
	} else if (port == GPIOB) {
		RCC->AHB1ENR |= (1U << 1);
	} else if (port == GPIOC) {
		RCC->AHB1ENR |= (1U << 2);
	}
}

void adc_init(adc_driver_t *d)
{
	adc_enable_adc_clock(d);

	d->adc->CR2 &= ~(1U << 0);    /* ADC OFF            */
	d->adc->CR1 &= ~(3U << 24);   /* 12-bit resolution  */
	d->adc->CR2 &= ~(1U << 11);   /* right alignment    */
	d->adc->CR2 &= ~(1U << 1);    /* single conversion  */
	d->adc->CR2 |=  (1U << 10);   /* EOC after each conversion */
	d->adc->CR2 |=  (1U << 0);    /* ADC ON             */

	adc_delay();
}

void adc_config_pin(adc_driver_t *d, GPIO_TypeDef *port, uint8_t pin)
{
	(void)d;
	adc_enable_gpio_clock(port);
	port->MODER &= ~(3U << (pin * 2U));
	port->MODER |=  (3U << (pin * 2U));    /* analog */
	port->PUPDR &= ~(3U << (pin * 2U));
}

int adc_read_channel(adc_driver_t *d, uint8_t channel, uint16_t *raw)
{
	uint32_t timeout = 1000000U;

	if ((raw == NULL) || (channel > 18U)) {
		return -EINVAL;
	}

	/* sampling time 84 cycles (value 4), as in your driver */
	if (channel <= 9U) {
		d->adc->SMPR2 &= ~(7U << (channel * 3U));
		d->adc->SMPR2 |=  (4U << (channel * 3U));
	} else {
		uint8_t ch = (uint8_t)(channel - 10U);

		d->adc->SMPR1 &= ~(7U << (ch * 3U));
		d->adc->SMPR1 |=  (4U << (ch * 3U));
	}

	d->adc->SQR1 &= ~(0xFU << 20);   /* sequence length = 1 */
	d->adc->SQR3 = channel;          /* select channel      */

	if (d->adc->SR & (1U << 1)) {    /* drop a stale EOC    */
		(void)d->adc->DR;
	}
	d->adc->CR2 |= (1U << 30);       /* SWSTART             */

	while (!(d->adc->SR & (1U << 1))) {
		if (--timeout == 0U) {
			return -ETIMEDOUT;
		}
	}
	*raw = (uint16_t)(d->adc->DR & ADC_RAW_MAX);
	return 0;
}

int adc_raw_to_simulated_centi_c(uint16_t raw, int32_t *centi_c)
{
	return temp_from_adc_raw(raw, centi_c);   /* pure logic lives in temp_logic.c (unit-tested) */
}
