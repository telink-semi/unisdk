#ifndef TLK_INCLUDE_DRIVERS_UART_H_
#define TLK_INCLUDE_DRIVERS_UART_H_

#if TLK_IS_DISABLED(CONFIG_TLK_UART)
#warning UART driver is disabled in Kconfig, but its header is being used; note that its implementation will not be linked until you enable it in Kconfig.
#endif

#if TLK_IS_DISABLED(CONFIG_TLK_UART_USE_DEVICE)
#warning UART driver has no enabled peripheral instances; enable the ones you are going to use, otherwise disable the driver entirely.
#endif

#if TLK_IS_DISABLED(CONFIG_TLK_UART_USE_TX) && TLK_IS_DISABLED(CONFIG_TLK_UART_USE_RX)
#warning UART driver has no enabled Xfers; enable at least one RX or TX mode in Kconfig.
#endif

#include "core/include/tlk_gpio.h"
#include "properties/tlk_uart.h"

/*
 * Interrupts
 *
 * The driver does not disable global interrupts in its APIs and in its interrupt handlers, so
 * other interrupts are never delayed by the UART. Because of this, do not call the API of a UART
 * from another interrupt that may preempt this UART's API or interrupt handler: the driver state
 * would be changed in the middle. In interrupts only set flags, and do the work in the main loop.
 *
 * The TX/RX handlers are called from the UART interrupt. Keep them short (e.g. set a flag or put
 * the data in a queue). A handler may start a new transfer or call an abort of the same UART.
 *
 * tlk_uart_tx_panic is the only exception: it disables interrupts while it sends.
 */

struct tlk_uart_device;

#define TLK_UART_DECLARE_DEVICE(num) extern struct tlk_uart_device tlk_uart##num;

