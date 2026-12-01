#include "common/include/tlk_utils.h"
#include "core/include/tlk_core.h"
#include "core/include/tlk_uart.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define UART_DEV (&tlk_uart0)

#if TLK_IS_ENABLED(CONFIG_TLK_UART0_AUTO_CONFIG)
#define UART_BAUDRATE CONFIG_TLK_UART0_AC_BAUDRATE
#else
#define UART_BAUDRATE 250000
#endif

#define UART_TX_TIMEOUT_US TLK_SEC_TO_US(1)

#define UART_TX_BUFFER_SIZE 128
#define UART_RX_BUFFER_SIZE CONFIG_TLK_UART_RING_DEMO_BUFFER_SIZE
#define UART_RX_BUFFER_CNT  CONFIG_TLK_UART_RING_DEMO_BUFFER_COUNT
#define UART_QUEUE_SIZE     CONFIG_TLK_UART_RING_DEMO_QUEUE_SIZE

/* ==== VARIABLES ==== */
// Received message
struct uart_queue_node
{
    uint8_t  data[UART_RX_BUFFER_SIZE];
    uint32_t count;
    uint32_t index;
};

static uint8_t uart_tx_buffer[UART_TX_BUFFER_SIZE];
static uint8_t uart_rx_buffer[UART_RX_BUFFER_CNT][UART_RX_BUFFER_SIZE];

static struct tlk_uart_cycle_buffer uart_rx_buffers[UART_RX_BUFFER_CNT];

static struct uart_queue_node uart_queue[UART_QUEUE_SIZE];
static volatile uint32_t      uart_queue_head = 0; // Written by the RX handler
static volatile uint32_t      uart_queue_tail = 0; // Written by main
/* ==== VARIABLES ==== */

/* ==== QUEUE HELPERS ==== */
// If the queue is full, the message is dropped
static void uart_queue_push(const uint8_t* data, uint32_t count, uint32_t index)
{
    uint32_t next = (uart_queue_head + 1) % UART_QUEUE_SIZE;

    if (next == uart_queue_tail)
    {
        return;
    }

    memcpy(uart_queue[uart_queue_head].data, data, count);
    uart_queue[uart_queue_head].count = count;
    uart_queue[uart_queue_head].index = index;
    uart_queue_head                   = next;
}
/* ==== QUEUE HELPERS ==== */

/* ==== ISR HELPERS ==== */
static void uart_rx_handler(uint32_t buff_index, struct tlk_uart_xfer_status rx_status)
{
    uart_queue_push(uart_rx_buffer[buff_index], rx_status.count, buff_index);
}
/* ==== ISR HELPERS ==== */

/* ==== TX HELPERS ==== */
// Enables printf-style compile-time checks: arg 1 = format string, args from 2 = variadic
__attribute__((format(printf, 1, 2))) static void uart_print(const char* format, ...)
{
    va_list args;

    va_start(args, format);
    int length = vsnprintf((char*) uart_tx_buffer, sizeof(uart_tx_buffer), format, args);
    va_end(args);

    if (length > 0)
    {
        tlk_uart_tx(UART_DEV,
                    uart_tx_buffer,
                    TLK_MIN((uint32_t) length, sizeof(uart_tx_buffer) - 1),
                    UART_TX_TIMEOUT_US);
    }
}

static void uart_print_intro(void)
{
    uart_print("\n==== UART ring demo ====\n");
    uart_print("UART:         0\n");
    uart_print("Baudrate:     %lu\n", (unsigned long) UART_BAUDRATE);
    uart_print("RX buffers:   %d x %d bytes\n", UART_RX_BUFFER_CNT, UART_RX_BUFFER_SIZE);
    uart_print("Queue:        %d messages\n\n", UART_QUEUE_SIZE);
}

static void uart_print_node(const struct uart_queue_node* node)
{
    uart_print(
        "Received (%lu): %lu bytes\n", (unsigned long) node->index, (unsigned long) node->count);

    if (node->count > 0)
    {
        uart_print("Message:      ");
        tlk_uart_tx(UART_DEV, node->data, node->count, UART_TX_TIMEOUT_US);
        uart_print("\n");
    }

    uart_print("\n");
}
/* ==== TX HELPERS ==== */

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

    for (uint32_t i = 0; i < UART_RX_BUFFER_CNT; i++)
    {
        uart_rx_buffers[i].data = uart_rx_buffer[i];
        uart_rx_buffers[i].size = UART_RX_BUFFER_SIZE;
    }

    uart_print_intro();

    tlk_uart_rx_cycle(UART_DEV, uart_rx_buffers, UART_RX_BUFFER_CNT, uart_rx_handler);

    while (1)
    {
        while (uart_queue_tail != uart_queue_head)
        {
            uart_print_node(&uart_queue[uart_queue_tail]);
            uart_queue_tail = (uart_queue_tail + 1) % UART_QUEUE_SIZE;
        }
    }
}
