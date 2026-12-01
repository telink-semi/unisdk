#ifndef TLK_DEBUG_GPIO_H_
#define TLK_DEBUG_GPIO_H_

#include "common/include/tlk_config_macro.h"

#include <stdbool.h>
#include <stdint.h>

#if TLK_IS_DISABLED(CONFIG_TLK_DEBUG_GPIO)
#warning "Debug GPIO is disabled. Enable CONFIG_TLK_DEBUG_GPIO to use this API."
#endif

/**
 * Number of debug GPIO slots, one per DEBUG_GPIO_<index> pinmux alias.
 * Indices remain fixed even when some aliases are not assigned.
 * Calls with an unassigned or out-of-range index are ignored.
 */
#define TLK_DEBUG_GPIO_COUNT 4

/**
 * @brief       Write a value to the debug GPIO.
 * @param[in]   idx   - debug GPIO index.
 * @param[in]   value - true to drive high, false to drive low.
 * @return      None.
 */
void tlk_debug_gpio_write(uint8_t idx, bool value);

/**
 * @brief       Toggle the debug GPIO.
 * @param[in]   idx - debug GPIO index.
 * @return      None.
 */
void tlk_debug_gpio_toggle(uint8_t idx);

/**
 * @brief       Drive the debug GPIO high.
 * @param[in]   idx - debug GPIO index.
 * @return      None.
 */
static inline void tlk_debug_gpio_set(uint8_t idx)
{
    tlk_debug_gpio_write(idx, true);
}

/**
 * @brief       Drive the debug GPIO low.
 * @param[in]   idx - debug GPIO index.
 * @return      None.
 */
static inline void tlk_debug_gpio_clear(uint8_t idx)
{
    tlk_debug_gpio_write(idx, false);
}

#endif