#define TLK_UART_DECLARE_DEVICE_IF_ENABLED(num)                                                    \
    TLK_IF_ENABLED(CONFIG_TLK_UART##num, (TLK_UART_DECLARE_DEVICE(num)))

TLK_FOR_CALL(UNISDK_UART_COUNT, TLK_UART_DECLARE_DEVICE_IF_ENABLED)

enum tlk_uart_parity
{
    TLK_UART_PARITY_NONE,
    TLK_UART_PARITY_EVEN,
    TLK_UART_PARITY_ODD,
};

enum tlk_uart_stop_bit
{
    TLK_UART_STOP_BIT_ONE          = 0,
    TLK_UART_STOP_BIT_ONE_DOT_FIVE = 1,
    TLK_UART_STOP_BIT_TWO          = 2,
};

/**
 * @brief Multiplier for RX timeout duration.
 *
 * The total RX timeout = (one UART frame duration) * multiplier.
 * After this silence on the RX line, the reception is done (RX_DONE).
 */
enum tlk_uart_rx_timeout_mul
{
    TLK_UART_RX_TIMEOUT_MUL_1 = 0,
    TLK_UART_RX_TIMEOUT_MUL_2,
    TLK_UART_RX_TIMEOUT_MUL_3,
    TLK_UART_RX_TIMEOUT_MUL_4,
};

#if TLK_IS_ENABLED(CONFIG_TLK_UART_USE_IRQ)
/**
 * @brief Asynchronous transfer mode
 *
 * TLK_UART_MODE_IRQ:
 *     Data is moved by the CPU in the UART interrupt.
 *
 * TLK_UART_MODE_DMA:
 *     Data is moved by DMA. The buffer must be 4-byte aligned. For RX the buffer size must be
 *     at least 4, and only whole 4-byte words of the buffer are used.
 *
 * TLK_UART_MODE_DMA_TAIL (RX only):
 *     Same as DMA, but the bytes after the last whole word are read in the UART interrupt, so
 *     the whole buffer is used. A buffer smaller than 4 bytes is read in the interrupt only and
 *     does not need to be aligned.
 */
enum tlk_uart_async_mode
{
#if TLK_IS_ENABLED(CONFIG_TLK_UART_TX_IRQ) || TLK_IS_ENABLED(CONFIG_TLK_UART_RX_IRQ)
    TLK_UART_MODE_IRQ,
#endif
#if TLK_IS_ENABLED(CONFIG_TLK_UART_TX_DMA) || TLK_IS_ENABLED(CONFIG_TLK_UART_RX_DMA)
    TLK_UART_MODE_DMA,
#endif
#if TLK_IS_ENABLED(CONFIG_TLK_UART_RX_DMA)
    TLK_UART_MODE_DMA_TAIL,
#endif
};
#endif

enum tlk_uart_status
{
    /* Success */
    TLK_UART_OK,
    /* Warning */
    // Data transmission was held, a TX_DONE event occurred, but not all bytes were sent
    TLK_UART_TX_INCOMPLETE,
    // The buffer is full, but more data of the current reception is received
    TLK_UART_RX_OVERFLOW,
    // The async transfer was aborted (tlk_uart_tx_async_abort, tlk_uart_rx_async_abort or
    // tlk_uart_tx_panic)
    TLK_UART_ABORTED,
    /* Error */
    TLK_UART_TIMEOUT,
    TLK_UART_INVALID_MODE,
    // An API argument is invalid (e.g. NULL, zero size or an unaligned DMA buffer)
    TLK_UART_INVALID_ARG,
    TLK_UART_BUSY,
    TLK_UART_ERROR
};

struct tlk_uart_config
{
    uint32_t                     baudrate;
    enum tlk_uart_parity         parity;
    enum tlk_uart_stop_bit       stop_bit;
    enum tlk_uart_rx_timeout_mul rx_timeout_mul;
};

/**
 * @brief Transfer result
 *
 * status  Transfer status
 * count   Number of bytes sent or received
 */
struct tlk_uart_xfer_status
{
    enum tlk_uart_status status;
    uint32_t             count;
};

#if TLK_IS_ENABLED(CONFIG_TLK_UART_FC_RTS) || TLK_IS_ENABLED(CONFIG_TLK_UART_FC_CTS)
/**
 * @brief UART flow control polarity
 *
 * TLK_UART_ACTIVE_LOW:
 *     UART stops sending when CTS is low, and sets RTS low to stop receiving
 *
 * TLK_UART_ACTIVE_HIGH:
 *     UART stops sending when CTS is high, and sets RTS high to stop receiving
 */
enum tlk_uart_fc_polarity
{
    TLK_UART_ACTIVE_LOW  = 0,
    TLK_UART_ACTIVE_HIGH = 1,
};
#endif

/* ==== Common APIs ==== */

/**
 * @brief Configure the UART module
 *
 * Resets the UART, sets the baudrate, parity, stop bits and RX timeout. The pins are set by
 * tlk_uart_tx_configure and tlk_uart_rx_configure.
 *
 * @param dev       Pointer to the UART device
 * @param config    Pointer to the UART configuration
 *
 * @return TLK_UART_OK, TLK_UART_BUSY (a TX or RX transfer is running) or TLK_UART_INVALID_ARG (dev
 * or config is NULL)
 */
enum tlk_uart_status tlk_uart_configure(struct tlk_uart_device*       dev,
                                        const struct tlk_uart_config* config);

/* ==== Common APIs ==== */

/* ==== TX APIs ==== */

#if TLK_IS_ENABLED(CONFIG_TLK_UART_USE_TX)
/**
 * @brief Configure the TX pin
 *
 * @param dev       Pointer to the UART device
 * @param port_pin  TX pin
 *
 * @return TLK_UART_OK, TLK_UART_BUSY (TX is in use) or TLK_UART_INVALID_ARG (dev is NULL or the pin
 * is TLK_GPIO_PIN_NONE)
 */
enum tlk_uart_status tlk_uart_tx_configure(struct tlk_uart_device*        dev,
                                           const struct tlk_gpio_port_pin port_pin);
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_TX_BLOCKING)
/**
 * @brief Send data in blocking mode
 *
 * @param dev         Pointer to the UART device
 * @param buff        Pointer to the data to send
 * @param buff_size   Number of bytes to send
 * @param timeout_us  Timeout in microseconds
 *
 * @return Status and number of sent bytes:
 *         - TLK_UART_OK: all data is sent
 *         - TLK_UART_TX_INCOMPLETE: the TX FIFO got empty before all data was written (the CPU
 *           was delayed, e.g. by an IRQ). The count is the number of sent bytes
 *         - TLK_UART_TIMEOUT: the count is the number of bytes written to the TX FIFO
 *         - TLK_UART_BUSY: TX is already in use
 *         - TLK_UART_INVALID_ARG: invalid parameters
 */
struct tlk_uart_xfer_status tlk_uart_tx(struct tlk_uart_device* dev, const uint8_t* buff,
                                        uint32_t buff_size, uint32_t timeout_us);
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_TX_USE_IRQ)
typedef void (*tlk_uart_tx_handler_t)(struct tlk_uart_xfer_status result);

