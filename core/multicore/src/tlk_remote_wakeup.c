/********************************************************************************************************
 * The wake-ups of the second core of a multi-core SoC and the interrupts they raise: see
 * core/multicore/include/tlk_remote_wakeup.h.
 *
 * Main core (TLK_PM_SERVER, TL322X D25): the second core's wake-up sources, kind by kind (a route
 * each), apart from its own - its PM driver (packages/TL322X/drivers/tlk_pm.c) arms them for the
 * sleep with its own and, after it, has them delivered here. The pad route is built in.
 * Second core (TL322X N22): the wake-up events, to its handler.
 *******************************************************************************************************/
#include "core/multicore/include/tlk_remote_wakeup.h"
#include "common/include/tlk_init.h"
#include "core/include/tlk_core.h"
#include "core/include/tlk_pm.h"
#include "core/multicore/include/tlk_remote.h"
#include "properties/tlk_chip.h"

#define TLK_REMOTE_WAKEUP_PARAM(port, pins)                                                        \
    ((uint16_t) ((((uint32_t) (port) & 0xffu) << 8) | ((uint32_t) (pins) & 0xffu)))
#define TLK_REMOTE_WAKEUP_PORT(param) (((uint32_t) (param) >> 8) & 0xffu)
#define TLK_REMOTE_WAKEUP_PINS(param) ((uint8_t) ((param) & 0xffu))

#if UNISDK_CHIP_CPU_MASTER

/* ======================================== Main core ======================================== */

static struct tlk_linked_list tlk_remote_wakeup_routes;

void tlk_remote_wakeup_route_register(struct tlk_remote_wakeup_route* route)
{
    uint32_t irq = tlk_core_interrupt_disable();
    tlk_list_prepend(&tlk_remote_wakeup_routes, &route->node);
    tlk_core_interrupt_restore(irq);
}

void tlk_remote_wakeup_send(enum tlk_pm_wakeup_source source, uint32_t port, uint8_t pins)
{
    if (source == TLK_PM_WAKEUP_SOURCE_PAD)
    {
        (void) tlk_remote_send_event(TLK_MAILBOX_CHANNEL_HIGH,
                                     TLK_REMOTE_SERVICE_WAKEUP,
                                     TLK_REMOTE_WAKEUP_EVENT_PAD,
                                     TLK_REMOTE_WAKEUP_PARAM(port, pins),
                                     NULL,
                                     0);
    }
    else
    {
        (void) tlk_remote_send_event(TLK_MAILBOX_CHANNEL_HIGH,
                                     TLK_REMOTE_SERVICE_WAKEUP,
                                     TLK_REMOTE_WAKEUP_EVENT_SOURCE,
                                     (uint16_t) source,
                                     NULL,
                                     0);
    }
}

_tlk_attribute_ram_code_sec_ enum tlk_pm_wakeup_source tlk_remote_wakeup_sources(void)
{
    enum tlk_pm_wakeup_source       sources = TLK_PM_WAKEUP_SOURCE_NONE;
    struct tlk_remote_wakeup_route* route;

    TLK_LIST_FOR_EACH(&tlk_remote_wakeup_routes, route, struct tlk_remote_wakeup_route, node)
    {
        sources |= route->armed();
    }

    return sources;
}

void tlk_remote_wakeup_dispatch(enum tlk_pm_wakeup_source reason)
{
    struct tlk_remote_wakeup_route* route;

    if (reason == TLK_PM_WAKEUP_SOURCE_NONE)
    {
        return;
    }

    TLK_LIST_FOR_EACH(&tlk_remote_wakeup_routes, route, struct tlk_remote_wakeup_route, node)
    {
        if (route->armed() & reason)
        {
            route->deliver(reason);
        }
    }
}

/* ==== The pad route ==== */

#if TLK_IS_ENABLED(CONFIG_TLK_GPIO)

#include "core/include/tlk_gpio.h"
#include "properties/tlk_gpio.h"

/* The SoC wake-up sources (TL322X: soc/TL322X/drivers/src/tl322x_pm_wakeup.c): the pad wake-up
 * registers - a release leaves the main core's own pins - and the pins at their wake-up level when
 * the chip woke up. */
