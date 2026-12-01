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
#include "common/include/tlk_utils.h"

#include "system/debug/log/tlk_log.h"

#if TLK_IS_ENABLED(CONFIG_TLK_TASK_PLANNER_MODE_SCHEDULER)
#include "system/task_planner/task_planner.h"
#endif

#include "api/include/tlk_time.h"

/*
 * The demo runs one stage per second, in a loop:
 *   0. Config summary
 *   1. Levels and modules - lines above CONFIG_TLK_DEBUG_LOG_LEVEL are compiled out
 *   2. Priority          - cost of one log call: QUEUED only formats, IMMEDIATE also sends
 *   3. Truncation        - a message longer than the buffer ends with "...[+N]"
 *   4. Hexdump
 *   5. Drops (QUEUED)    - a burst larger than the queue ends with "[N messages dropped]"
 *   6. Panic             - synchronous output, flushes the queue first
 *
 * How the demo runs:
 *   - without the task planner: main() polls the stages and calls TLK_LOG_FLUSH() itself
 *   - loop planner: user_loop() polls the stages, the logger registers its own flush loop
 *   - scheduler planner: a demo task runs one stage per period, the logger registers its own
 *     flush task (CONFIG_TLK_DEBUG_LOG_FLUSH_PERIOD)
 */

TLK_LOG_CREATE(demo_log, "LOG_DEMO");
TLK_LOG_CREATE(sensor_log, "SENSOR");

#define DEMO_STAGE_PERIOD_MS 1000

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PRIO_QUEUED)
#define DEMO_LOG_MODE "QUEUED"
#else
#define DEMO_LOG_MODE "IMMEDIATE"
#endif

enum demo_stage
{
    DEMO_STAGE_CONFIG,
    DEMO_STAGE_LEVELS,
    DEMO_STAGE_PRIORITY,
    DEMO_STAGE_TRUNCATION,
    DEMO_STAGE_HEXDUMP,
    DEMO_STAGE_DROPS,
    DEMO_STAGE_PANIC,
    DEMO_STAGE_COUNT
};

static void demo_config(void)
{
    static uint32_t round = 0;

    TLK_LOG_INFO(demo_log, "===== Round %" PRIu32 " =====", round++);
#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PRIO_QUEUED)
    TLK_LOG_INFO(demo_log,
                 "Mode: %s, level: %d, buffer: %d B, queue: %d slots",
                 DEMO_LOG_MODE,
                 CONFIG_TLK_DEBUG_LOG_LEVEL,
                 CONFIG_TLK_DEBUG_LOG_BUFFER_SIZE,
                 CONFIG_TLK_DEBUG_LOG_QUEUE_SIZE);
#else
    TLK_LOG_INFO(demo_log,
                 "Mode: %s, level: %d, buffer: %d B",
                 DEMO_LOG_MODE,
                 CONFIG_TLK_DEBUG_LOG_LEVEL,
                 CONFIG_TLK_DEBUG_LOG_BUFFER_SIZE);
#endif
}

static void demo_levels(void)
{
    static uint32_t sample = 0;

    // Only the levels up to CONFIG_TLK_DEBUG_LOG_LEVEL are printed, the rest are compiled out
    TLK_LOG_ERROR(demo_log, "Error line");
    TLK_LOG_WARN(demo_log, "Warning line");
    TLK_LOG_INFO(demo_log, "Info line");
    TLK_LOG_DEBUG(demo_log, "Debug line, visible only with the DEBUG level");

    // The module name in the prefix comes from the log object
    TLK_LOG_INFO(
        sensor_log, "Sample %" PRIu32 ": temperature %d.%d C", sample, 23, (int) (sample % 10));
    sample++;
}

static void demo_priority(void)
{
    // QUEUED: the call only formats the message into a free slot and returns.
    // IMMEDIATE: the call also waits until the whole line is sent.
    uint32_t start = tlk_api_time_micros();
    TLK_LOG_INFO(demo_log, "This line is used to measure the cost of one log call");
    uint32_t elapsed = tlk_api_time_micros() - start;

    TLK_LOG_INFO(demo_log, "%s: the call above took %" PRIu32 " us", DEMO_LOG_MODE, elapsed);
}

static void demo_truncation(void)
{
    // A message longer than the buffer is cut, and its end is replaced by "...[+N]",
    // where N is the number of characters that didn't fit
    static char long_text[CONFIG_TLK_DEBUG_LOG_BUFFER_SIZE + 32];

    for (uint32_t i = 0; i < sizeof(long_text) - 1; i++)
    {
        long_text[i] = (char) ('a' + i % 26);
    }
    long_text[sizeof(long_text) - 1] = '\0';

    TLK_LOG_INFO(demo_log, "%d chars message:", (int) (sizeof(long_text) - 1));
    TLK_LOG_INFO(demo_log, "%s", long_text);
}

