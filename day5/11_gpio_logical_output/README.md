# 11. GPIO output and active-low flags

**Type:** Hardware GPIO  
**API baseline:** Zephyr 4.2  
**Verification:** authored and inspected source, not built or run against Zephyr here.

## Objective

Let devicetree translate logical active state into the correct electrical level.

## Files and build

`src/main.c` is the entry point. Read `prj.conf` before building. Run commands
from the package root inside an initialized Zephyr workspace.

```sh
west build -p always -b YOUR_BOARD 11_gpio_logical_output -d build/day5-11
west flash -d build/day5-11
```



## Execution explained

gpio_pin_set_dt applies the active-low flag in the GPIO specification. Logical 1 requests the LED active state even if the physical pin must go low.

## Expected observation

The LED follows logical off/on requests. Verify the board LED polarity.

Expected behavior is a teaching expectation, not captured target output.

## Experiment

Compare gpio_pin_get_dt with gpio_pin_get_raw from the API on the actual controller. Do not change DTS polarity unless the schematic supports the change.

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
