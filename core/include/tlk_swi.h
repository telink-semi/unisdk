#ifndef TLK_INCLUDE_DRIVERS_SWI_H_
#define TLK_INCLUDE_DRIVERS_SWI_H_

#if TLK_IS_DISABLED(CONFIG_TLK_SWI)
#warning SWI driver is disabled in Kconfig, but its header is being used; note that its implementation will not be linked until you enable it in Kconfig.
#endif

#include "core/include/tlk_core.h"

/**
 * @brief    This function serves to enable software interrupt.
 * @return   None.
 */
void tlk_swi_interrupt_enable(void);

/**
 * @brief    This function serves to disable software interrupt.
 * @return   None.
 */
void tlk_swi_interrupt_disable(void);

/**
 * @brief    This function serves to set software interrupt pending, it triggers a software
 *           interrupt.
 * @return   None.
 */
void tlk_swi_set_pending(void);

/**
 * @brief       This function servers to set software IRQ fire callback.
 * @param[in]   cb - the callback fires in case of software IRQ.
 * @return      none.
 */
void tlk_swi_register_callback(tlk_isr_func_t cb);

#endif