extern enum tlk_pm_sleep_status tl322x_pm_pad_wakeup_set(uint32_t port, uint8_t pin,
                                                         enum tlk_pm_gpio_wakeup_level polarity);
extern void                     tl322x_pm_pad_wakeup_release(uint32_t port, uint8_t pins);
extern uint8_t                  tl322x_pm_pad_woke(uint32_t port);

#if TLK_IS_ENABLED(CONFIG_TLK_GPIO_SERVER) && TLK_IS_ENABLED(CONFIG_TLK_PLIC)
/* packages/TL322X/drivers/tlk_gpio.c: the second core's GPIO interrupts, and the edge pins
 * re-armed at their level: sent once. */
extern uint8_t tlk_gpio_server_irq_pins(enum tlk_gpio_port port);
extern void    tlk_gpio_server_irq_send(enum tlk_gpio_port port, enum tlk_gpio_pin pin);
extern void    tl322x_gpio_irq_rearm(enum tlk_gpio_port port, uint8_t mask);
extern uint8_t tl322x_gpio_irq_edge_to(enum tlk_gpio_port port, uint8_t mask, uint8_t high);
#define TLK_REMOTE_WAKEUP_GPIO_IRQ 1
#else
#define TLK_REMOTE_WAKEUP_GPIO_IRQ 0
#endif

/* The second core's pad wake-up sources: pins and their level (1: high) per port. */
static uint8_t tlk_remote_wakeup_pads[UNISDK_GPIO_PORT_COUNT];
static uint8_t tlk_remote_wakeup_pads_high[UNISDK_GPIO_PORT_COUNT];

enum tlk_pm_sleep_status tlk_remote_wakeup_set_pad(uint32_t port, uint8_t pins,
                                                   enum tlk_pm_gpio_wakeup_level level)
{
    if (port >= UNISDK_GPIO_PORT_COUNT)
    {
        return TLK_PM_SLEEP_UNSUPPORTED;
    }

    enum tlk_pm_sleep_status status = tl322x_pm_pad_wakeup_set(port, pins, level);

    if (status == TLK_PM_SLEEP_OK)
    {
        tlk_remote_wakeup_pads[port] |= pins;
        if (level == TLK_PM_GPIO_WAKEUP_LEVEL_HIGH)
        {
            tlk_remote_wakeup_pads_high[port] |= pins;
        }
        else
        {
            tlk_remote_wakeup_pads_high[port] &= (uint8_t) ~pins;
        }
    }

    return status;
}

static void tlk_remote_wakeup_clear_pads(void)
{
    for (uint32_t port = 0; port < UNISDK_GPIO_PORT_COUNT; port++)
    {
        tl322x_pm_pad_wakeup_release(port, tlk_remote_wakeup_pads[port]);
        tlk_remote_wakeup_pads[port]      = 0;
        tlk_remote_wakeup_pads_high[port] = 0;
    }
}

void tlk_remote_wakeup_restore(void)
{
    for (uint32_t port = 0; port < UNISDK_GPIO_PORT_COUNT; port++)
    {
        uint8_t pins = tlk_remote_wakeup_pads[port];
        uint8_t high = tlk_remote_wakeup_pads_high[port];

        if (pins & high)
        {
            (void) tl322x_pm_pad_wakeup_set(
                port, (uint8_t) (pins & high), TLK_PM_GPIO_WAKEUP_LEVEL_HIGH);
        }
        if (pins & ~high)
        {
            (void) tl322x_pm_pad_wakeup_set(
                port, (uint8_t) (pins & ~high), TLK_PM_GPIO_WAKEUP_LEVEL_LOW);
        }
    }
}

_tlk_attribute_ram_code_sec_ static enum tlk_pm_wakeup_source tlk_remote_wakeup_pad_armed(void)
{
    for (uint32_t port = 0; port < UNISDK_GPIO_PORT_COUNT; port++)
    {
        if (tlk_remote_wakeup_pads[port])
        {
            return TLK_PM_WAKEUP_SOURCE_PAD;
        }
    }

    return TLK_PM_WAKEUP_SOURCE_NONE;
}

/* Its pins that were at their wake-up level the moment the chip woke up (a key may be released by
 * now): their GPIO interrupt - as if the main core's GPIO interrupt had taken it, which doesn't
 * report it again - and the PAD event with all of them. */
