# UART Ring Sample
## Overview
This sample demonstrates the UART cycle reception (`tlk_uart_rx_cycle`). The reception runs all the time over several buffers, and after each reception the sample prints the index of the buffer, the number of received bytes and the received message.

TX works in blocking mode, RX in cycle mode. Both are selected automatically.

## Configuration Options
`CONFIG_TLK_UART_RING_DEMO_BUFFER_COUNT` Number of RX buffers.  
`CONFIG_TLK_UART_RING_DEMO_BUFFER_SIZE` Size of each RX buffer in bytes.  
`CONFIG_TLK_UART_RING_DEMO_QUEUE_SIZE` Size of the queue between the RX handler and the main loop (holds one message less).

## How It Works
1. **Configuration:** If `CONFIG_TLK_UART0_AUTO_CONFIG` is disabled, `TLK_UART0` is configured manually (250000, 8N1, TX `PC4`, RX `PC5`).
2. **Intro:** The UART number, baudrate, RX buffers and queue size are printed.
3. **Reception:** `tlk_uart_rx_cycle` is started once. The RX handler copies the received buffer, its byte count and its index to the queue. If the queue is full, the message is dropped.
4. **Main loop:** prints all messages from the queue:
```
Received (0): 3 bytes
Message:      123
```
