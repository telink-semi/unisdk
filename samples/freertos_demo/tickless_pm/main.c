/********************************************************************************************************
 * @file    main.c
 *
 * @brief   This is the source file for Telink RISC-V MCU
 *
 * @author  Driver Group
 * @date    2026
 *
 * @par     Copyright (c) 2026, Telink Semiconductor (Shanghai) Co., Ltd. ("TELINK")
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

/*
 * Tickless idle with the PM suspend.
 * - The blink task wakes periodically and logs the kernel time against the STIMER time, they
 *   must stay equal across the suspends.
 * - The key wakes the chip from the sleep (pad wakeup) before the kernel timeout.
 * - With CONFIG_TLK_PM_RAM_RETENTION_ENABLE, long enough idle periods use the deep retention.
 *
 * Board setup, required for the key wakeup:
 * The key matrix must stay powered during the sleep. It can't be fed from a GPIO output: the pad
 * voltage isn't stable during the sleep (and the pin would leak current), so a key press may not
 * wake the chip. Connect KEY_2 (KEY3 on the board markup) to VBAT on the back side of the board.
 */

#include "common/include/tlk_utils.h"
#pragma message("Connect KEY_2 (KEY3 on the board) to VBAT, see the top of main.c")

#include "api/include/tlk_led.h"
#include "api/include/tlk_time.h"
#include "core/include/tlk_gpio.h"
#include "core/include/tlk_pm.h"
#include "core/include/tlk_stimer.h"
#include "properties/tlk_stimer.h"
#include "system/debug/log/tlk_log.h"
#include <FreeRTOS.h>
#include <semphr.h>
#include <task.h>

TLK_LOG_CREATE(demo_log, "DEMO");

/* The tasks log: the printf core alone takes about 1.5 KB of stack */
#define DEMO_TASK_STACK_WORDS (3072 / sizeof(StackType_t))

#define DEMO_BLINK_TASK_PRIORITY (tskIDLE_PRIORITY + 1)
#define DEMO_KEY_TASK_PRIORITY   (tskIDLE_PRIORITY + 2)

#define DEMO_BLINK_PERIOD_MS 2000
#define DEMO_REPORT_PERIODS  10

static SemaphoreHandle_t key_semaphore;

#if (configSUPPORT_STATIC_ALLOCATION == 1)
static StaticSemaphore_t key_semaphore_buf;
static StackType_t       blink_task_stack[DEMO_TASK_STACK_WORDS];
static StaticTask_t      blink_task_tcb;
static StackType_t       key_task_stack[DEMO_TASK_STACK_WORDS];
static StaticTask_t      key_task_tcb;
#endif

static struct tlk_gpio_irq_callback key_callback;

static void key_irq_handler(enum tlk_gpio_port port, enum tlk_gpio_pin pin)
{
    BaseType_t higher_priority_task_woken = pdFALSE;

    (void) port;
    (void) pin;

    xSemaphoreGiveFromISR(key_semaphore, &higher_priority_task_woken);

    portYIELD_FROM_ISR(higher_priority_task_woken);
}

static void blink_task(void* pvParameters)
{
    TickType_t last_wake     = xTaskGetTickCount();
    TickType_t report_ticks  = last_wake;
    uint32_t   report_stimer = tlk_stimer_get_tick();
    uint32_t   periods       = 0;

    (void) pvParameters;

    for (;;)
    {
        /* Blocks the task, the chip sleeps here */
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(DEMO_BLINK_PERIOD_MS));

        tlk_api_led_toggle(0);

        if (++periods == DEMO_REPORT_PERIODS)
        {
            const TickType_t now_ticks  = xTaskGetTickCount();
            const uint32_t   now_stimer = tlk_stimer_get_tick();
            /* The report period is far below the 32-bit STIMER wrap */
            const uint32_t kernel_ms =
                (uint32_t) (((uint64_t) (now_ticks - report_ticks) * 1000) / configTICK_RATE_HZ);
            const uint32_t stimer_ms =
                (uint32_t) (((uint64_t) (now_stimer - report_stimer) * 1000) / UNISDK_STIMER_CLOCK);

            /* The PM hooks (and tlk_core_init after a deep retention) run on the idle stack */
            const UBaseType_t idle_free =
                uxTaskGetStackHighWaterMark(xTaskGetIdleTaskHandle()) * sizeof(StackType_t);

            TLK_LOG_INFO(demo_log,
                         "Kernel %u ms, STIMER %u ms, idle stack free %u bytes",
                         (unsigned int) kernel_ms,
                         (unsigned int) stimer_ms,
                         (unsigned int) idle_free);

            report_ticks  = now_ticks;
            report_stimer = now_stimer;
            periods       = 0;
        }

        /* Busy-wait, keeps the chip awake to show it's on */
        tlk_api_time_delay(TLK_MS_TO_US(DEMO_BLINK_PERIOD_MS / 2));
    }
}

