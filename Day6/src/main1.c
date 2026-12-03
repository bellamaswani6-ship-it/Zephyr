#include <zephyr/kernel.h>
#include <stdio.h>

K_LIFO_DEFINE(my_lifo);

struct data_item {
    void *reserved;
    int value;
};

struct data_item data[3];

void producer_thread(void)
{
    for (int i = 0; i < 3; i++) {

        data[i].value = (i + 1) * 10;

        k_lifo_put(&my_lifo, &data[i]);

        printk("Inserted: %d\n", data[i].value);

        k_msleep(1000);
    }
}

void consumer_thread(void)
{
    struct data_item *received;

    while (1) {

        received = k_lifo_get(&my_lifo, K_FOREVER);

        printk("Retrieved: %d\n", received->value);
    }
}

K_THREAD_DEFINE(producer_id, 1024,
                producer_thread, NULL, NULL, NULL,
                5, 0, 0);

K_THREAD_DEFINE(consumer_id, 1024,
                consumer_thread, NULL, NULL, NULL,
                5, 0, 0);
