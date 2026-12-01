#include "core/include/tlk_mtimer.h"
#include "core/include/tlk_core.h"
#include "registers/tlk_mtimer.h"

/* ==== MACROS ==== */
#define TLK_MTIMER_MIE_MASK                                                                        \
    ((TLK_IS_ENABLED(CONFIG_TLK_MTIMER_IRQ_NEST_PLIC_SW) ? TLK_FLD_MIE_MSIE : 0) |                 \
     (TLK_IS_ENABLED(CONFIG_TLK_MTIMER_IRQ_NEST_PLIC) ? TLK_FLD_MIE_MEIE : 0))
/* ==== MACROS ==== */

#if TLK_IS_ENABLED(CONFIG_TLK_MTIMER_IRQ)
static void (*tlk_mtimer_callback)(void) = NULL;
#endif

/* ==== DRIVER APIs ==== */
void tlk_mtimer_set_mtime(uint64_t time)
{
    tlk_mtimer_reg.time_l = 0;
    tlk_mtimer_reg.time_h = (uint32_t) (time >> 32);
    tlk_mtimer_reg.time_l = (uint32_t) time;
}

uint64_t tlk_mtimer_get_mtime(void)
{
    uint32_t mtime_l, mtime_h;

    do
    {
        mtime_h = tlk_mtimer_reg.time_h;
        mtime_l = tlk_mtimer_reg.time_l;
    } while (mtime_h != tlk_mtimer_reg.time_h);

    return (((uint64_t) mtime_h) << 32) | mtime_l;
}

void tlk_mtimer_set_mtime_compare(uint64_t time)
{
    tlk_mtimer_reg.compare_l = 0xffffffff;
    tlk_mtimer_reg.compare_h = (uint32_t) (time >> 32);
    tlk_mtimer_reg.compare_l = (uint32_t) time;
}

uint64_t tlk_mtimer_get_mtime_compare(void)
{
    uint32_t mtimecmp_l, mtimecmp_h;

    mtimecmp_h = tlk_mtimer_reg.compare_h;
    mtimecmp_l = tlk_mtimer_reg.compare_l;

    return (((uint64_t) mtimecmp_h) << 32) | mtimecmp_l;
}

#if TLK_IS_ENABLED(CONFIG_TLK_MTIMER_IRQ)
void tlk_mtimer_irq_register_callback(void (*cb)(void))
{
    tlk_mtimer_callback = cb;
}
#endif
/* ==== DRIVER APIs ==== */

/* ==== IRQ HELPERS ==== */
#if TLK_IS_ENABLED(CONFIG_TLK_MTIMER_IRQ)
_tlk_attribute_ram_code_sec_ void tlk_mtimer_irq_handle(void)
{
#if TLK_IS_ENABLED(CONFIG_TLK_MTIMER_IRQ_USE_NEST)
    /* save CSRs to stack */
    tlk_core_save_nested_context();
    /* 1. set global interupts
     * 2. before enable global interrupts, disable the timer interrupt to prevent re-entry */
    tlk_write_csr(NDS_MIE, TLK_MTIMER_MIE_MASK & tlk_read_csr(NDS_MIE));
    /* enable global interupts */
    tlk_set_csr(NDS_MSTATUS, TLK_FLD_MSTATUS_MIE);
#endif

    /* call the handler */
    if (tlk_mtimer_callback)
        tlk_mtimer_callback();

#if TLK_IS_ENABLED(CONFIG_TLK_MTIMER_IRQ_USE_NEST)
    /* disable global interrupts before critical section */
    tlk_clear_csr(NDS_MSTATUS, TLK_FLD_MSTATUS_MIE);
    /* restore CSRs */
    tlk_core_restore_nested_context();
#endif
}

#endif
/* ==== IRQ HELPERS ==== */

/* ==== PM ==== */
#if TLK_IS_ENABLED(CONFIG_TLK_PM)

#include "common/include/tlk_init.h"
#include "core/include/tlk_stimer.h"
#include "properties/tlk_mtimer.h"
#include "properties/tlk_stimer.h"

/*
 * The MTIMER is moved forward by the STIMER time elapsed since the save.
 * The PM driver runs the hooks with irq disabled, so the save point doesn't affect the accuracy.
 * It's the last save hook only so it keeps a compare value set by an earlier hook, and the
 * first restore hook so the other ones already see the recovered time.
 */
static struct
{
    uint64_t mtime;
    uint64_t mtimecmp;
    uint32_t stimer_tick;
} tlk_mtimer_pm_context;

static void tlk_mtimer_pm_save(void)
{
    tlk_mtimer_pm_context.mtimecmp    = tlk_mtimer_get_mtime_compare();
    tlk_mtimer_pm_context.stimer_tick = tlk_stimer_get_tick();
    tlk_mtimer_pm_context.mtime       = tlk_mtimer_get_mtime();
}

static void tlk_mtimer_pm_restore(void)
{
    /* The sleep is limited to 7/8 of the 32-bit STIMER cycle, so the difference can't wrap */
    uint32_t elapsed = tlk_stimer_get_tick() - tlk_mtimer_pm_context.stimer_tick;

    tlk_mtimer_set_mtime(tlk_mtimer_pm_context.mtime +
                         ((uint64_t) elapsed * UNISDK_MTIMER_CYCLES_PER_SECOND) /
                             UNISDK_STIMER_CLOCK);
    tlk_mtimer_set_mtime_compare(tlk_mtimer_pm_context.mtimecmp);
}

#if TLK_IS_ENABLED(CONFIG_TLK_PM_SUSPEND)
TLK_REGISTER_BEFORE_SUSPEND(tlk_mtimer_pm_save, TLK_INIT_LEVEL_APPLICATION, TLK_INIT_PRIORITY_LOW)
TLK_REGISTER_AFTER_SUSPEND(tlk_mtimer_pm_restore, TLK_INIT_LEVEL_SYSTEM, TLK_INIT_PRIORITY_LOW)
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_PM_RAM_RETENTION_ENABLE)
TLK_REGISTER_BEFORE_SLEEP(tlk_mtimer_pm_save, TLK_INIT_LEVEL_APPLICATION, TLK_INIT_PRIORITY_LOW)
TLK_REGISTER_AFTER_SLEEP(tlk_mtimer_pm_restore, TLK_INIT_LEVEL_SYSTEM, TLK_INIT_PRIORITY_LOW)
#endif

#endif
/* ==== PM ==== */
