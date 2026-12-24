set(COMMON_SOURCES_PATH "common/src")

# Common sources
target_sources(${TARGET_NAME} PRIVATE ${COMMON_SOURCES_PATH}/tlk_trap.c)

# Common sources with condition
add_sources_ifdef(CONFIG_TLK_DMA ${COMMON_SOURCES_PATH}/tlk_dma.c)
add_sources_ifdef(CONFIG_TLK_GPIO ${COMMON_SOURCES_PATH}/tlk_gpio.c)
add_sources_ifdef(CONFIG_TLK_I2C ${COMMON_SOURCES_PATH}/tlk_i2c.c)
add_sources_ifdef(CONFIG_TLK_MTIMER ${COMMON_SOURCES_PATH}/tlk_mtimer.c)
add_sources_ifdef(CONFIG_TLK_PLIC ${COMMON_SOURCES_PATH}/tlk_plic.c)
add_sources_ifdef(CONFIG_TLK_CLIC ${COMMON_SOURCES_PATH}/tlk_clic.c)
add_sources_ifdef(CONFIG_TLK_SWI ${COMMON_SOURCES_PATH}/tlk_swi.c)
add_sources_ifdef(CONFIG_TLK_PMP ${COMMON_SOURCES_PATH}/tlk_pmp.c)
add_sources_ifdef(CONFIG_TLK_SPI ${COMMON_SOURCES_PATH}/tlk_spi.c)
add_sources_ifdef(CONFIG_TLK_UART ${COMMON_SOURCES_PATH}/tlk_uart.c)
add_sources(${COMMON_SOURCES_PATH}/tlk_mcu_info.c)

if(NOT IS_SDK_MODE)
    # Common sources with condition
    add_sources_ifdef(CONFIG_TLK_RF ${COMMON_SOURCES_PATH}/_tlk_rf.c)

    # Library targets
    # (only with RF: the export turns it on for every series that has an RF driver - not TL322X yet)
    if(CONFIG_TLK_RF)
        target_sources("${TARGET_SOC_LIBRARY}" PRIVATE ${COMMON_SOURCES_PATH}/_tlk_rf.c)
    endif()
endif()

add_subdirectory(api)
add_subdirectory(multicore)
add_subdirectory(cpp_wrappers)