/**
 * @brief Set the asynchronous TX mode
 *
 * @param dev       Pointer to the UART device
 * @param mode      Asynchronous TX mode
 *
 * @return TLK_UART_OK, TLK_UART_BUSY (TX is in use), TLK_UART_INVALID_MODE (the mode is not
 *         enabled in Kconfig) or TLK_UART_INVALID_ARG (dev is NULL)
 */
enum tlk_uart_status tlk_uart_tx_async_set_mode(struct tlk_uart_device*  dev,
                                                enum tlk_uart_async_mode mode);

/**
 * @brief Start asynchronous data transmission
 *
 * The buffer must stay valid until the handler is called. In DMA mode the buffer must be
 * 4-byte aligned.
 *
 * The handler gets the number of sent bytes and TLK_UART_OK, or TLK_UART_TX_INCOMPLETE in IRQ
 * mode if the TX FIFO got empty before all data was written (the interrupt was delayed), or
 * TLK_UART_ABORTED (see tlk_uart_tx_async_abort and tlk_uart_tx_panic). The handler is called
 * exactly once for every started transmission.
 *
 * @param dev         Pointer to the UART device
 * @param buff        Pointer to the data to send
 * @param buff_size   Number of bytes to send
 * @param tx_handler  Handler called when the transmission is finished
 *
 * @return TLK_UART_OK if the transmission is started, TLK_UART_BUSY (TX is in use),
 *         TLK_UART_INVALID_MODE or TLK_UART_INVALID_ARG (invalid parameters or unaligned
 *         buffer)
 */
enum tlk_uart_status tlk_uart_tx_async(struct tlk_uart_device* dev, const uint8_t* buff,
                                       uint32_t buff_size, tlk_uart_tx_handler_t tx_handler);

/**
 * @brief Abort the asynchronous data transmission
 *
 * Can be called from a task or an ISR. Stops the transmission, the bytes still in the TX FIFO are
 * dropped. The handler is called before return, from the caller context, with
 * TLK_UART_ABORTED and the number of sent bytes in IRQ mode (0 in DMA mode, it's unknown).
 * If the transmission has just ended but its interrupt didn't run yet, the handler gets the
 * regular result instead. TX can be used again right after return.
 *
 * @param dev  Pointer to the UART device
 *
 * @return TLK_UART_OK (also if no transmission is running, then the handler isn't called) or
 *         TLK_UART_INVALID_ARG (dev is NULL)
 */
enum tlk_uart_status tlk_uart_tx_async_abort(struct tlk_uart_device* dev);
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_TX_PANIC)
/**
 * @brief Send data bypassing the OS locks, for fatal or critical output
 *
 * Can be called from any context: task, ISR, exception or OS hooks, also with the scheduler
 * suspended. Interrupts are disabled for the whole transmission. The UART and its TX pin must be
 * configured before.
 *
 * A running transfer is aborted, its data is lost, later transfers work normally:
 * - blocking (a preempted tlk_uart_tx call) returns TLK_UART_TX_INCOMPLETE with the number of
 *   sent bytes
 * - async calls its handler with TLK_UART_ABORTED from the ISR once interrupts are enabled
 *   again. The count is the number of sent bytes in IRQ mode and 0 in DMA mode
 *
 * @param dev         Pointer to the UART device
 * @param buff        Pointer to the data to send
 * @param buff_size   Number of bytes to send
 * @param timeout_us  Timeout in microseconds (e.g. CTS is held)
 *
 * @return Status and number of sent bytes:
 *         - TLK_UART_OK: all data is sent
 *         - TLK_UART_TIMEOUT: the count is the number of bytes written to the TX FIFO
 *         - TLK_UART_INVALID_ARG: invalid parameters
 */
struct tlk_uart_xfer_status tlk_uart_tx_panic(struct tlk_uart_device* dev, const uint8_t* buff,
                                              uint32_t buff_size, uint32_t timeout_us);
#endif

/* ==== TX APIs ==== */

/* ==== RX APIs ==== */

#if TLK_IS_ENABLED(CONFIG_TLK_UART_USE_RX)
/**
 * @brief Configure the RX pin
 *
 * @param dev       Pointer to the UART device
 * @param port_pin  RX pin
 *
 * @return TLK_UART_OK, TLK_UART_BUSY (RX is in use) or TLK_UART_INVALID_ARG (dev is NULL or the pin
 * is TLK_GPIO_PIN_NONE)
 */
