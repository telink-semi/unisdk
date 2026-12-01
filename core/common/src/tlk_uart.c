#include "core/include/tlk_uart.h"
#include "common/include/tlk_init.h"

/* ==== AUTO CONFIG ==== */
#define TLK_UART_DECLARE_AUTO_CONFIG(num)                                                          \
    __attribute__((used, noinline)) static void tlk_uart##num##_auto_config(void)                  \
    {                                                                                              \
        struct tlk_uart_config config = {.baudrate       = CONFIG_TLK_UART##num##_AC_BAUDRATE,     \
                                         .parity         = CONFIG_TLK_UART##num##_AC_PARITY,       \
                                         .stop_bit       = CONFIG_TLK_UART##num##_AC_STOP_BIT,     \
                                         .rx_timeout_mul = TLK_UART_RX_TIMEOUT_MUL_2};             \
        tlk_uart_configure(&tlk_uart##num, &config);                                               \
                                                                                                   \
        TLK_IF_ENABLED(CONFIG_TLK_UART_USE_TX,                                                     \
                       (tlk_uart_tx_configure(&tlk_uart##num,                                      \
                                              (struct tlk_gpio_port_pin){                          \
                                                  .port = PINMUX_UART##num##_TX_PORT,              \
                                                  .pin  = PINMUX_UART##num##_TX_PIN,               \
                                              });))                                                \
        TLK_IF_ENABLED(CONFIG_TLK_UART_USE_RX,                                                     \
                       (tlk_uart_rx_configure(&tlk_uart##num,                                      \
                                              (struct tlk_gpio_port_pin){                          \
                                                  .port = PINMUX_UART##num##_RX_PORT,              \
                                                  .pin  = PINMUX_UART##num##_RX_PIN,               \
                                              });))                                                \
                                                                                                   \
        TLK_IF_ENABLED(CONFIG_TLK_UART##num##_AC_FC_RTS,                                           \
                       (tlk_uart_rts_start(&tlk_uart##num,                                         \
                                           (struct tlk_gpio_port_pin){                             \
                                               .port = PINMUX_UART##num##_RTS_PORT,                \
                                               .pin  = PINMUX_UART##num##_RTS_PIN,                 \
                                           },                                                      \
                                           CONFIG_TLK_UART##num##_AC_FC_RTS_POLARITY);))           \
                                                                                                   \
        TLK_IF_ENABLED(CONFIG_TLK_UART##num##_AC_FC_CTS,                                           \
                       (tlk_uart_cts_start(&tlk_uart##num,                                         \
                                           (struct tlk_gpio_port_pin){                             \
                                               .port = PINMUX_UART##num##_CTS_PORT,                \
                                               .pin  = PINMUX_UART##num##_CTS_PIN,                 \
                                           },                                                      \
                                           CONFIG_TLK_UART##num##_AC_FC_CTS_POLARITY);))           \
    }                                                                                              \
    TLK_REGISTER_PRE_INIT(tlk_uart##num##_auto_config, TLK_INIT_LEVEL_DRIVER, TLK_INIT_PRIORITY_LOW)

#define TLK_UART_DECLARE_AUTO_CONFIG_IF_ENABLED(num)                                               \
    TLK_IF_ENABLED(CONFIG_TLK_UART##num##_AUTO_CONFIG, (TLK_UART_DECLARE_AUTO_CONFIG(num)))

TLK_FOR_CALL(UNISDK_UART_COUNT, TLK_UART_DECLARE_AUTO_CONFIG_IF_ENABLED)
/* ==== AUTO CONFIG ==== */