static void key_init(void)
{
    /* The key matrix is powered from VBAT, see the board setup at the top of the file */
    tlk_gpio_configure(PINMUX_KEY_0_PORT, PINMUX_KEY_0_PIN, TLK_GPIO_INPUT_PULL_DOWN);

    key_callback.handler = key_irq_handler;
    key_callback.pin     = PINMUX_KEY_0_PIN;
    tlk_gpio_irq_add_callback(PINMUX_KEY_0_PORT, &key_callback);
    tlk_gpio_irq_configure(PINMUX_KEY_0_PORT, PINMUX_KEY_0_PIN, TLK_GPIO_INTR_RISING_EDGE);

    /* Without it the key would be seen only at the next timer wakeup */
    tlk_pm_set_gpio_wakeup(PINMUX_KEY_0_PORT, PINMUX_KEY_0_PIN, TLK_PM_GPIO_WAKEUP_LEVEL_HIGH);
}

static void key_task(void* pvParameters)
{
    uint32_t presses = 0;

    (void) pvParameters;

    key_init();

    for (;;)
    {
        if (xSemaphoreTake(key_semaphore, portMAX_DELAY) == pdTRUE)
        {
            presses++;
            tlk_api_led_toggle(1);
            TLK_LOG_INFO(demo_log,
                         "Key pressed %u times, tick %u",
                         (unsigned int) presses,
                         (unsigned int) xTaskGetTickCount());
        }
    }
}

int main(void)
{
#if (configSUPPORT_STATIC_ALLOCATION == 1)
    key_semaphore = xSemaphoreCreateBinaryStatic(&key_semaphore_buf);
#else
    key_semaphore = xSemaphoreCreateBinary();
#endif
    if (key_semaphore == NULL)
    {
        TLK_LOG_ERROR(demo_log, "Failed to create the key semaphore");
    }

#if (configSUPPORT_STATIC_ALLOCATION == 1)
    if (xTaskCreateStatic(blink_task,
                          "Blink",
                          DEMO_TASK_STACK_WORDS,
                          NULL,
                          DEMO_BLINK_TASK_PRIORITY,
                          blink_task_stack,
                          &blink_task_tcb) == NULL)
#else
    if (xTaskCreate(
            blink_task, "Blink", DEMO_TASK_STACK_WORDS, NULL, DEMO_BLINK_TASK_PRIORITY, NULL) !=
        pdPASS)
#endif
    {
        TLK_LOG_ERROR(demo_log, "Failed to create the blink task");
    }

#if (configSUPPORT_STATIC_ALLOCATION == 1)
    if (xTaskCreateStatic(key_task,
                          "Key",
                          DEMO_TASK_STACK_WORDS,
                          NULL,
                          DEMO_KEY_TASK_PRIORITY,
                          key_task_stack,
                          &key_task_tcb) == NULL)
#else
    if (xTaskCreate(key_task, "Key", DEMO_TASK_STACK_WORDS, NULL, DEMO_KEY_TASK_PRIORITY, NULL) !=
        pdPASS)
#endif
    {
        TLK_LOG_ERROR(demo_log, "Failed to create the key task");
    }

    vTaskStartScheduler();

    TLK_LOG_ERROR(demo_log, "Failed to start the scheduler");

    for (;;)
        ;
}
