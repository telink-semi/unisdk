/********************************************************************************************************
 * @file    main.c
 *
 * @brief   This is the source file for Telink RISC-V MCU
 *
 * @author  Driver Group
 * @date    2019
 *
 * @par     Copyright (c) 2019, Telink Semiconductor (Shanghai) Co., Ltd. ("TELINK")
 *
 *          Licensed under the Apache License, Version 2.0 (the "License");
 *          you may not use this file except in compliance with the License.
 *          You may obtain a copy of the License at
 *
 *              http://www.apache.org/licenses/LICENSE-2.0
 *
 *          Unless required by applicable law or agreed to in writing, software
 *          distributed under the License is distributed on an "AS IS" BASIS,
 *          WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *          See the License for the specific language governing permissions and
 *          limitations under the License.
 *
 *******************************************************************************************************/
#include "common/include/tlk_utils.h"
#include "core/include/tlk_core.h"
#include "core/include/tlk_uart.h"
#include <stdarg.h>
#include <stdio.h>

#if TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_SLEEP)
#include "api/include/tlk_sleep.h"
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_PREVENT)
#include "core/include/tlk_pm.h"
#endif

#define UART_DEV (&tlk_uart0)

#if TLK_IS_ENABLED(CONFIG_TLK_UART0_AUTO_CONFIG)
#define UART_BAUDRATE CONFIG_TLK_UART0_AC_BAUDRATE
#else
#define UART_BAUDRATE 250000
#endif

#define UART_TX_TIMEOUT_US TLK_SEC_TO_US(1)
#define UART_RX_TIMEOUT_US TLK_SEC_TO_US(10)

#define UART_TX_BUFFER_SIZE 128
#define UART_RX_BUFFER_SIZE CONFIG_TLK_UART_DEMO_RX_BUFFER_SIZE

#define UART_DEMO_SLEEP_MS   TLK_SEC_TO_MS(2)
#define UART_DEMO_PREVENT_MS 10

/* ==== VARIABLES ==== */
#if TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_TX_BLOCKING)
#define UART_TX_MODE_NAME "Blocking"
#elif TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_TX_IRQ)
#define UART_TX_MODE_NAME  "Interrupt"
#define UART_TX_ASYNC_MODE TLK_UART_MODE_IRQ
#elif TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_TX_DMA)
#define UART_TX_MODE_NAME  "DMA"
#define UART_TX_ASYNC_MODE TLK_UART_MODE_DMA
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_RX_BLOCKING)
#define UART_RX_MODE_NAME "Blocking"
#elif TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_RX_IRQ)
#define UART_RX_MODE_NAME  "Interrupt"
#define UART_RX_ASYNC_MODE TLK_UART_MODE_IRQ
#elif TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_RX_DMA)
#define UART_RX_MODE_NAME  "DMA"
#define UART_RX_ASYNC_MODE TLK_UART_MODE_DMA
#elif TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_RX_DMA_TAIL)
#define UART_RX_MODE_NAME  "DMA with tail"
#define UART_RX_ASYNC_MODE TLK_UART_MODE_DMA_TAIL
#endif

static uint8_t uart_tx_buffer[UART_TX_BUFFER_SIZE] __attribute__((aligned(4)));
static uint8_t uart_rx_buffer[UART_RX_BUFFER_SIZE] __attribute__((aligned(4)));

#if TLK_IS_DISABLED(CONFIG_TLK_UART_DEMO_TX_BLOCKING)
static volatile bool uart_is_tx_done = false;
#endif

#if TLK_IS_DISABLED(CONFIG_TLK_UART_DEMO_RX_BLOCKING)
static volatile bool                 uart_is_rx_done = false;
static volatile enum tlk_uart_status uart_rx_status  = TLK_UART_OK;
static volatile uint32_t             uart_rx_count   = 0;
#endif
/* ==== VARIABLES ==== */

/* ==== ISR HELPERS ==== */
#if TLK_IS_DISABLED(CONFIG_TLK_UART_DEMO_TX_BLOCKING)
static void uart_tx_handler(struct tlk_uart_xfer_status tx_status)
{
    (void) tx_status;
    uart_is_tx_done = true;
}
#endif

#if TLK_IS_DISABLED(CONFIG_TLK_UART_DEMO_RX_BLOCKING)
static void uart_rx_handler(struct tlk_uart_xfer_status rx_status)
{
    uart_rx_status  = rx_status.status;
    uart_rx_count   = rx_status.count;
    uart_is_rx_done = true;
}
#endif
/* ==== ISR HELPERS ==== */

/* ==== TX HELPERS ==== */
static const char* uart_status_to_string(enum tlk_uart_status status)
{
    switch (status)
    {
    case TLK_UART_OK:
        return "OK";
    case TLK_UART_TX_INCOMPLETE:
        return "TX_INCOMPLETE";
    case TLK_UART_TIMEOUT:
        return "TIMEOUT";
    case TLK_UART_INVALID_MODE:
        return "INVALID_MODE";
    case TLK_UART_INVALID_ARG:
        return "INVALID_ARG";
    case TLK_UART_BUSY:
        return "BUSY";
    case TLK_UART_RX_OVERFLOW:
        return "RX_OVERFLOW";
    case TLK_UART_ERROR:
        return "ERROR";
    default:
        return "UNKNOWN";
    }
}

static enum tlk_uart_status uart_write(const uint8_t* data, uint32_t size)
{
#if TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_TX_BLOCKING)
    return tlk_uart_tx(UART_DEV, data, size, UART_TX_TIMEOUT_US).status;
#else
    uart_is_tx_done = false;

