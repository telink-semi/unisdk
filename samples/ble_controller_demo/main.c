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
#include <string.h>

#include "common/include/tlk_utils.h"
#include "core/include/tlk_core.h"
#include "core/include/tlk_gpio.h"
#include "core/include/tlk_sys.h"
#include "core/include/tlk_uart.h"
#include "tlk_ble_controller_hci.h"
#include "tlk_ble_controller_initial.h"

#define UART_DEV        (&tlk_uart1)
#define UART_TIMEOUT    TLK_SEC_TO_US(5)
#define HCI_BUFFER_SIZE 256

uint8_t                  hci_rx_buffer[HCI_BUFFER_SIZE];
uint8_t                  hci_tx_buffer[HCI_BUFFER_SIZE];
static volatile bool     rx_done  = false;
static volatile uint32_t rx_count = 0;

static void rx_handler(struct tlk_uart_xfer_status rx_status)
{
    // On error the received data is dropped
    rx_count = (rx_status.status == TLK_UART_ERROR) ? 0 : rx_status.count;
    rx_done  = true;
}

static void uart_send_bytes(struct tlk_uart_device* dev, const uint8_t* data, uint32_t len,
                            uint32_t timeout_us)
{
    // tlk_uart_tx stops with TLK_UART_TX_INCOMPLETE if the TX FIFO got empty, so send the rest
    while (len)
    {
        struct tlk_uart_xfer_status tx_status = tlk_uart_tx(dev, data, len, timeout_us);

        if (tx_status.status != TLK_UART_TX_INCOMPLETE)
        {
            break;
        }

        data += tx_status.count;
        len -= tx_status.count;
    }
}

static int app_ble_controller_hci_send_data(uint32_t h, uint8_t* para, uint32_t n)
{
    (void) h;
    if (n != 0)
    {
        // Send HCI event to UART
        uart_send_bytes(UART_DEV, para, n, UART_TIMEOUT);
    }

    return 0;
}

int main(void)
{
    struct tlk_uart_config config = {
        .baudrate       = 115200,
        .parity         = TLK_UART_PARITY_NONE,
        .stop_bit       = TLK_UART_STOP_BIT_ONE,
        .rx_timeout_mul = TLK_UART_RX_TIMEOUT_MUL_1,
    };
    const struct tlk_gpio_port_pin tx_port_pin = {.port = TLK_GPIO_PORT_B, .pin = TLK_GPIO_PIN_3};
    const struct tlk_gpio_port_pin rx_port_pin = {.port = TLK_GPIO_PORT_B, .pin = TLK_GPIO_PIN_2};

    tlk_uart_configure(UART_DEV, &config);
    tlk_uart_tx_configure(UART_DEV, tx_port_pin);
    tlk_uart_rx_configure(UART_DEV, rx_port_pin);
    tlk_uart_rx_async_set_mode(UART_DEV, TLK_UART_MODE_IRQ);

    // Initialize BLE controller
    tlk_ble_controller_initial();
    tlk_ble_controller_hci_registerEventHandler(app_ble_controller_hci_send_data);

    tlk_core_interrupt_enable();

    // Receive HCI command from UART
    tlk_uart_rx_async(UART_DEV, hci_rx_buffer, HCI_BUFFER_SIZE, rx_handler);

    // Main loop
    while (1)
    {
        if (rx_done)
        {
            rx_done = false;

            if (rx_count > 0)
            {
                tlk_ble_controller_hci_handler(hci_rx_buffer, rx_count);
            }

            tlk_uart_rx_async(UART_DEV, hci_rx_buffer, HCI_BUFFER_SIZE, rx_handler);
        }
    }

    return 0;
}
