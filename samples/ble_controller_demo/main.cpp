#include "core/cpp_wrappers/tlk_uart.hpp"

#ifdef __cplusplus
extern "C"
{
#endif
#include "common/include/tlk_utils.h"
#include "core/include/tlk_core.h"
#include "core/include/tlk_gpio.h"
#include "core/include/tlk_sys.h"
#include "tlk_ble_controller_hci.h"
#include "tlk_ble_controller_initial.h"
#include <string.h>
#ifdef __cplusplus
}
#endif

#define UART_DEV        (&tlk_uart1)
#define UART_TIMEOUT    TLK_SEC_TO_US(5)
#define HCI_BUFFER_SIZE 256

UARTDriver uart(UART_DEV);

uint8_t                  hci_rx_buffer[HCI_BUFFER_SIZE];
uint8_t                  hci_tx_buffer[HCI_BUFFER_SIZE];
static volatile bool     rx_done  = false;
static volatile uint32_t rx_count = 0;

static void rx_handler(tlk_uart_xfer_status rx_status)
{
    // On error the received data is dropped
    rx_count = (rx_status.status == TLK_UART_ERROR) ? 0 : rx_status.count;
    rx_done  = true;
}

static void uart_send_bytes(const uint8_t* data, uint32_t len, uint32_t timeout_us)
{
    // tx stops with TLK_UART_TX_INCOMPLETE if the TX FIFO got empty, so send the rest
    while (len)
    {
        tlk_uart_xfer_status tx_status = uart.tx(data, len, timeout_us);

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
        uart_send_bytes(para, n, UART_TIMEOUT);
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

    uart.configure(&config);
    uart.txConfigure({.port = TLK_GPIO_PORT_B, .pin = TLK_GPIO_PIN_3});
    uart.rxConfigure({.port = TLK_GPIO_PORT_B, .pin = TLK_GPIO_PIN_2});
    uart.rxAsyncSetMode(TLK_UART_MODE_IRQ);

    // Initialize BLE controller
    tlk_ble_controller_initial();
    tlk_ble_controller_hci_registerEventHandler(app_ble_controller_hci_send_data);

    tlk_core_interrupt_enable();

    // Receive HCI command from UART
    uart.rxAsync(hci_rx_buffer, HCI_BUFFER_SIZE, rx_handler);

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

            uart.rxAsync(hci_rx_buffer, HCI_BUFFER_SIZE, rx_handler);
        }
    }

    return 0;
}
