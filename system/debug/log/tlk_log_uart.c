#include "common/include/tlk_utils.h"
#include "core/include/tlk_uart.h"
#include "tlk_log.h"

#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PANIC)
extern volatile bool tlk_debug_log_is_panic;
#endif

void tlk_debug_log_write(const char* buf, size_t len)
{
    // tlk_uart_tx stops with TLK_UART_TX_INCOMPLETE if the TX FIFO got empty, so send the rest
    while (len)
    {
        struct tlk_uart_xfer_status tx_status =
#if TLK_IS_ENABLED(CONFIG_TLK_DEBUG_LOG_PANIC)
            tlk_debug_log_is_panic
                ? tlk_uart_tx_panic(
                      &CONFIG_TLK_DEBUG_UART, (const uint8_t*) buf, len, TLK_SEC_TO_US(1))
                :
#endif
                tlk_uart_tx(&CONFIG_TLK_DEBUG_UART, (const uint8_t*) buf, len, TLK_SEC_TO_US(1));

        if (tx_status.status != TLK_UART_TX_INCOMPLETE)
        {
            return;
        }

        buf += tx_status.count;
        len -= tx_status.count;
    }
}
