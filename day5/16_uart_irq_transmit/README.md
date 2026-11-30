# 16. UART TX FIFO progress and interrupt shutdown

**Type:** Hardware UART  
**API baseline:** Zephyr 4.2  
**Verification:** authored and inspected source, not built or run against Zephyr here.

## Objective

Handle a partial uart_fifo_fill result and disable idle TX interrupts.

## Files and build

`src/main.c` is the entry point. Read `prj.conf` before building. Run commands
from the package root inside an initialized Zephyr workspace.

```sh
west build -p always -b YOUR_BOARD 16_uart_irq_transmit -d build/day5-16
west flash -d build/day5-16
```



## Execution explained

A static message stays valid. The callback advances offset by the accepted count. It disables TX-ready interrupts when all bytes are accepted or an error occurs. The completion signal means queued to hardware, not a guarantee that the last stop bit has left the pin.

## Expected observation

One message on the lab UART, with no continuous empty TX-ready interrupt loop.

Expected behavior is a teaching expectation, not captured target output.

## Experiment

Inspect offset in the callback. Do not assume uart_fifo_fill accepts the full message. Extend to a producer queue only after defining buffer ownership.

## Hardware notes

For hardware examples replace YOUR_BOARD with the exact board target. GPIO
examples require the stated `sw0` or `led0` aliases. UART examples require a free
controller aliased as `uartlab`, including correct pin control and serial settings.
Copy the provided .example overlay to app.overlay only after replacing its
placeholder with a real controller. Keep console, shell, and logging off the lab
UART. Async and interrupt-driven callbacks cannot share that same controller.
QEMU interrupt examples explicitly reject other boards and use software-pended
IRQs 20 and 21, which are unclaimed in the referenced stock v4.2.0 QEMU board DTS.
They do not configure a real peripheral source.
