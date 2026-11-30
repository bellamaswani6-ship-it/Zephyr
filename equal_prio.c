
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <stdint.h>

#define STACK_SIZE       1024
#define TEST_DURATION_MS 1000


K_THREAD_STACK_DEFINE(worker1_stack, STACK_SIZE);
K_THREAD_STACK_DEFINE(worker2_stack, STACK_SIZE);


struct k_thread worker1_thread;
struct k_thread worker2_thread;


K_SEM_DEFINE(start_gate, 0, 2);


uint32_t deadline;


uint32_t results[2];


void worker_fn(void *p1, void *p2, void *p3)
{
    uint32_t id = (uintptr_t)p1;
    uint32_t count = 0;

    printk("Worker %u waiting at start gate\n", id);

   
    k_sem_take(&start_gate, K_FOREVER);

    printk("Worker %u started\n", id);

   
    while ((int32_t)(deadline - k_uptime_get_32()) > 0)
    {
        ++count;
    }


    results[id] = count;

    printk("Worker %u finished\n", id);
}

int main(void)
{
    printk("Equal Priority CPU Loop Test\n");

    
    deadline = k_uptime_get_32() + TEST_DURATION_MS;

 
    k_thread_create(&worker1_thread,
                    worker1_stack,
                    STACK_SIZE,
                    worker_fn,
                    (void *)0, NULL, NULL,
                    5, 0, K_NO_WAIT);
    k_thread_create(&worker2_thread,
                    worker2_stack,
                    STACK_SIZE,
                    worker_fn,
                    (void *)1, NULL, NULL,
                    5, 0, K_NO_WAIT);

   
    k_sem_give(&start_gate);
    k_sem_give(&start_gate);

 
    k_thread_join(&worker1_thread, K_FOREVER);
    k_thread_join(&worker2_thread, K_FOREVER);

    
    printk("\n------ RESULTS ------\n");
    printk("Worker 1 count: %u\n", results[0]);
    printk("Worker 2 count: %u\n", results[1]);

    return 0;
}

