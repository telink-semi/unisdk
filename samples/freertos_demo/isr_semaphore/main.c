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

#include "api/include/tlk_led.h"
#include "core/include/tlk_gpio.h"
#include "system/debug/log/tlk_log.h"
#include <FreeRTOS.h>
#include <semphr.h>
#include <task.h>

TLK_LOG_CREATE(demo_log, "DEMO");

/* The key task logs: the printf core alone takes about 1.5 KB of stack */
#define DEMO_TASK_STACK_WORDS (3072 / sizeof(StackType_t))

#define DEMO_BLINK_TASK_PRIORITY (tskIDLE_PRIORITY + 1)
#define DEMO_KEY_TASK_PRIORITY   (tskIDLE_PRIORITY + 2)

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
    (void) pvParameters;

    for (;;)
    {
        tlk_api_led_toggle(0);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

static void key_init(void)
{
    tlk_gpio_configure(PINMUX_KEY_2_PORT, PINMUX_KEY_2_PIN, TLK_GPIO_OUTPUT);
    tlk_gpio_pin_write(PINMUX_KEY_2_PORT, PINMUX_KEY_2_PIN, 1);

    tlk_gpio_configure(PINMUX_KEY_0_PORT, PINMUX_KEY_0_PIN, TLK_GPIO_INPUT_PULL_DOWN);

    key_callback.handler = key_irq_handler;
    key_callback.pin     = PINMUX_KEY_0_PIN;
    tlk_gpio_irq_add_callback(PINMUX_KEY_0_PORT, &key_callback);
    tlk_gpio_irq_configure(PINMUX_KEY_0_PORT, PINMUX_KEY_0_PIN, TLK_GPIO_INTR_RISING_EDGE);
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
            TLK_LOG_INFO(demo_log, "Key pressed %u times", (unsigned int) presses);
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
