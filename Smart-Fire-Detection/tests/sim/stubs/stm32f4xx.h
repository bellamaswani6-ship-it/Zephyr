#ifndef SIM_STM32_H
#define SIM_STM32_H
#include <stdint.h>
typedef struct { volatile uint32_t SR, DR, BRR, CR1, CR2, CR3; } USART_TypeDef;
typedef struct { volatile uint32_t MODER, PUPDR, AFR[2]; } GPIO_TypeDef;
typedef struct { volatile uint32_t AHB1ENR, APB1ENR, APB2ENR; } RCC_TypeDef;
extern GPIO_TypeDef sim_gpioc;
extern USART_TypeDef sim_usart1, sim_usart2, sim_usart6;
extern RCC_TypeDef sim_rcc;
#define GPIOC   (&sim_gpioc)
#define USART1  (&sim_usart1)
#define USART2  (&sim_usart2)
#define USART6  (&sim_usart6)
#define RCC     (&sim_rcc)
#define AHB1PERIPH_BASE 0U
#define USART_SR_RXNE 0x20U
#define USART_SR_ORE  0x08U
#define USART_SR_NE   0x04U
#define USART_SR_FE   0x02U
#define USART_CR1_RXNEIE (1U << 5)
#endif
