# GPIO Driver Sample
## Overview
This example demonstrates the usage of the GPIO driver.  
It covers basic GPIO input/output operations, interrupt handling, and sleep API.

This sample shows:
- Basic GPIO configuration and pin control (`tlk_gpio_configure`, `tlk_gpio_pin_write`, `tlk_gpio_pin_toggle`).
- GPIO interrupt usage with callback registration (when `CONFIG_TLK_GPIO_DEMO_INTERRUPT` is enabled).

## How It Works

### Initialization
1. **LED0 Configuration**  
    LED0 is configured as an output.
    The sample toggles it with a 1-second delay inside the main loop to verify GPIO functionality.

2. **Optional Interrupt Configuration (`CONFIG_TLK_GPIO_DEMO_INTERRUPT`)**  
    When enabled:
    - LED1 is configured as output (toggled inside the interrupt callback).
    - KEY2 is configured as **output** and set to high level.
    - KEY0 is configured as **input with pull-down**.
    - A GPIO interrupt callback (`gpio_cb`) is registered.
    - The interrupt is set to trigger on the **rising edge** of KEY0.
    - `tlk_core_interrupt_enable()` enables global interrupts.

    When KEY0 triggers the interrupt, LED1 toggles inside the callback.

### Main Loop
The application enters an infinite `while` loop and performs:

- Periodic toggling of **LED0**
- `tlk_api_time_delay(TLK_SEC_TO_MS(1000))` followed by `tlk_api_sleep(1000)`
  demonstrating delay and sleep API usage in combination with GPIO output.

## Configuration Options
This sample uses the following configuration settings:

`CONFIG_TLK_GPIO_DEMO_INTERRUPT`  
Enables interrupt-based GPIO demonstration:
- Rising-edge interrupt on KEY0.
- LED1 toggles in the registered callback.

## Multi-core SoC (TL322X: D25 + N22)
The same sample runs on the N22 when it is given to it (`APP_N22`). The N22
doesn't drive the GPIOs: its `tlk_gpio` calls go over the mailbox to the D25,
which executes them in its mailbox interrupt (`TLK_GPIO_SERVER`) - also when
the D25 has no sample of its own (`system/multicore/service`).
`tlk_api_sleep()` polls the timer on the N22.

The D25 owns the GPIO interrupts. With `CONFIG_TLK_GPIO_DEMO_INTERRUPT` on
the N22 (it selects `TLK_GPIO_REMOTE_IRQ`), `tlk_gpio_irq_configure()` is
executed by the D25, which then forwards the pin's interrupts to the N22 as
mailbox events; the N22's callbacks run in its mailbox interrupt. Only edge
triggers can be forwarded, and a callback must not call the `tlk_gpio` API
(every call waits for the D25's answer) - the sample's N22 callback only
counts, `main()` toggles the LED.

Each core uses its own pins, so the sample can run on both at once:

| Core | Blinking LED | Interrupt key (rising edge) | Toggled by the interrupt |
|------|--------------|-----------------------------|--------------------------|
| D25  | LED0 (PC4)   | KEY0 (PG3)                  | LED1 (PC5), in the GPIO interrupt |
| N22  | LED3 (PC7)   | KEY1 (PG2), through the D25 | LED2 (PC6), in `main()` |

KEY2 (PG1) is driven high by both: the key between KEY2 and KEY0 interrupts
the D25, the one between KEY2 and KEY1 the N22.

To test both cores, give the sample to both: `APP_N22` also turns the N22 on.
One build makes both images; flash both of them:

```
make cmake SOC_SERIES=TL322X BOARD=TL322X_EVK APP=samples/gpio_demo APP_N22=samples/gpio_demo
make build
```

Enable `CONFIG_TLK_GPIO_DEMO_INTERRUPT` in both (`ci/max.defconfig`).