static void tlk_remote_wakeup_pad_deliver(enum tlk_pm_wakeup_source reason)
{
    (void) reason;

    for (uint32_t port = 0; port < UNISDK_GPIO_PORT_COUNT; port++)
    {
        uint8_t woke = (uint8_t) (tlk_remote_wakeup_pads[port] & tl322x_pm_pad_woke(port));

        if (!woke)
        {
            continue;
        }

#if TLK_REMOTE_WAKEUP_GPIO_IRQ
        /* Those of them whose edge to their wake-up level is their trigger: rising to a high
         * level, falling to a low one (the other way: their edge back is reported as it comes). */
        uint8_t irq_pins = (uint8_t) (woke & tlk_gpio_server_irq_pins((enum tlk_gpio_port) port));
        irq_pins         = tl322x_gpio_irq_edge_to(
            (enum tlk_gpio_port) port, irq_pins, tlk_remote_wakeup_pads_high[port]);
        if (irq_pins)
        {
            tl322x_gpio_irq_rearm((enum tlk_gpio_port) port, irq_pins);
            tlk_gpio_server_irq_send((enum tlk_gpio_port) port, (enum tlk_gpio_pin) irq_pins);
        }
#endif

        tlk_remote_wakeup_send(TLK_PM_WAKEUP_SOURCE_PAD, port, woke);
    }
}

static struct tlk_remote_wakeup_route tlk_remote_wakeup_pad_route = {
    .armed   = tlk_remote_wakeup_pad_armed,
    .deliver = tlk_remote_wakeup_pad_deliver,
};

#else /* !CONFIG_TLK_GPIO */

enum tlk_pm_sleep_status tlk_remote_wakeup_set_pad(uint32_t port, uint8_t pins,
                                                   enum tlk_pm_gpio_wakeup_level level)
{
    (void) port;
    (void) pins;
    (void) level;
    return TLK_PM_SLEEP_UNSUPPORTED;
}

static void tlk_remote_wakeup_clear_pads(void) {}

void tlk_remote_wakeup_restore(void) {}

#endif /* CONFIG_TLK_GPIO */

void tlk_remote_wakeup_clear(void)
{
    tlk_remote_wakeup_clear_pads();
}

static void tlk_remote_wakeup_server_init(void)
{
#if TLK_IS_ENABLED(CONFIG_TLK_GPIO)
    tlk_remote_wakeup_route_register(&tlk_remote_wakeup_pad_route);
#endif
}

TLK_REGISTER_PRE_INIT(tlk_remote_wakeup_server_init, TLK_INIT_LEVEL_DRIVER,
                      TLK_INIT_PRIORITY_NORMAL);

#else /* Second core */

/* ======================================= Second core ======================================= */

static tlk_remote_wakeup_handler tlk_remote_wakeup_cb;

void tlk_remote_wakeup_set_handler(tlk_remote_wakeup_handler handler)
{
    tlk_remote_wakeup_cb = handler;
}

/* The main core's wake-up events, in the mailbox interrupt or tlk_mailbox_poll() - after the
 * interrupts it delivered with them. */
static void tlk_remote_wakeup_event(uint8_t event, uint16_t param, const void* data, uint32_t size)
{
    (void) data;
    (void) size;

    tlk_remote_wakeup_handler handler = tlk_remote_wakeup_cb;

    if (handler == NULL)
    {
        return;
    }

    switch (event)
    {
    case TLK_REMOTE_WAKEUP_EVENT_PAD:
        handler(
            TLK_PM_WAKEUP_SOURCE_PAD, TLK_REMOTE_WAKEUP_PORT(param), TLK_REMOTE_WAKEUP_PINS(param));
        break;

    case TLK_REMOTE_WAKEUP_EVENT_SOURCE:
        handler((enum tlk_pm_wakeup_source) param, 0, 0);
        break;

    default:
        break;
    }
}

static void tlk_remote_wakeup_client_init(void)
{
    tlk_remote_set_event_handler(TLK_REMOTE_SERVICE_WAKEUP, tlk_remote_wakeup_event);
}

TLK_REGISTER_PRE_INIT(tlk_remote_wakeup_client_init, TLK_INIT_LEVEL_DRIVER,
                      TLK_INIT_PRIORITY_NORMAL);

#endif /* UNISDK_CHIP_CPU_MASTER */