static void demo_hexdump(void)
{
    static const struct
    {
        char     name[12];
        uint32_t id;
        uint16_t flags;
        uint8_t  data[6];
    } packet = {"Telink log", 0x12345678, 0xA5A5, {1, 2, 3, 4, 5, 6}};

    TLK_LOG_INFO(demo_log, "Hexdump of a %d bytes packet:", (int) sizeof(packet));
    TLK_LOG_HEXDUMP_INFO(demo_log, &packet, sizeof(packet));
}

static void demo_drops(void)
{
#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PRIO_QUEUED)
    // The queue was emptied after the previous stage. This line takes one slot, so the burst has
    // QUEUE_SIZE - 1 free slots. The rest of the burst is dropped and counted, and the
    // "[N messages dropped]" line follows the last line that fit.
    const uint32_t burst = CONFIG_TLK_DEBUG_LOG_QUEUE_SIZE + 4;
    const uint32_t fit   = CONFIG_TLK_DEBUG_LOG_QUEUE_SIZE - 1;

    TLK_LOG_INFO(demo_log,
                 "Burst of %" PRIu32 " lines: expect %" PRIu32 " dropped after line %" PRIu32,
                 burst,
                 burst - fit,
                 fit);

    for (uint32_t i = 1; i <= burst; i++)
    {
        TLK_LOG_INFO(demo_log, "Burst line %" PRIu32 "/%" PRIu32, i, burst);
    }
#else
    TLK_LOG_INFO(demo_log, "IMMEDIATE mode: nothing is dropped, each call waits for the output");
#endif
}

static void demo_panic(void)
{
    // Synchronous, from any context (task, ISR, exception, OS hooks). Prints the queued lines
    // first to keep the order. Without CONFIG_TLK_DEBUG_LOG_PANIC it falls back to an error log.
    TLK_LOG_INFO(demo_log, "Queued before the panic line, still printed first");
    TLK_LOG_PANIC(demo_log, "Panic line: sent synchronously");
}

// Runs the next stage
static void demo_step(void)
{
    static enum demo_stage stage = DEMO_STAGE_CONFIG;

    switch (stage)
    {
    case DEMO_STAGE_CONFIG:
        demo_config();
        break;
    case DEMO_STAGE_LEVELS:
        demo_levels();
        break;
    case DEMO_STAGE_PRIORITY:
        demo_priority();
        break;
    case DEMO_STAGE_TRUNCATION:
        demo_truncation();
        break;
    case DEMO_STAGE_HEXDUMP:
        demo_hexdump();
        break;
    case DEMO_STAGE_DROPS:
        demo_drops();
        break;
    case DEMO_STAGE_PANIC:
    default:
        demo_panic();
        break;
    }

    stage = (enum demo_stage)((stage + 1) % DEMO_STAGE_COUNT);
}

#if TLK_IS_DISABLED(CONFIG_TLK_TASK_PLANNER) || TLK_IS_ENABLED(CONFIG_TLK_TASK_PLANNER_MODE_LOOP)

// Polled modes: runs the next stage once the stage period has passed
static void demo_poll(void)
{
    static uint32_t last = 0;

    uint32_t now = tlk_api_time_micros();
    if (now - last < TLK_MS_TO_US(DEMO_STAGE_PERIOD_MS))
    {
        return;
    }
    last = now;

    demo_step();
}

#endif

#if TLK_IS_DISABLED(CONFIG_TLK_TASK_PLANNER)

int main(void)
{
    while (1)
    {
        demo_poll();
        // Without the task planner, the application sends the queued logs itself
        TLK_LOG_FLUSH();
    }
}

#elif TLK_IS_ENABLED(CONFIG_TLK_TASK_PLANNER_MODE_LOOP)

// The logger registers its own flush loop, it runs between the user_loop() calls
void user_setup(void) {}

void user_loop(void)
{
    demo_poll();
}

#elif TLK_IS_ENABLED(CONFIG_TLK_TASK_PLANNER_MODE_SCHEDULER)

// The logger spawns its own flush task, it sends the queued logs between the demo task runs
void user_setup(void) {}

static void demo_task(tTask* t)
{
    demo_step();
    TASK_DELAY(t, TASK_MS(DEMO_STAGE_PERIOD_MS));
}

TASK_SPAWN(demo_task_obj, demo_task)

#endif
