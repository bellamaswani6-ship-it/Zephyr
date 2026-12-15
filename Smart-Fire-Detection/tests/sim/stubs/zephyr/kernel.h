/* Host stand-ins for the few Zephyr kernel calls used by usart.c / esp8266_at.c / app_mqtt.c */
#ifndef SIM_KERNEL_H
#define SIM_KERNEL_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <errno.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>

#define ARG_UNUSED(x) (void)(x)
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define K_MSEC(ms)     ((int32_t)(ms))
#define K_SECONDS(s)   ((int32_t)((s) * 1000))

struct k_sem { pthread_mutex_t m; pthread_cond_t c; int count; int limit; };
#define K_SEM_DEFINE(name, init, lim) \
	struct k_sem name = { PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, (init), (lim) }

static inline int64_t k_uptime_get(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static inline void k_msleep(int ms) { usleep((useconds_t)ms * 1000); }
static inline void k_sleep(int32_t ms) { usleep((useconds_t)ms * 1000); }

static inline void k_sem_give(struct k_sem *s)
{
	pthread_mutex_lock(&s->m);
	if (s->count < s->limit) { s->count++; }
	pthread_cond_signal(&s->c);
	pthread_mutex_unlock(&s->m);
}
static inline void k_sem_reset(struct k_sem *s)
{
	pthread_mutex_lock(&s->m); s->count = 0; pthread_mutex_unlock(&s->m);
}
static inline int k_sem_take(struct k_sem *s, int32_t ms)
{
	struct timespec ts;
	int r = 0;
	clock_gettime(CLOCK_REALTIME, &ts);
	ts.tv_sec += ms / 1000;
	ts.tv_nsec += (long)(ms % 1000) * 1000000L;
	if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
	pthread_mutex_lock(&s->m);
	while ((s->count == 0) && (r == 0)) { r = pthread_cond_timedwait(&s->c, &s->m, &ts); }
	if (s->count > 0) { s->count--; r = 0; } else { r = -EAGAIN; }
	pthread_mutex_unlock(&s->m);
	return r;
}
#endif
