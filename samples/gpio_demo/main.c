/********************************************************************************************************
 * @file    main.c
 *
 * @brief   This is the source file for Telink RISC-V MCU
 *
 * @author  Driver Group
 * @date    2019
 *
 * @par     Copyright (c) 2019, Telink Semiconductor (Shanghai) Co., Ltd. ("TELINK")
 *
 *          Licensed under the Apache License, Version 2.0 (the "License");
 *          you may not use this file except in compliance with the License.
 *          You may obtain a copy of the License at
 *
 *              http://www.apache.org/licenses/LICENSE-2.0
 *
 *          Unless required by applicable law or agreed to in writing, software
 *          distributed under the License is distributed on an "AS IS" BASIS,
 *          WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *          See the License for the specific language governing permissions and
 *          limitations under the License.
 *
 *******************************************************************************************************/
#include "api/include/tlk_sleep.h"
#include "api/include/tlk_time.h"
#include "common/include/tlk_utils.h"
#include "core/include/tlk_core.h"
#include "core/include/tlk_gpio.h"
#include "properties/tlk_chip.h"

/*
 * Multi-core SoC (TL322X): the D25 drives the GPIOs and takes their interrupts. The same sample
 * built for the N22 uses other pins, so both images can run at once:
 *
 *            blinking LED   interrupt key (rising edge)   LED toggled by the interrupt
 *   D25      LED0           KEY0                          LED1 - in the GPIO interrupt
 *   N22      LED3           KEY1 (via the D25)            LED2 - in main(), see below
 *
 * KEY2 is driven high on both: pressing a key connects it to KEY0/KEY1.
 */
#if !UNISDK_CHIP_CPU_MASTER
#define DEMO_BLINK_LED_PORT PINMUX_LED_3_PORT
#define DEMO_BLINK_LED_PIN  PINMUX_LED_3_PIN
#define DEMO_IRQ_LED_PORT   PINMUX_LED_2_PORT
#define DEMO_IRQ_LED_PIN    PINMUX_LED_2_PIN
#define DEMO_IRQ_KEY_PORT   PINMUX_KEY_1_PORT
#define DEMO_IRQ_KEY_PIN    PINMUX_KEY_1_PIN
#else
#define DEMO_BLINK_LED_PORT PINMUX_LED_0_PORT
#define DEMO_BLINK_LED_PIN  PINMUX_LED_0_PIN
#define DEMO_IRQ_LED_PORT   PINMUX_LED_1_PORT
#define DEMO_IRQ_LED_PIN    PINMUX_LED_1_PIN
#define DEMO_IRQ_KEY_PORT   PINMUX_KEY_0_PORT
#define DEMO_IRQ_KEY_PIN    PINMUX_KEY_0_PIN
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_GPIO_DEMO_INTERRUPT)

#if !UNISDK_CHIP_CPU_MASTER
/* N22: the callback runs in the mailbox interrupt, where the tlk_gpio API (a call to the D25 that
 * waits for its answer) can't be used - it only counts, main() toggles the LED. */
static volatile uint32_t gpio_irq_count;

void gpio_cb(enum tlk_gpio_port port, enum tlk_gpio_pin pin)
{
    (void) port;
    (void) pin;
    gpio_irq_count++;
}
#else
void gpio_cb(enum tlk_gpio_port port, enum tlk_gpio_pin pin)
{
    (void) port;
    (void) pin;
    tlk_gpio_pin_toggle(DEMO_IRQ_LED_PORT, DEMO_IRQ_LED_PIN);
}
#endif

static struct tlk_gpio_irq_callback callback = {.handler = gpio_cb, .pin = DEMO_IRQ_KEY_PIN};
#endif

int main(void)
{
    tlk_gpio_configure(DEMO_BLINK_LED_PORT, DEMO_BLINK_LED_PIN, TLK_GPIO_OUTPUT);
    tlk_gpio_configure(DEMO_IRQ_LED_PORT, DEMO_IRQ_LED_PIN, TLK_GPIO_OUTPUT);

#if TLK_IS_ENABLED(CONFIG_TLK_GPIO_DEMO_INTERRUPT)

    // Applying HIGH to KEY_2 pin to detect a logic '1' on the interrupt key, when pressed.
    tlk_gpio_configure(PINMUX_KEY_2_PORT, PINMUX_KEY_2_PIN, TLK_GPIO_OUTPUT);
    tlk_gpio_pin_write(PINMUX_KEY_2_PORT, PINMUX_KEY_2_PIN, 1);

    tlk_gpio_configure(DEMO_IRQ_KEY_PORT, DEMO_IRQ_KEY_PIN, TLK_GPIO_INPUT_PULL_DOWN);

    tlk_gpio_irq_add_callback(DEMO_IRQ_KEY_PORT, &callback);
    tlk_gpio_irq_configure(DEMO_IRQ_KEY_PORT, DEMO_IRQ_KEY_PIN, TLK_GPIO_INTR_RISING_EDGE);

    tlk_core_interrupt_enable();
#endif

#if !UNISDK_CHIP_CPU_MASTER
    /* N22: blink every 2 s, and check the interrupt count every 20 ms meanwhile. */
#if TLK_IS_ENABLED(CONFIG_TLK_GPIO_DEMO_INTERRUPT)
    uint32_t handled = 0;
#endif

    while (1)
    {
        for (uint32_t i = 0; i < TLK_SEC_TO_MS(2) / 20; i++)
        {
#if TLK_IS_ENABLED(CONFIG_TLK_GPIO_DEMO_INTERRUPT)
            uint32_t count = gpio_irq_count;
            if (count != handled)
            {
                handled = count;
                tlk_gpio_pin_toggle(DEMO_IRQ_LED_PORT, DEMO_IRQ_LED_PIN);
            }
#endif
            tlk_api_sleep(20);
        }
        tlk_gpio_pin_toggle(DEMO_BLINK_LED_PORT, DEMO_BLINK_LED_PIN);
    }
#else
    while (1)
    {
        tlk_gpio_pin_toggle(DEMO_BLINK_LED_PORT, DEMO_BLINK_LED_PIN);
        tlk_api_time_delay(TLK_SEC_TO_US(2));
        tlk_api_sleep(TLK_SEC_TO_MS(2));
    }
#endif
}
