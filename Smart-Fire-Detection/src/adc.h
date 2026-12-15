#ifndef ADC_H
#define ADC_H

#include <stdint.h>
#include "stm32f4xx.h"

/* C port of your ADCDriver class. */
typedef struct {
	ADC_TypeDef *adc;      /* ADC1 / ADC2 / ADC3 */
} adc_driver_t;

void adc_create(adc_driver_t *d, ADC_TypeDef *adc_instance);
void adc_init(adc_driver_t *d);
void adc_config_pin(adc_driver_t *d, GPIO_TypeDef *port, uint8_t pin);
/* Single conversion on `channel`; 12-bit result in *raw. 0 or -ETIMEDOUT. */
int  adc_read_channel(adc_driver_t *d, uint8_t channel, uint16_t *raw);
/* Potentiometer test mapping: 0..4095 -> 0.00..100.00 C (centi-degrees). */
int  adc_raw_to_simulated_centi_c(uint16_t raw, int32_t *centi_c);

#endif
