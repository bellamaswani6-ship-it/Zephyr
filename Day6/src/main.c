#include <zephyr/kernel.h>
#include <stdio.h>

K_FIFO_DEFINE(sensor_fifo);

struct sensor_data {
    void *fifo_reserved;
    int temperature;
};

struct sensor_data data[3];

void producer_thread(void)
{
    for (int i = 0; i < 3; i++) {

        data[i].temperature = 25 + i;

        k_fifo_put(&sensor_fifo, &data[i]);

        printk("Data sent: %d\n",
               data[i].temperature);

        k_msleep(1000);
    }
}

void consumer_thread(void)
{
    struct sensor_data *received;

    while (1) {

        received = k_fifo_get(&sensor_fifo,
                              K_FOREVER);

        printk("Received temperature: %d\n",
               received->temperature);
    }
}

K_THREAD_DEFINE(producer_id, 1024,
                producer_thread, NULL, NULL, NULL,
                5, 0, 0);

K_THREAD_DEFINE(consumer_id, 1024,
                consumer_thread, NULL, NULL, NULL,
                5, 0, 0);
