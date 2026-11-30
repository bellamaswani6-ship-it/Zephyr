#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#define STACK_SIZE 1024

K_THREAD_STACK_DEFINE(worker_stack, STACK_SIZE);
K_THREAD_STACK_DEFINE(observer_stack, STACK_SIZE);

struct k_thread worker_thread;
struct k_thread observer_thread;

void worker_fn(void *p1, void *p2, void *p3)
{
    printk("Worker started\n");

    while (1)
    {
        printk("Worker running\n");
        k_msleep(5);
    }
}

void observer_fn(void *p1, void *p2, void *p3)
{
    uint32_t before = k_uptime_get_32();

    k_msleep(20);

    printk("Observer elapsed: %u ms\n",
           k_uptime_get_32() - before);
}

int main(void)
{
    /* Worker priority: -1 */
    k_thread_create(&worker_thread,
                    worker_stack,
                    STACK_SIZE,
                    worker_fn,
                    NULL, NULL, NULL,
                    -1, 0, K_NO_WAIT);

    /* Observer priority: 1 */
    k_thread_create(&observer_thread,
                    observer_stack,
                    STACK_SIZE,
                    observer_fn,
                    NULL, NULL, NULL,
                    1, 0, K_NO_WAIT);

    return 0;
}
