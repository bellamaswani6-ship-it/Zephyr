/* SPDX-License-Identifier: Apache-2.0 */
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/atomic.h>
#include <errno.h>

#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#if !DT_NODE_HAS_STATUS_OKAY(DT_ALIAS(uartlab))
#error "Provide a real, enabled uartlab alias in app.overlay"
#endif
static const struct device *const uart = DEVICE_DT_GET(DT_ALIAS(uartlab));

#include <string.h>
static const uint8_t message[] = "TechDhaba interrupt-driven TX\r\n";
K_SEM_DEFINE(queued, 0, 1);
static struct k_spinlock tx_lock;
static size_t offset;
static int tx_result;

static void uart_cb(const struct device *dev, void *user_data)
{
    ARG_UNUSED(user_data);
    if (!uart_irq_update(dev) || !uart_irq_tx_ready(dev)) { return; }
    bool notify = false;
    k_spinlock_key_t key = k_spin_lock(&tx_lock);
    size_t remaining = sizeof(message) - 1U - offset;
    if (remaining > 0U) {
        int n = uart_fifo_fill(dev, &message[offset], (int)remaining);
        if (n > 0) { offset += (size_t)n; }
        else { tx_result = n < 0 ? n : -EIO; notify = true; }
    }
    if (offset == sizeof(message) - 1U) { notify = true; }
    if (notify) { uart_irq_tx_disable(dev); }
    k_spin_unlock(&tx_lock, key);
    if (notify) { k_sem_give(&queued); }
}
int main(void)
{
    if (!device_is_ready(uart)) { return -ENODEV; }
    int ret = uart_irq_callback_user_data_set(uart, uart_cb, NULL);
    if (ret != 0) { return ret; }
    uart_irq_tx_enable(uart);
    ret = k_sem_take(&queued, K_SECONDS(3));
    if (ret != 0) { uart_irq_tx_disable(uart); return ret; }
    printk("Queued %u bytes, result=%d\n", (unsigned int)offset, tx_result);
    /* This means FIFO accepted the bytes, not necessarily wire completion. */
    return tx_result;
}
