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
#include "system/debug/log/tlk_log.h"
#include <FreeRTOS.h>
#include <task.h>

TLK_LOG_CREATE(demo_log, "DEMO");

#define DEMO_TASK_STACK_WORDS (configMINIMAL_STACK_SIZE * 5)

void vTask1(void* pvParameters);
void vTask2(void* pvParameters);

// Static allocation is preferred when available
#if (configSUPPORT_STATIC_ALLOCATION == 1)
static StackType_t  task1_stack[DEMO_TASK_STACK_WORDS];
static StaticTask_t task1_tcb;
static StackType_t  task2_stack[DEMO_TASK_STACK_WORDS];
static StaticTask_t task2_tcb;
#endif

int main(void)
{
#if (configSUPPORT_STATIC_ALLOCATION == 1)
    if (xTaskCreateStatic(
            vTask1, "Task 1", DEMO_TASK_STACK_WORDS, NULL, 1, task1_stack, &task1_tcb) == NULL)
#else
    if (xTaskCreate(vTask1, "Task 1", DEMO_TASK_STACK_WORDS, NULL, 1, NULL) != pdPASS)
#endif
    {
        TLK_LOG_ERROR(demo_log, "Failed to create Task 1");
    }

#if (configSUPPORT_STATIC_ALLOCATION == 1)
    if (xTaskCreateStatic(
            vTask2, "Task 2", DEMO_TASK_STACK_WORDS, NULL, 1, task2_stack, &task2_tcb) == NULL)
#else
    if (xTaskCreate(vTask2, "Task 2", DEMO_TASK_STACK_WORDS, NULL, 1, NULL) != pdPASS)
#endif
    {
        TLK_LOG_ERROR(demo_log, "Failed to create Task 2");
    }

    vTaskStartScheduler();

    TLK_LOG_ERROR(demo_log, "Failed to start the scheduler");

    for (;;)
        ;
}

void vTask1(void* pvParameters)
{
    (void) pvParameters;

    for (;;)
    {
        tlk_api_led_toggle(0);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

void vTask2(void* pvParameters)
{
    (void) pvParameters;

    for (;;)
    {
        tlk_api_led_toggle(1);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
