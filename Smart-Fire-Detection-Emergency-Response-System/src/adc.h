#ifndef ADC_H
#define ADC_H

#include <stdbool.h>
#include <stdint.h>
#include "stm32f4xx.h"

typedef struct {
	ADC_TypeDef *adc;      
} adc_driver_t;

void adc_create(adc_driver_t *d, ADC_TypeDef *adc_instance);
void adc_init(adc_driver_t *d);
void adc_config_pin(adc_driver_t *d, GPIO_TypeDef *port, uint8_t pin);
int  adc_read_channel(adc_driver_t *d, uint8_t channel, uint16_t *raw);

enum temp_level { TEMP_NORMAL = 0, TEMP_WARNING = 1, TEMP_DANGER = 2 };

struct temp_state {
	enum temp_level level;
};

struct temp_result {
	enum temp_level prev;
	enum temp_level level;
	bool            crossed_up;
};
int                adc_raw_to_simulated_centi_c(uint16_t raw, int32_t *centi_c);

void               temp_state_init(struct temp_state *s);
enum temp_level    temp_state_level(const struct temp_state *s);
const char        *temp_level_name(enum temp_level l);
struct temp_result temp_state_update(struct temp_state *s, int32_t temp_centi_c);

#endif
