/********************************************************************************************************
 * @file    main.c
 *
 * @brief   The service: what a CPU of a multi-core chip runs when it has no sample.
 *
 *          main() only sleeps, so this CPU never keeps the other one from running or sleeping. The
 * drivers another CPU calls on this one are set up before it, in the pre-init, and answer in the
 * mailbox interrupt.
 *
 *          With the PM (CONFIG_TLK_PM) the sleep is tlk_pm_sleep(), with no timeout:
 *          - slave CPU (always with the PM): it is idle until one of its interrupts, and the master
 *            CPU may put the chip to sleep meanwhile;
 *          - master CPU (with the PM if the slave's application has it): it puts the chip to sleep
 *            while the slave is idle in its own tlk_pm_sleep(), until the slave's deadline or
 *            wake-up source.
 *          Without the PM, or when the chip can't sleep now, it is a plain WFI.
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
#include "core/include/tlk_core.h"

#include <stdbool.h>

#if TLK_IS_ENABLED(CONFIG_TLK_PM) &&                                                               \
    (TLK_IS_ENABLED(CONFIG_TLK_PM_SUSPEND) || TLK_IS_ENABLED(CONFIG_TLK_PM_RAM_RETENTION_ENABLE))
#define SERVICE_PM 1
#else
#define SERVICE_PM 0
#endif

#if SERVICE_PM

#include "core/include/tlk_pm.h"
#include "properties/tlk_stimer.h"

#include <stdint.h>

/* Sleep in the mode, with no timeout. False if it was refused: no sleep, no wait. */
static bool service_sleep_in(enum tlk_pm_sleep_mode mode)
{
    const struct tlk_pm_sleep_tick forever = {
        .ticks     = UINT32_MAX,
        .tick_base = UNISDK_STIMER_CLOCK,
        .mode      = PM_TICK_STIMER,
    };
    enum tlk_pm_sleep_status status = tlk_pm_sleep(mode, forever);

    return status == TLK_PM_SLEEP_OK || status == TLK_PM_SLEEP_SUSPEND_FALLBACK;
}

/* The deepest sleep that keeps the RAM. A deep sleep without retention isn't one: it reboots both
 * CPUs, and the other one's application would start again. */
static bool service_sleep(void)
{
#if TLK_IS_ENABLED(CONFIG_TLK_PM_RAM_RETENTION_ENABLE)
    if (service_sleep_in(TLK_PM_SLEEP_MODE_DEEP_RETENTION))
    {
        return true;
    }
#endif
#if TLK_IS_ENABLED(CONFIG_TLK_PM_SUSPEND)
    /* Also when a deep retention is too long for the other CPU's deadline. */
    if (service_sleep_in(TLK_PM_SLEEP_MODE_SUSPEND))
    {
        return true;
    }
#endif
    return false;
}

#else

static bool service_sleep(void)
{
    return false;
}

#endif /* SERVICE_PM */

int main(void)
{
    tlk_core_interrupt_enable();

    while (1)
    {
        /* The interrupts are off from the sleep's refusal to the WFI: the other CPU's doorbell in
         * between (it's idle now: try again) stays pending and ends the WFI, instead of being
         * taken before it and missed. It is taken after the restore. */
        uint32_t irq = tlk_core_interrupt_disable();

        if (!service_sleep())
        {
            __asm__ __volatile__("wfi");
        }

        tlk_core_interrupt_restore(irq);
    }
}
