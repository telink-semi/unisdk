#include "system/debug/gpio/tlk_debug_gpio.h"
#include "core/include/tlk_gpio.h"

#define TLK_DEBUG_GPIO_ENTRY(num)                                                                  \
    TLK_IF_ENABLED_ELSE(PINMUX_DEBUG_GPIO_##num,                                                   \
                        ({PINMUX_DEBUG_GPIO_##num##_PORT, PINMUX_DEBUG_GPIO_##num##_PIN}),         \
                        ({0, 0})),

static const struct tlk_gpio_port_pin tlk_debug_gpios[TLK_DEBUG_GPIO_COUNT] = {
    TLK_FOR_CALL(TLK_DEBUG_GPIO_COUNT, TLK_DEBUG_GPIO_ENTRY)};

void tlk_debug_gpio_write(uint8_t idx, bool value)
{
    if (idx < TLK_DEBUG_GPIO_COUNT && tlk_debug_gpios[idx].pin != TLK_GPIO_PIN_NONE)
    {
        tlk_gpio_pin_write(tlk_debug_gpios[idx].port, tlk_debug_gpios[idx].pin, value);
    }
}

void tlk_debug_gpio_toggle(uint8_t idx)
{
    if (idx < TLK_DEBUG_GPIO_COUNT && tlk_debug_gpios[idx].pin != TLK_GPIO_PIN_NONE)
    {
        tlk_gpio_pin_toggle(tlk_debug_gpios[idx].port, tlk_debug_gpios[idx].pin);
    }
}
