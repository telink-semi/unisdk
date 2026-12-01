#include "api/include/tlk_time.h"
#include "common/include/tlk_utils.h"
#include "core/include/tlk_core.h"
#include "core/include/tlk_gpio.h"
#include "core/include/tlk_uart.h"
#include "tlk_mcuboot.h"
#include "tlk_mcuboot_recovery.h"

#include <stdbool.h>
#include <stdint.h>

#define RECOVERY_UART_TX_PORT TLK_GPIO_PORT_C
#define RECOVERY_UART_TX_PIN  TLK_GPIO_PIN_4
#define RECOVERY_UART_RX_PORT TLK_GPIO_PORT_C
#define RECOVERY_UART_RX_PIN  TLK_GPIO_PIN_5

#define DFU_BUTTON_DEBOUNCE_MS 30

// UART device by its number (CONFIG_TLK_MCUBOOT_SERIAL_UART)
#define RECOVERY_UART_DEVICE(num)  _RECOVERY_UART_DEVICE(num)
#define _RECOVERY_UART_DEVICE(num) (&tlk_uart##num)

#if TLK_IS_ENABLED(CONFIG_TLK_MCUBOOT_SERIAL_TRANSPORT_UART) ||                                    \
    TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_INTERFACE_UART)
static void configure_uart(struct tlk_uart_device* dev, uint32_t baudrate,
                           enum tlk_uart_rx_timeout_mul rx_timeout_mul)
{
    struct tlk_uart_config config = {
        .baudrate       = baudrate,
        .parity         = TLK_UART_PARITY_NONE,
        .stop_bit       = TLK_UART_STOP_BIT_ONE,
        .rx_timeout_mul = rx_timeout_mul,
    };

    tlk_uart_configure(dev, &config);

#if TLK_IS_ENABLED(CONFIG_TLK_UART_USE_TX)
    const struct tlk_gpio_port_pin tx_port_pin = {.port = RECOVERY_UART_TX_PORT,
                                                  .pin  = RECOVERY_UART_TX_PIN};
    tlk_uart_tx_configure(dev, tx_port_pin);
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_USE_RX)
    const struct tlk_gpio_port_pin rx_port_pin = {.port = RECOVERY_UART_RX_PORT,
                                                  .pin  = RECOVERY_UART_RX_PIN};
    tlk_uart_rx_configure(dev, rx_port_pin);
#endif
}
#endif

bool tlk_mcuboot_recovery_requested(void)
{
    if (tlk_mcuboot_recovery_mailbox_pending())
    {
        return true;
    }

    tlk_gpio_configure(PINMUX_KEY_2_PORT, PINMUX_KEY_2_PIN, TLK_GPIO_OUTPUT);
    tlk_gpio_pin_write(PINMUX_KEY_2_PORT, PINMUX_KEY_2_PIN, 1);

    tlk_gpio_configure(PINMUX_KEY_0_PORT, PINMUX_KEY_0_PIN, TLK_GPIO_INPUT_PULL_DOWN);

    tlk_api_time_delay(TLK_MS_TO_US(1));

    if (!tlk_gpio_pin_read(PINMUX_KEY_0_PORT, PINMUX_KEY_0_PIN))
    {
        return false;
    }

    tlk_api_time_delay(TLK_MS_TO_US(DFU_BUTTON_DEBOUNCE_MS));

    return tlk_gpio_pin_read(PINMUX_KEY_0_PORT, PINMUX_KEY_0_PIN) != 0;
}

void tlk_mcuboot_prepare_recovery(void)
{
    tlk_gpio_configure(PINMUX_LED_1_PORT, PINMUX_LED_1_PIN, TLK_GPIO_OUTPUT);
    tlk_gpio_pin_write(PINMUX_LED_1_PORT, PINMUX_LED_1_PIN, 1);

#if TLK_IS_ENABLED(CONFIG_TLK_MCUBOOT_SERIAL_TRANSPORT_UART)
    configure_uart(
        RECOVERY_UART_DEVICE(CONFIG_TLK_MCUBOOT_SERIAL_UART), 115200, TLK_UART_RX_TIMEOUT_MUL_4);
#endif
}

int main(void)
{
    tlk_core_interrupt_enable();

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_INTERFACE_UART)
    configure_uart(&tlk_uart0, CONFIG_TLK_UART0_AC_BAUDRATE, TLK_UART_RX_TIMEOUT_MUL_2);
#endif

    tlk_mcuboot_run();

    while (1)
    {
    }
}
