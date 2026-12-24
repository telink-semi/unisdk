#include "core/include/tlk_clic.h"
#include "common/include/tlk_init.h"
#include "registers/tlk_clic.h"

/* ==== DRIVER APIs ==== */
_tlk_attribute_ram_code_sec_ void tlk_clic_interrupt_enable(uint32_t src)
{
    tlk_clic_reg.src[src].ie = 1;
}

_tlk_attribute_ram_code_sec_ void tlk_clic_interrupt_disable(uint32_t src)
{
    tlk_clic_reg.src[src].ie = 0;
}

_tlk_attribute_ram_code_sec_ void tlk_clic_set_priority(uint32_t                   src,
                                                        enum tlk_clic_irq_priority priority)
{
    tlk_clic_reg.src[src].ctl_bit.level = priority;
}

_tlk_attribute_ram_code_sec_ void tlk_clic_set_threshold(enum tlk_clic_irq_priority threshold)
{
    tlk_clic_reg.mth_bit.level = threshold;
}

_tlk_attribute_ram_code_sec_ void tlk_clic_set_pending(uint32_t src)
{
    tlk_clic_reg.src[src].ip = 1;
}
/* ==== DRIVER APIs ==== */

/* ==== IRQ HELPERS ==== */
#if TLK_IS_DISABLED(CONFIG_TLK_CLIC_VECTOR_MODE)

extern tlk_isr_func_t __tlk_vectors[UNISDK_CLIC_IRQ_COUNT];

_tlk_attribute_ram_code_sec_ void tlk_clic_handle(uint32_t src)
{
    /* hardware clears an edge-triggered pending bit only in vector mode */
    tlk_clic_reg.src[src].ip = 0;
    /* call the handler */
    __tlk_vectors[src]();
}

#endif
/* ==== IRQ HELPERS ==== */

/* ==== INIT ==== */
static void tlk_clic_init(void)
{
    /* the level is ctl[7:6], the mode bits are not used (machine mode only) */
    tlk_clic_reg.cfg_bit.nvbits = TLK_IS_ENABLED(CONFIG_TLK_CLIC_VECTOR_MODE);
    tlk_clic_reg.cfg_bit.nlbits = 2;
    tlk_clic_reg.cfg_bit.nmbits = 0;

    /* threshold 0: the lower bits are 1 as in ctl, so level 0 never interrupts */
    tlk_clic_reg.mth = 0x3f;

    for (uint32_t src = 0; src < UNISDK_CLIC_IRQ_COUNT; src++)
    {
        tlk_clic_reg.src[src].attr_bit.shv = TLK_IS_ENABLED(CONFIG_TLK_CLIC_VECTOR_MODE);
        tlk_clic_set_priority(src, TLK_CLIC_IRQ_PRI_LEV1);
    }
}

/* Before the drivers enable their sources */
TLK_REGISTER_PRE_INIT(tlk_clic_init, TLK_INIT_LEVEL_SYSTEM, TLK_INIT_PRIORITY_HIGH);
/* ==== INIT ==== */

/* ==== PM ==== */
#if TLK_IS_ENABLED(CONFIG_TLK_PM)

/* The CLIC loses its setup when its core is powered down for a sleep (TL322X N22: the D25's
 * sleeps power its domain down, packages/TL322X/drivers/tlk_pm.c): kept here meanwhile. */
static struct
{
    uint8_t cfg;
    uint8_t mth;
    uint8_t ie[UNISDK_CLIC_IRQ_COUNT];
    uint8_t attr[UNISDK_CLIC_IRQ_COUNT];
    uint8_t ctl[UNISDK_CLIC_IRQ_COUNT];
} tlk_clic_pm_context;

_tlk_attribute_ram_code_sec_noinline_ static void tlk_clic_pm_save(void)
{
    tlk_clic_pm_context.cfg = tlk_clic_reg.cfg;
    tlk_clic_pm_context.mth = tlk_clic_reg.mth;

    for (uint32_t src = 0; src < UNISDK_CLIC_IRQ_COUNT; src++)
    {
        tlk_clic_pm_context.ie[src]   = tlk_clic_reg.src[src].ie;
        tlk_clic_pm_context.attr[src] = tlk_clic_reg.src[src].attr;
        tlk_clic_pm_context.ctl[src]  = tlk_clic_reg.src[src].ctl;
    }
}

_tlk_attribute_ram_code_sec_noinline_ static void tlk_clic_pm_restore(void)
{
    tlk_clic_reg.cfg = tlk_clic_pm_context.cfg;
    tlk_clic_reg.mth = tlk_clic_pm_context.mth;

    /* Attributes and levels first, the enables last. */
    for (uint32_t src = 0; src < UNISDK_CLIC_IRQ_COUNT; src++)
    {
        tlk_clic_reg.src[src].attr = tlk_clic_pm_context.attr[src];
        tlk_clic_reg.src[src].ctl  = tlk_clic_pm_context.ctl[src];
    }
    for (uint32_t src = 0; src < UNISDK_CLIC_IRQ_COUNT; src++)
    {
        tlk_clic_reg.src[src].ie = tlk_clic_pm_context.ie[src];
    }
}

TLK_REGISTER_BEFORE_SLEEP(tlk_clic_pm_save, TLK_INIT_LEVEL_SYSTEM, TLK_INIT_PRIORITY_HIGH)
/* First of the restore hooks: the drivers' ones may enable their sources again. */
TLK_REGISTER_AFTER_SLEEP(tlk_clic_pm_restore, TLK_INIT_LEVEL_SYSTEM, TLK_INIT_PRIORITY_HIGH)

#endif
/* ==== PM ==== */
