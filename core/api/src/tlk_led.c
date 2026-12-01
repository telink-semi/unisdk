#include "core/api/include/tlk_led.h"
#include "core/include/tlk_gpio.h"

#define TLK_LED_ENTRY(num)                                                                         \
    TLK_IF_ENABLED_ELSE(                                                                           \
        PINMUX_LED_##num, ({PINMUX_LED_##num##_PORT, PINMUX_LED_##num##_PIN}), ({0, 0})),

static const struct tlk_gpio_port_pin tlk_leds[] = {TLK_FOR_CALL(4, TLK_LED_ENTRY)};
#define TLK_LED_NUMBER ((uint8_t) (sizeof(tlk_leds) / sizeof(tlk_leds[0])))

uint8_t tlk_api_led_count(void)
{
    uint8_t count = 0;

    for (uint8_t i = 0; i < TLK_LED_NUMBER; i++)
    {
        if (tlk_leds[i].pin != TLK_GPIO_PIN_NONE)
        {
            count++;
        }
    }

    return count;
}

void tlk_api_led_set(uint8_t led, bool on)
{
    if (led < TLK_LED_NUMBER && tlk_leds[led].pin != TLK_GPIO_PIN_NONE)
    {
        tlk_gpio_pin_write(tlk_leds[led].port, tlk_leds[led].pin, on);
    }
}

void tlk_api_led_on(uint8_t led)
{
    tlk_api_led_set(led, true);
}

void tlk_api_led_off(uint8_t led)
{
    tlk_api_led_set(led, false);
}

void tlk_api_led_toggle(uint8_t led)
{
    if (led < TLK_LED_NUMBER && tlk_leds[led].pin != TLK_GPIO_PIN_NONE)
    {
        tlk_gpio_pin_toggle(tlk_leds[led].port, tlk_leds[led].pin);
    }
}
