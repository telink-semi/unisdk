#ifndef TLK_API_LED_H_
#define TLK_API_LED_H_

#if TLK_IS_DISABLED(CONFIG_TLK_API_LED)
#warning LED API is disabled in Kconfig, but its header is being used; note that its implementation will not be linked until you enable it in Kconfig.
#endif

/**
 * @brief Get the number of LEDs assigned in pinmux.
 *
 * LED indices remain fixed even when some LEDs are not assigned.
 *
 * @return Number of assigned LEDs.
 */
uint8_t tlk_api_led_count(void);

/**
 * @brief Turn the LED on or off.
 *
 * @param led LED index.
 * @param on  LED state.
 *
 * @return None.
 */
void tlk_api_led_set(uint8_t led, bool on);

/**
 * @brief Turn the LED on.
 *
 * @param led LED index.
 *
 * @return None.
 */
void tlk_api_led_on(uint8_t led);

/**
 * @brief Turn the LED off.
 *
 * @param led LED index.
 *
 * @return None.
 */
void tlk_api_led_off(uint8_t led);

/**
 * @brief Toggle the LED.
 *
 * @param led LED index.
 *
 * @return None.
 */
void tlk_api_led_toggle(uint8_t led);

#endif