enum tlk_uart_status tlk_uart_rx_configure(struct tlk_uart_device*        dev,
                                           const struct tlk_gpio_port_pin port_pin);
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_RX_BLOCKING)
/**
 * @brief Receive data in blocking mode
 *
 * The reception is done when the RX line is silent for the RX timeout.
 *
 * @param dev         Pointer to the UART device
 * @param buff        Pointer to the receive buffer
 * @param buff_size   Size of the receive buffer in bytes
 * @param timeout_us  Timeout in microseconds
 *
 * @return Status and number of received bytes:
 *         - TLK_UART_OK: the reception is done
 *         - TLK_UART_RX_OVERFLOW: the buffer is full, but more data is received
 *         - TLK_UART_TIMEOUT: the reception is not done in timeout_us
 *         - TLK_UART_BUSY: RX is already in use
 *         - TLK_UART_INVALID_ARG: invalid parameters
 *         - TLK_UART_ERROR: a parity, frame or break error
 */
struct tlk_uart_xfer_status tlk_uart_rx(struct tlk_uart_device* dev, uint8_t* buff,
                                        uint32_t buff_size, uint32_t timeout_us);
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_RX_USE_IRQ)
typedef void (*tlk_uart_rx_handler_t)(struct tlk_uart_xfer_status result);

/**
 * @brief Set the asynchronous RX mode
 *
 * @param dev       Pointer to the UART device
 * @param mode      Asynchronous RX mode
 *
 * @return TLK_UART_OK, TLK_UART_BUSY (RX is in use), TLK_UART_INVALID_MODE (the mode is not
 *         enabled in Kconfig) or TLK_UART_INVALID_ARG (dev is NULL)
 */
enum tlk_uart_status tlk_uart_rx_async_set_mode(struct tlk_uart_device*  dev,
                                                enum tlk_uart_async_mode mode);

/**
 * @brief Start asynchronous data reception
 *
 * The buffer must stay valid until the handler is called. See tlk_uart_async_mode for the DMA
 * buffer requirements.
 *
 * The handler gets the number of received bytes and the status:
 * - TLK_UART_OK: the reception is done (the RX line is silent for the RX timeout)
 * - TLK_UART_RX_OVERFLOW: the buffer is full, but more data is received
 * - TLK_UART_ERROR: a parity, frame, break or DMA error
 * - TLK_UART_ABORTED: see tlk_uart_rx_async_abort
 *
 * @param dev         Pointer to the UART device
 * @param buff        Pointer to the receive buffer
 * @param buff_size   Size of the receive buffer in bytes
 * @param rx_handler  Handler called when the reception is finished
 *
 * @return TLK_UART_OK if the reception is started, TLK_UART_BUSY (RX is in use),
 *         TLK_UART_INVALID_MODE or TLK_UART_INVALID_ARG (invalid parameters, or the buffer
 *         does not meet the DMA requirements)
 */
enum tlk_uart_status tlk_uart_rx_async(struct tlk_uart_device* dev, uint8_t* buff,
                                       uint32_t buff_size, tlk_uart_rx_handler_t rx_handler);

/**
 * @brief Abort the asynchronous data reception (tlk_uart_rx_async or tlk_uart_rx_cycle)
 *
 * Can be called from a task, an ISR or the RX handler itself. Stops the reception: the bytes in
 * the RX FIFO are moved to the buffer while they fit (IRQ and DMA_TAIL modes) or dropped (DMA
 * mode). The handler (the cycle handler for tlk_uart_rx_cycle, with the index of the current
 * buffer) is called before return, from the caller context, with TLK_UART_ABORTED and the number
 * of received bytes, which can be 0. RX can be used again right after return.
 *
 * @param dev  Pointer to the UART device
 *
 * @return TLK_UART_OK (also if no reception is running, then the handler isn't called) or
 *         TLK_UART_INVALID_ARG (dev is NULL)
 */
enum tlk_uart_status tlk_uart_rx_async_abort(struct tlk_uart_device* dev);
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_RX_IRQ_CYCLE)
struct tlk_uart_cycle_buffer
{
    uint8_t* data;
    uint32_t size;
};

typedef void (*tlk_uart_cycle_handler_t)(uint32_t buff_index, struct tlk_uart_xfer_status result);