    enum tlk_uart_status status = tlk_uart_tx_async(UART_DEV, data, size, uart_tx_handler);

    if (status != TLK_UART_OK)
    {
        return status;
    }

    while (!uart_is_tx_done)
    {
    }

    return TLK_UART_OK;
#endif
}

// Enables printf-style compile-time checks: arg 1 = format string, args from 2 = variadic
__attribute__((format(printf, 1, 2))) static void uart_print(const char* format, ...)
{
    va_list args;

    va_start(args, format);
    int length = vsnprintf((char*) uart_tx_buffer, sizeof(uart_tx_buffer), format, args);
    va_end(args);

    if (length > 0)
    {
        uart_write(uart_tx_buffer, TLK_MIN((uint32_t) length, sizeof(uart_tx_buffer) - 1));
    }
}

static void uart_print_intro(void)
{
    uart_print("\n==== UART demo ====\n");
    uart_print("UART:         0\n");
    uart_print("Baudrate:     %lu\n", (unsigned long) UART_BAUDRATE);
    uart_print("TX mode:      %s\n", UART_TX_MODE_NAME);
    uart_print("RX mode:      %s\n", UART_RX_MODE_NAME);
    uart_print("RX buffer:    %d bytes\n", UART_RX_BUFFER_SIZE);
#if TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_RX_BLOCKING)
    uart_print("RX timeout:   %lu ms\n", (unsigned long) TLK_US_TO_MS(UART_RX_TIMEOUT_US));
#endif
    uart_print("Sleep demo:   %s\n", TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_SLEEP) ? "on" : "off");
    uart_print("Prevent demo: %s\n\n", TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_PREVENT) ? "on" : "off");
}

static void uart_print_rx_result(struct tlk_uart_xfer_status rx_status)
{
    uart_print("Received:     %lu bytes\n", (unsigned long) rx_status.count);
    uart_print("Status:       %s\n", uart_status_to_string(rx_status.status));

    if (rx_status.count > 0)
    {
        uart_print("Message:      ");
        uart_write(uart_rx_buffer, rx_status.count);
        uart_print("\n");
    }

    uart_print("\n");
}
/* ==== TX HELPERS ==== */

/* ==== DEMO HELPERS ==== */
#if TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_SLEEP)
static void uart_demo_sleep(void)
{
    uart_print("Sleeping for %lu ms\n", (unsigned long) UART_DEMO_SLEEP_MS);
    tlk_api_sleep(UART_DEMO_SLEEP_MS);
    uart_print("Woke up\n\n");
}
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_PREVENT)
static void uart_demo_prevent(void)
{
    enum tlk_pm_sleep_status sleep_status =
        TLK_PM_SLEEP_MS(TLK_PM_SLEEP_MODE_SUSPEND, UART_DEMO_PREVENT_MS);

    uart_print("Sleep during reception: %s\n",
               (sleep_status == TLK_PM_SLEEP_DENIED) ? "denied" : "not denied");
}
#endif
/* ==== DEMO HELPERS ==== */

/* ==== RX HELPERS ==== */
static struct tlk_uart_xfer_status uart_receive(void)
{
#if TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_RX_BLOCKING)
    return tlk_uart_rx(UART_DEV, uart_rx_buffer, sizeof(uart_rx_buffer), UART_RX_TIMEOUT_US);
#else
    uart_is_rx_done = false;

    enum tlk_uart_status status =
        tlk_uart_rx_async(UART_DEV, uart_rx_buffer, sizeof(uart_rx_buffer), uart_rx_handler);

    if (status != TLK_UART_OK)
    {
        return (struct tlk_uart_xfer_status){.status = status, .count = 0};
    }

#if TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_PREVENT)
    uart_demo_prevent();
#endif

    while (!uart_is_rx_done)
    {
    }

    return (struct tlk_uart_xfer_status){.status = uart_rx_status, .count = uart_rx_count};
#endif
}
/* ==== RX HELPERS ==== */

int main(void)
{
    tlk_core_interrupt_enable();

#if TLK_IS_DISABLED(CONFIG_TLK_UART0_AUTO_CONFIG)
    struct tlk_uart_config config = {
        .baudrate       = UART_BAUDRATE,
        .parity         = TLK_UART_PARITY_NONE,
        .stop_bit       = TLK_UART_STOP_BIT_ONE,
        .rx_timeout_mul = TLK_UART_RX_TIMEOUT_MUL_2,
    };
    const struct tlk_gpio_port_pin tx_port_pin = {.port = TLK_GPIO_PORT_C, .pin = TLK_GPIO_PIN_4};
    const struct tlk_gpio_port_pin rx_port_pin = {.port = TLK_GPIO_PORT_C, .pin = TLK_GPIO_PIN_5};

    tlk_uart_configure(UART_DEV, &config);
    tlk_uart_tx_configure(UART_DEV, tx_port_pin);
    tlk_uart_rx_configure(UART_DEV, rx_port_pin);
#endif

#if TLK_IS_DISABLED(CONFIG_TLK_UART_DEMO_TX_BLOCKING)
    tlk_uart_tx_async_set_mode(UART_DEV, UART_TX_ASYNC_MODE);
#endif

#if TLK_IS_DISABLED(CONFIG_TLK_UART_DEMO_RX_BLOCKING)
    tlk_uart_rx_async_set_mode(UART_DEV, UART_RX_ASYNC_MODE);
#endif

    uart_print_intro();

    while (1)
    {
#if TLK_IS_ENABLED(CONFIG_TLK_UART_DEMO_SLEEP)
        uart_demo_sleep();
#endif

        uart_print("Waiting for data...\n");
        uart_print_rx_result(uart_receive());
    }
}
