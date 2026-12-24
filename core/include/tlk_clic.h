#ifndef TLK_INCLUDE_DRIVERS_CLIC_H_
#define TLK_INCLUDE_DRIVERS_CLIC_H_

#if TLK_IS_DISABLED(CONFIG_TLK_CLIC)
#warning CLIC driver is disabled in Kconfig, but its header is being used; note that its implementation will not be linked until you enable it in Kconfig.
#endif

#include "core/include/tlk_core.h"
#include "properties/tlk_clic.h"

enum tlk_clic_irq_priority
{
    TLK_CLIC_IRQ_PRI_LEV0, /* 0 indicates that no interrupt is generated. */
    TLK_CLIC_IRQ_PRI_LEV1,
    TLK_CLIC_IRQ_PRI_LEV2,
    TLK_CLIC_IRQ_PRI_LEV3,
};

/**
 * @brief Enables a specific interrupt source.
 *
 * @param src The interrupt source ID to be enabled.
 *
 * @return None.
 */
void tlk_clic_interrupt_enable(uint32_t src);

/**
 * @brief Disables a specific interrupt source.
 *
 * @param src The interrupt source ID to be disabled.
 *
 * @return None.
 */
void tlk_clic_interrupt_disable(uint32_t src);

/**
 * @brief Sets the priority level for a specific interrupt source.
 *
 * Higher numbers indicate higher priority. All the sources are set to level 1 at init.
 *
 * @param src The interrupt source ID.
 * @param priority The priority level to set.
 *
 * @return None.
 */
void tlk_clic_set_priority(uint32_t src, enum tlk_clic_irq_priority priority);

/**
 * @brief Sets the global interrupt threshold.
 *
 * Only interrupts with a priority strictly higher than this threshold will be serviced.
 *
 * @param threshold The minimum priority threshold.
 *
 * @return None.
 */
void tlk_clic_set_threshold(enum tlk_clic_irq_priority threshold);

/**
 * @brief Manually sets an interrupt source as pending.
 *
 * Works only for an edge-triggered source: the pending bit of a level-triggered one follows its
 * line.
 *
 * @param src The interrupt source ID.
 *
 * @return None.
 */
void tlk_clic_set_pending(uint32_t src);

#define TLK_CLIC_ISR_ENTRY_NAME(irq_num) entry_irq##irq_num
#define TLK_CLIC_ISR_REGISTER(isr, irq_num)                                                        \
    TLK_IF_ENABLED(CONFIG_TLK_CLIC_VECTOR_MODE,                                                    \
                   (__attribute__((interrupt("machine"), aligned(4)))))                            \
    _tlk_attribute_ram_code_sec_noinline_ void TLK_CLIC_ISR_ENTRY_NAME(irq_num)(void)              \
    {                                                                                              \
        isr();                                                                                     \
    }

#endif