/**
 * @brief Start cycle data reception (IRQ mode)
 *
 * The buffers are filled one by one, after the last one the first one again. A buffer can be
 * used until the reception comes back to it. The buffers must stay valid while the reception is on.
 *
 * The handler gets the index of the done buffer, the number of received bytes and the status:
 * - TLK_UART_OK: the reception is done (the RX line is silent for the RX timeout)
 * - TLK_UART_RX_OVERFLOW: the buffer is full, but more data is received (to the next buffer)
 * - TLK_UART_ERROR: a parity, frame or break error (the count can be 0)
 * - TLK_UART_ABORTED: the reception is stopped, see tlk_uart_rx_async_abort. It runs until then
 *
 * @param dev         Pointer to the UART device
 * @param buffs       Array of receive buffers
 * @param buff_count  Number of receive buffers
 * @param rx_handler  Handler called when a buffer is done
 *
 * @return TLK_UART_OK if the reception is started, TLK_UART_BUSY (RX is in use) or
 *         TLK_UART_INVALID_ARG (invalid parameters)
 */
enum tlk_uart_status tlk_uart_rx_cycle(struct tlk_uart_device*             dev,
                                       const struct tlk_uart_cycle_buffer* buffs,
                                       uint32_t buff_count, tlk_uart_cycle_handler_t rx_handler);
#endif

/* ==== RX APIs ==== */

/* ==== Flow Control APIs ==== */

#if TLK_IS_ENABLED(CONFIG_TLK_UART_FC_RTS)
/**
 * @brief Start hardware RTS
 *
 * RTS works in automatic mode: the hardware drives RTS to the "stop" level when the RX FIFO
 * reaches CONFIG_TLK_UART_FC_RTS_TRIG_LEVEL bytes. The pin is multiplexed to the UART RTS
 * function. CTS is not affected.
 *
 * Must be called after tlk_uart_configure, because tlk_uart_configure disables RTS.
 *
 * @param dev       Pointer to the UART device
 * @param port_pin  RTS pin
 * @param polarity  RTS polarity
 *
 * @return TLK_UART_OK, TLK_UART_BUSY (RX is in use) or TLK_UART_INVALID_ARG (dev is NULL or the pin
 * is TLK_GPIO_PIN_NONE)
 */
enum tlk_uart_status tlk_uart_rts_start(struct tlk_uart_device*   dev,
                                        struct tlk_gpio_port_pin  port_pin,
                                        enum tlk_uart_fc_polarity polarity);

/**
 * @brief Stop hardware RTS
 *
 * Only disables the RTS function. The pin stays multiplexed to UART RTS; reconfigure it if it
 * is needed for something else. After this call RTS is not restored after sleep or suspend.
 *
 * @param dev  Pointer to the UART device
 *
 * @return TLK_UART_OK, TLK_UART_BUSY (RX is in use) or TLK_UART_INVALID_ARG (dev is NULL)
 */
enum tlk_uart_status tlk_uart_rts_stop(struct tlk_uart_device* dev);
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_FC_CTS)
/**
 * @brief Start hardware CTS
 *
 * The UART stops transmitting while CTS is at the "stop" level. The pin is configured as an
 * input with pull-up and multiplexed to the UART CTS function. RTS is not affected.
 *
 * Must be called after tlk_uart_configure, because tlk_uart_configure disables CTS.
 *
 * @param dev       Pointer to the UART device
 * @param port_pin  CTS pin
 * @param polarity  CTS polarity
 *
 * @return TLK_UART_OK, TLK_UART_BUSY (TX is in use) or TLK_UART_INVALID_ARG (dev is NULL or the pin
 * is TLK_GPIO_PIN_NONE)
 */
enum tlk_uart_status tlk_uart_cts_start(struct tlk_uart_device*   dev,
                                        struct tlk_gpio_port_pin  port_pin,
                                        enum tlk_uart_fc_polarity polarity);

/**
 * @brief Stop hardware CTS
 *
 * Only disables the CTS function. The pin stays multiplexed to UART CTS; reconfigure it if it
 * is needed for something else. After this call CTS is not restored after sleep or suspend.
 *
 * @param dev  Pointer to the UART device
 *
 * @return TLK_UART_OK, TLK_UART_BUSY (TX is in use) or TLK_UART_INVALID_ARG (dev is NULL)
 */
enum tlk_uart_status tlk_uart_cts_stop(struct tlk_uart_device* dev);
#endif

/* ==== Flow Control APIs ==== */

#endif
