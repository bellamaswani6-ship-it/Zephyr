#ifndef SIM_IRQ_H
#define SIM_IRQ_H
#include <pthread.h>
/* "interrupts off" == a global mutex that the simulated ISR also takes */
extern pthread_mutex_t sim_irq_mutex;
extern void (*sim_isr)(const void *);
static inline unsigned int irq_lock(void) { pthread_mutex_lock(&sim_irq_mutex); return 1U; }
static inline void irq_unlock(unsigned int k) { (void)k; pthread_mutex_unlock(&sim_irq_mutex); }
#define IRQ_CONNECT(irq, prio, isr, arg, flags) do { sim_isr = (isr); } while (0)
#define irq_enable(x) ((void)(x))
#define USART6_IRQn 71
#endif
