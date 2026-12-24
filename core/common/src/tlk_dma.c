#include "core/include/tlk_dma.h"
#include "properties/tlk_chip.h"
#include "system/debug/assert/tlk_assert.h"

/* A slave core's channels are the master's: its tlk_dma_chn_request/release go to the server */
#if UNISDK_CHIP_CPU_MASTER

/* ==== CHANNELS MANAGEMENT ==== */
#define _TLK_GET_CONFIG_WITH_DMA(name) CONFIG_TLK_##name##_DMA
#define TLK_GET_CONFIG_WITH_DMA(name)  _TLK_GET_CONFIG_WITH_DMA(name)

#define TLK_GET_DMA_FUNCTION(num) UNISDK_DMA_FUNCTION_##num

#define TLK_DMA_DECLARE_FUNCTION(num)                                                              \
    TLK_IF_ENABLED(TLK_GET_CONFIG_WITH_DMA(TLK_GET_DMA_FUNCTION(num)), (TLK_DMA_FUNCTION_##num, ))

enum tlk_dma_function_channels
{
    TLK_FOR_CALL(UNISDK_DMA_FUNCTION_COUNT, TLK_DMA_DECLARE_FUNCTION) TLK_DMA_RESERVED_COUNT
};

tlk_static_assert(TLK_DMA_RESERVED_COUNT < UNISDK_DMA_CHN_COUNT,
                  "Too many requests for DMA channels!");

#define TLK_DMA_GET_RESERVATION(num) UNISDK_DMA_RESERVATIONS_##num

#define TLK_DMA_RESERVATION_BIT(num)                                                               \
    | TLK_IF_ENABLED_ELSE(                                                                         \
          TLK_GET_CONFIG_WITH_DMA(TLK_DMA_GET_RESERVATION(num)), (TLK_BIT(num)), (0))

tlk_static_assert(UNISDK_DMA_CHN_COUNT <= 32, "Channel mask is 32 bits");

static uint32_t tlk_dma_channels = 0 TLK_FOR_CALL(UNISDK_DMA_CHN_COUNT, TLK_DMA_RESERVATION_BIT);
/* ==== CHANNELS MANAGEMENT ==== */

/* ==== DRIVER APIs ==== */
enum tlk_dma_chn tlk_dma_chn_request(void)
{
    for (uint8_t i = 0; i < UNISDK_DMA_CHN_COUNT; i++)
    {
        if (!TLK_BM_IS_SET(tlk_dma_channels, TLK_BIT(i)))
        {
            TLK_BM_SET(tlk_dma_channels, TLK_BIT(i));
            return i;
        }
    }

    return TLK_DMA_NONE;
}

void tlk_dma_chn_release(enum tlk_dma_chn chn)
{
    TLK_BM_CLR(tlk_dma_channels, TLK_BIT(chn));
}
/* ==== DRIVER APIs ==== */

#endif
