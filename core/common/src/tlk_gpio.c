#include "core/include/tlk_gpio.h"
#include "common/include/tlk_init.h"

#if TLK_IS_ENABLED(CONFIG_TLK_GPIO_AUTO_CONFIG)

#define TLK_GPIO_AUTO_CONFIG_FUNCTION_PIN(function, index)                                         \
    tlk_gpio_configure(                                                                            \
        PINMUX_##function##_##index##_PORT, PINMUX_##function##_##index##_PIN, TLK_##function);

#define TLK_GPIO_AUTO_CONFIG_OUTPUT(index) TLK_GPIO_AUTO_CONFIG_FUNCTION_PIN(GPIO_OUTPUT, index)

#define TLK_GPIO_AUTO_CONFIG_INPUT_NO_PULL(index)                                                  \
    TLK_GPIO_AUTO_CONFIG_FUNCTION_PIN(GPIO_INPUT_NO_PULL, index)

#define TLK_GPIO_AUTO_CONFIG_INPUT_PULL_DOWN_100K(index)                                           \
    TLK_GPIO_AUTO_CONFIG_FUNCTION_PIN(GPIO_INPUT_PULL_DOWN_100K, index)

#define TLK_GPIO_AUTO_CONFIG_INPUT_PULL_UP_1M(index)                                               \
    TLK_GPIO_AUTO_CONFIG_FUNCTION_PIN(GPIO_INPUT_PULL_UP_1M, index)

#define TLK_GPIO_AUTO_CONFIG_INPUT_PULL_UP_10K(index)                                              \
    TLK_GPIO_AUTO_CONFIG_FUNCTION_PIN(GPIO_INPUT_PULL_UP_10K, index)

static void tlk_gpio_auto_config(void)
{
#if defined(PINMUX_GPIO_OUTPUT_COUNT) && (PINMUX_GPIO_OUTPUT_COUNT > 0)
    TLK_FOR_CALL(PINMUX_GPIO_OUTPUT_COUNT, TLK_GPIO_AUTO_CONFIG_OUTPUT);
#endif

#if defined(PINMUX_GPIO_INPUT_NO_PULL_COUNT) && (PINMUX_GPIO_INPUT_NO_PULL_COUNT > 0)
    TLK_FOR_CALL(PINMUX_GPIO_INPUT_NO_PULL_COUNT, TLK_GPIO_AUTO_CONFIG_INPUT_NO_PULL);
#endif

#if defined(PINMUX_GPIO_INPUT_PULL_DOWN_100K_COUNT) && (PINMUX_GPIO_INPUT_PULL_DOWN_100K_COUNT > 0)
    TLK_FOR_CALL(PINMUX_GPIO_INPUT_PULL_DOWN_100K_COUNT, TLK_GPIO_AUTO_CONFIG_INPUT_PULL_DOWN_100K);
#endif

#if defined(PINMUX_GPIO_INPUT_PULL_UP_1M_COUNT) && (PINMUX_GPIO_INPUT_PULL_UP_1M_COUNT > 0)
    TLK_FOR_CALL(PINMUX_GPIO_INPUT_PULL_UP_1M_COUNT, TLK_GPIO_AUTO_CONFIG_INPUT_PULL_UP_1M);
#endif

#if defined(PINMUX_GPIO_INPUT_PULL_UP_10K_COUNT) && (PINMUX_GPIO_INPUT_PULL_UP_10K_COUNT > 0)
    TLK_FOR_CALL(PINMUX_GPIO_INPUT_PULL_UP_10K_COUNT, TLK_GPIO_AUTO_CONFIG_INPUT_PULL_UP_10K);
#endif
}

TLK_REGISTER_PRE_INIT(tlk_gpio_auto_config, TLK_INIT_LEVEL_DRIVER, TLK_INIT_PRIORITY_LOW);

#endif // CONFIG_TLK_GPIO_AUTO_CONFIG
