# UART Driver Sample
## Overview
This sample demonstrates the UART driver transfer modes. It prints the selected configuration, then waits for incoming data in a loop and, after each reception, prints the number of received bytes, the reception status and the received message.

The TX and RX modes used at runtime are selected in the sample Kconfig. The sample selects the matching driver modes in the `Common` UART menu automatically.

## Configuration Options
`CONFIG_TLK_UART_DEMO_TX_*` TX mode used for all sample output: `BLOCKING`, `IRQ` or `DMA`.  
`CONFIG_TLK_UART_DEMO_RX_*` RX mode: `BLOCKING`, `IRQ`, `DMA` or `DMA_TAIL`.  
`CONFIG_TLK_UART_DEMO_RX_BUFFER_SIZE` Size of the receive buffer in bytes (at least 4 in `DMA` mode).  
`CONFIG_TLK_UART_DEMO_SLEEP` Sleep for 2 seconds before each reception to check that UART works after wakeup.  
`CONFIG_TLK_UART_DEMO_PREVENT` Try to enter suspend during an asynchronous reception and print whether it was denied.

## How It Works
1. **Configuration:** If `CONFIG_TLK_UART0_AUTO_CONFIG` is disabled, `TLK_UART0` is configured manually (115200, 8N1, TX `PC4`, RX `PC5`).
2. **Modes:** For asynchronous modes the sample calls `tlk_uart_tx_async_set_mode` and `tlk_uart_rx_async_set_mode`.
3. **Intro:** The UART number, baudrate, TX/RX modes, RX buffer size and the enabled demos are printed.
4. **Main loop:**
    - Optional sleep (`CONFIG_TLK_UART_DEMO_SLEEP`).
    - `Waiting for data...` is printed and a reception is started with `tlk_uart_rx` (blocking, 10 s timeout) or `tlk_uart_rx_async`.
    - Optional sleep attempt during the reception (`CONFIG_TLK_UART_DEMO_PREVENT`), expected to be denied.
    - The number of received bytes, the status (`OK`, `RX_OVERFLOW`, `TIMEOUT`, `ERROR`, ...) and the received message are printed.

All transmitted data comes from 4-byte aligned buffers, as required by the DMA modes.
