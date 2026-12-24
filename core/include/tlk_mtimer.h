#ifndef TLK_INCLUDE_DRIVERS_MTIMER_H_
#define TLK_INCLUDE_DRIVERS_MTIMER_H_

#if TLK_IS_DISABLED(CONFIG_TLK_MTIMER)
#warning Mtimer driver is disabled in Kconfig, but its header is being used; note that its implementation will not be linked until you enable it in Kconfig.
#endif

/**
 * @brief       This function servers to set machine timer counter value.
 * @param[in]   time - the time in mtimer ticks.
 * @return      none.
 */
void tlk_mtimer_set_mtime(uint64_t time);

/**
 * @brief       This function servers to get machine timer counter value.
 * @return      mtimer counter value.
 */
uint64_t tlk_mtimer_get_mtime(void);

/**
 * @brief       This function servers to set machine timer compare register value.
 * @param[in]   time - the compare time in mtimer ticks.
 * @return      none.
 */
void tlk_mtimer_set_mtime_compare(uint64_t time);

/**
 * @brief       This function servers to get machine timer compare register value.
 * @return      mtimer compare register value.
 */
uint64_t tlk_mtimer_get_mtime_compare(void);

#if TLK_IS_ENABLED(CONFIG_TLK_MTIMER_IRQ)

#include "core/include/tlk_core.h"

#if TLK_IS_ENABLED(CONFIG_TLK_CLIC)
#include "core/include/tlk_clic.h"
#endif

/**
 * @brief       This function servers to set machine timer IRQ fire callback.
 * @param[in]   cb - the callback fires in case of machine timer IRQ.
 * @return      none.
 */
void tlk_mtimer_irq_register_callback(tlk_isr_func_t cb);

/**
 * @brief       Enable the machine timer interrupt: mie.MTIE on a core with a PLIC, the CLIC's
 * machine timer source on a CLIC core (e.g. the TL322X N22 - mie reads 0 in CLIC mode). It fires
 *              once mtime reaches the compare value (tlk_mtimer_set_mtime_compare()). The CPU's own
 *              enable is tlk_core_interrupt_enable().
 * @return      none.
 */
static inline void tlk_mtimer_irq_enable(void)
{
#if TLK_IS_ENABLED(CONFIG_TLK_CLIC)
    tlk_clic_interrupt_enable(UNISDK_CLIC_IRQ_NUM_MTIMER);
#else
    tlk_core_mie_enable(TLK_FLD_MIE_MTIE);
#endif
}

/**
 * @brief       Disable the machine timer interrupt (see tlk_mtimer_irq_enable()).
 * @return      none.
 */
static inline void tlk_mtimer_irq_disable(void)
{
#if TLK_IS_ENABLED(CONFIG_TLK_CLIC)
    tlk_clic_interrupt_disable(UNISDK_CLIC_IRQ_NUM_MTIMER);
#else
    (void) tlk_core_mie_disable(TLK_FLD_MIE_MTIE);
#endif
}

#endif

#endif
