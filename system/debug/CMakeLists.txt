add_sources_ifdef(CONFIG_TLK_DEBUG_LOG_CONSOLE "log/tlk_log.c")
add_sources_ifdef(CONFIG_TLK_DEBUG_LOG_INTERFACE_UART "log/tlk_log_uart.c")
add_sources_ifdef(CONFIG_TLK_DEBUG_LOG_INTERFACE_USB "log/tlk_log_usb.c")

add_sources_ifdef(CONFIG_TLK_DEBUG_ASSERT "assert/tlk_assert.c")
add_sources_ifdef(CONFIG_TLK_DEBUG_GPIO "gpio/tlk_debug_gpio.c")
