#include "api/include/tlk_sleep.h"
#include "common/include/tlk_init.h"
#include "core/include/tlk_core.h"
#include "core/include/tlk_mtimer.h"
#include "properties/tlk_mtimer.h"

#if TLK_IS_ENABLED(CONFIG_TLK_OS)
#include "system/osal/tlk_osal_priv.h"
#elif TLK_IS_ENABLED(CONFIG_TLK_PM)
#include "core/include/tlk_pm.h"
#endif

#define TLK_API_CONVERT_MS_DELAY_TO_TICKS(ms)                                                      \
    ((uint64_t) (((uint64_t) (ms) * UNISDK_MTIMER_CYCLES_PER_SECOND) / 1000ULL))

#if TLK_IS_ENABLED(CONFIG_TLK_OS)

/*
 * The kernel owns the MTIMER (tick, tickless PM): the task is delayed and the idle task decides
 * on the sleep. Where blocking isn't allowed (before the scheduler starts, scheduler suspended,
 * interrupts disabled) the mtime is polled instead.
 */
void tlk_api_sleep(uint32_t duration_ms)
{
    if (duration_ms < 1)
        return;

    if (tlk_osal_priv_can_block())
    {
        /* Rounded up to whole ticks, +1 for the elapsed part of the current tick: the delay counts
         * tick interrupts, so it never ends early */
        TLK_OSAL_PRIV_DELAY(TLK_OSAL_US_TO_TICKS((uint64_t) duration_ms * 1000ULL) + 1);
        return;
    }

    const uint64_t start = tlk_mtimer_get_mtime();
    const uint64_t ticks = TLK_API_CONVERT_MS_DELAY_TO_TICKS(duration_ms);

    while ((tlk_mtimer_get_mtime() - start) < ticks)
    {
    }
}

#else

#if TLK_IS_ENABLED(CONFIG_TLK_MTIMER_IRQ)

void tlk_api_time_handle_mtimer_callback(void)
{
    tlk_mtimer_irq_disable();
    tlk_mtimer_set_mtime_compare(tlk_mtimer_get_mtime() + 1);
}

void tlk_api_time_init_mtimer(void)
{
    tlk_mtimer_irq_register_callback(tlk_api_time_handle_mtimer_callback);
}

TLK_REGISTER_PRE_INIT(tlk_api_time_init_mtimer, TLK_INIT_LEVEL_DRIVER, TLK_INIT_PRIORITY_NORMAL);

#endif /* CONFIG_TLK_MTIMER_IRQ */

#if TLK_IS_ENABLED(CONFIG_TLK_PM)
static bool tlk_api_sleep_pm(uint32_t duration_ms)
{
    enum tlk_pm_sleep_mode mode =
        TLK_IF_ENABLED_ELSE(CONFIG_TLK_PM_RAM_RETENTION_ENABLE,
                            (TLK_PM_SLEEP_MODE_DEEP_RETENTION),
                            (TLK_IF_ENABLED_ELSE(CONFIG_TLK_PM_DEEP_SLEEP,
                                                 (TLK_PM_SLEEP_MODE_DEEP_SLEEP),
                                                 (TLK_PM_SLEEP_MODE_SUSPEND))));
    enum tlk_pm_sleep_status pm_sleep_state = TLK_PM_SLEEP_MS(mode, duration_ms);

    return pm_sleep_state == TLK_PM_SLEEP_OK || pm_sleep_state == TLK_PM_SLEEP_SUSPEND_FALLBACK;
}
#endif

void tlk_api_sleep(uint32_t duration_ms)
{
    if (duration_ms < 1)
        return;

#if TLK_IS_ENABLED(CONFIG_TLK_PM)
    if (tlk_api_sleep_pm(duration_ms))
    {
        return;
    }
    else
#endif
    {
        const uint64_t sleep_duration_tick = TLK_API_CONVERT_MS_DELAY_TO_TICKS(duration_ms);
        const uint64_t current_time        = tlk_mtimer_get_mtime();

#if TLK_IS_ENABLED(CONFIG_TLK_MTIMER_IRQ)
        tlk_mtimer_set_mtime_compare(current_time + sleep_duration_tick);
        tlk_mtimer_irq_enable();
        tlk_core_interrupt_enable();

        while (tlk_mtimer_get_mtime() < current_time + sleep_duration_tick)
        {
            __asm__ __volatile__("wfi");

#if TLK_IS_ENABLED(CONFIG_TLK_PM) && TLK_IS_ENABLED(CONFIG_TLK_MULTICORE_USE_SLAVE_CORES)
            /* Multi-core SoC (TL322X D25): the chip couldn't sleep while the N22 ran. It rings the
             * mailbox doorbell when it goes idle: try again, for the time left. */
            uint64_t now = tlk_mtimer_get_mtime();
            uint64_t end = current_time + sleep_duration_tick;
            uint32_t left_ms =
                (now < end) ? (uint32_t) ((end - now) * 1000ULL / UNISDK_MTIMER_CYCLES_PER_SECOND)
                            : 0;
            if (left_ms && tlk_api_sleep_pm(left_ms))
            {
                return;
            }
#endif
        }
#else
        /* No mtimer interrupt on this core (TLK_MTIMER_IRQ): poll. */
        while (tlk_mtimer_get_mtime() < current_time + sleep_duration_tick)
        {
        }
#endif
    }
}

#endif
