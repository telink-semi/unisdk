#include "core/include/tlk_swi.h"
#include "registers/tlk_swi.h"

#if TLK_IS_ENABLED(CONFIG_TLK_CLIC)
#include "core/include/tlk_clic.h"
#else
#include "properties/tlk_swi.h"
#endif

/* ==== MACROS ==== */
#define TLK_SWI_MIE_MASK                                                                           \
    ((TLK_IS_ENABLED(CONFIG_TLK_SWI_NEST_SWI) ? TLK_FLD_MIE_MSIE : 0) |                            \
     (TLK_IS_ENABLED(CONFIG_TLK_SWI_NEST_MTIMER) ? TLK_FLD_MIE_MTIE : 0) |                         \
     (TLK_IS_ENABLED(CONFIG_TLK_SWI_NEST_PLIC) ? TLK_FLD_MIE_MEIE : 0))
/* ==== MACROS ==== */

static tlk_isr_func_t tlk_swi_callback = NULL;

/* ==== DRIVER APIs ==== */
_tlk_attribute_ram_code_sec_ void tlk_swi_interrupt_enable(void)
{
#if TLK_IS_ENABLED(CONFIG_TLK_CLIC)
    tlk_clic_interrupt_enable(UNISDK_CLIC_IRQ_NUM_SWI);
#else
    /* Enable interrupts in PLIC SW */
    tlk_swi_reg.irq_en |= TLK_BIT(UNISDK_SWI_IRQ_NUM);

    /* Enable PLIC SW interrupt source */
    tlk_set_csr(NDS_MIE, TLK_FLD_MIE_MSIE);
#endif
}

_tlk_attribute_ram_code_sec_ void tlk_swi_interrupt_disable(void)
{
#if TLK_IS_ENABLED(CONFIG_TLK_CLIC)
    tlk_clic_interrupt_disable(UNISDK_CLIC_IRQ_NUM_SWI);
#else
    /* Disable interrupts in PLIC SW */
    tlk_swi_reg.irq_en &= (~TLK_BIT(UNISDK_SWI_IRQ_NUM));

    /* Disable PLIC SW interrupt source */
    tlk_clear_csr(NDS_MIE, TLK_FLD_MIE_MSIE);
#endif
}

_tlk_attribute_ram_code_sec_ void tlk_swi_set_pending(void)
{
#if TLK_IS_ENABLED(CONFIG_TLK_CLIC)
    tlk_swi_reg.msip = 1;
#else
    tlk_swi_reg.irq_pending = TLK_BIT(UNISDK_SWI_IRQ_NUM);
#endif
}

_tlk_attribute_ram_code_sec_ void tlk_swi_register_callback(tlk_isr_func_t cb)
{
    tlk_swi_callback = cb;
}
/* ==== DRIVER APIs ==== */

/* ==== IRQ HELPERS ==== */
#if TLK_IS_ENABLED(CONFIG_TLK_CLIC)

_tlk_attribute_ram_code_sec_ void tlk_swi_handle(void)
{
    /* msip is the level of the source: clear it first, so a request from the callback isn't lost */
    tlk_swi_reg.msip = 0;

    /* call the handler */
    if (tlk_swi_callback)
        tlk_swi_callback();
}

/* The CLIC source of msip, its vector entry or the CLIC dispatch of tlk_trap_entry() */
TLK_CLIC_ISR_REGISTER(tlk_swi_handle, UNISDK_CLIC_IRQ_NUM_SWI)

#else

_tlk_attribute_ram_code_sec_ void tlk_swi_handle(void)
{
#if TLK_IS_ENABLED(CONFIG_TLK_SWI_USE_NEST)
    /* save CSRs to stack */
    tlk_core_save_nested_context();
    /* send the claim message to PLIC SW, it clears the pending bit */
    (void) tlk_swi_reg.irq_claim_compl;
    /* set global interupts */
    tlk_write_csr(NDS_MIE, TLK_SWI_MIE_MASK & tlk_read_csr(NDS_MIE));
    /* enable global interupts */
    tlk_set_csr(NDS_MSTATUS, TLK_FLD_MSTATUS_MIE);

    /* call the handler */
    if (tlk_swi_callback)
        tlk_swi_callback();

    /* send the complete message to PLIC SW, it allows the next request */
    tlk_swi_reg.irq_claim_compl = UNISDK_SWI_IRQ_NUM;
    /* disable global interrupts before critical section */
    tlk_clear_csr(NDS_MSTATUS, TLK_FLD_MSTATUS_MIE);
    /* restore CSRs */
    tlk_core_restore_nested_context();
#else
    /* claim (clears the pending bit), handler, complete (allows the next request) */
    (void) tlk_swi_reg.irq_claim_compl;
    if (tlk_swi_callback)
        tlk_swi_callback();
    tlk_swi_reg.irq_claim_compl = UNISDK_SWI_IRQ_NUM;
#endif
}

#endif
/* ==== IRQ HELPERS ==== */
