#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#define STACK_SIZE 1024

K_THREAD_STACK_DEFINE(low_stack, STACK_SIZE);
K_THREAD_STACK_DEFINE(medium_stack, STACK_SIZE);
K_THREAD_STACK_DEFINE(high_stack, STACK_SIZE);


struct k_thread low_thread;
struct k_thread medium_thread;
struct k_thread high_thread;


K_MUTEX_DEFINE(resource_mutex);

K_SEM_DEFINE(low_gate, 0, 1);
K_SEM_DEFINE(owner_ready, 0, 1);
K_SEM_DEFINE(medium_gate, 0, 1);
K_SEM_DEFINE(high_gate, 0, 1);



void low_fn(void *p1, void *p2, void *p3)
{
    k_sem_take(&low_gate, K_FOREVER);

    printk("L: Started\n");

  
    k_mutex_lock(&resource_mutex, K_FOREVER);

    printk("L: Acquired mutex\n");

    
    k_sem_give(&owner_ready);

   
    printk("L: Working inside critical section\n");

    k_busy_wait(100000);

    printk("L: Releasing mutex\n");

    k_mutex_unlock(&resource_mutex);

    printk("L: Finished\n");
}

void medium_fn(void *p1, void *p2, void *p3)
{
    k_sem_take(&medium_gate, K_FOREVER);

    printk("M: Started CPU-intensive work\n");

    k_busy_wait(200000);

    printk("M: Finished\n");
}

void high_fn(void *p1, void *p2, void *p3)
{
    k_sem_take(&high_gate, K_FOREVER);

    printk("H: Started\n");

    printk("H: Trying to acquire mutex\n");


    k_mutex_lock(&resource_mutex, K_FOREVER);

    printk("H: Acquired mutex\n");

    k_mutex_unlock(&resource_mutex);

    printk("H: Finished\n");
}

int main(void)
{
    printk("\nPriority Inheritance Experiment\n");

    k_thread_create(&low_thread,
                    low_stack,
                    STACK_SIZE,
                    low_fn,
                    NULL, NULL, NULL,
                    3, 0, K_NO_WAIT);

    k_thread_create(&medium_thread,
                    medium_stack,
                    STACK_SIZE,
                    medium_fn,
                    NULL, NULL, NULL,
                    2, 0, K_NO_WAIT);

   
    k_thread_create(&high_thread,
                    high_stack,
                    STACK_SIZE,
                    high_fn,
                    NULL, NULL, NULL,
                    1, 0, K_NO_WAIT);

   
    k_sem_give(&low_gate);
    k_sem_take(&owner_ready, K_FOREVER);

    printk("MAIN: Low owns the mutex\n");
    k_sem_give(&medium_gate);
    k_sem_give(&high_gate);
    k_thread_join(&high_thread, K_FOREVER);
    k_thread_join(&medium_thread, K_FOREVER);
    k_thread_join(&low_thread, K_FOREVER);

    printk("\nExperiment completed\n");

    return 0;
}
