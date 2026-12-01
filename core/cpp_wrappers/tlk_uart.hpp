#ifndef UART_DRIVER_HPP
#define UART_DRIVER_HPP

#ifdef __cplusplus
extern "C"
{
#endif
#include "core/include/tlk_uart.h"

#ifdef __cplusplus
}
#endif

class UARTDriver
{
  public:
    // constexpr + member-initializer list so global instances are constant-initialized
    // (baked into .data at compile time) instead of requiring a runtime call through
    // .init_array, which this SDK's startup code never walks.
    explicit constexpr UARTDriver(tlk_uart_device* dev) : device_(dev) {}

    tlk_uart_status configure(const tlk_uart_config* config)
    {
        return tlk_uart_configure(device_, config);
    }

#if TLK_IS_ENABLED(CONFIG_TLK_UART_USE_TX)
    tlk_uart_status txConfigure(tlk_gpio_port_pin port_pin)
    {
        return tlk_uart_tx_configure(device_, port_pin);
    }
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_TX_BLOCKING)
    tlk_uart_xfer_status tx(const uint8_t* buff, uint32_t buff_size, uint32_t timeout_us)
    {
        return tlk_uart_tx(device_, buff, buff_size, timeout_us);
    }
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_TX_USE_IRQ)
    tlk_uart_status txAsyncSetMode(tlk_uart_async_mode mode)
    {
        return tlk_uart_tx_async_set_mode(device_, mode);
    }

    tlk_uart_status txAsync(const uint8_t* buff, uint32_t buff_size,
                            tlk_uart_tx_handler_t tx_handler)
    {
        return tlk_uart_tx_async(device_, buff, buff_size, tx_handler);
    }
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_USE_RX)
    tlk_uart_status rxConfigure(tlk_gpio_port_pin port_pin)
    {
        return tlk_uart_rx_configure(device_, port_pin);
    }
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_RX_BLOCKING)
    tlk_uart_xfer_status rx(uint8_t* buff, uint32_t buff_size, uint32_t timeout_us)
    {
        return tlk_uart_rx(device_, buff, buff_size, timeout_us);
    }
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_RX_USE_IRQ)
    tlk_uart_status rxAsyncSetMode(tlk_uart_async_mode mode)
    {
        return tlk_uart_rx_async_set_mode(device_, mode);
    }

    tlk_uart_status rxAsync(uint8_t* buff, uint32_t buff_size, tlk_uart_rx_handler_t rx_handler)
    {
        return tlk_uart_rx_async(device_, buff, buff_size, rx_handler);
    }
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_FC_RTS)
    tlk_uart_status rtsStart(tlk_gpio_port_pin port_pin, tlk_uart_fc_polarity polarity)
    {
        return tlk_uart_rts_start(device_, port_pin, polarity);
    }

    tlk_uart_status rtsStop()
    {
        return tlk_uart_rts_stop(device_);
    }
#endif

#if TLK_IS_ENABLED(CONFIG_TLK_UART_FC_CTS)
    tlk_uart_status ctsStart(tlk_gpio_port_pin port_pin, tlk_uart_fc_polarity polarity)
    {
        return tlk_uart_cts_start(device_, port_pin, polarity);
    }

    tlk_uart_status ctsStop()
    {
        return tlk_uart_cts_stop(device_);
    }
#endif

  private:
    tlk_uart_device* device_;
};

#endif // UART_DRIVER_HPP
