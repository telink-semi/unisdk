#ifndef TLK_INCLUDE_MULTICORE_REMOTE_WAKEUP_H_
#define TLK_INCLUDE_MULTICORE_REMOTE_WAKEUP_H_

#if TLK_IS_DISABLED(CONFIG_TLK_REMOTE_WAKEUP)
#warning REMOTE_WAKEUP is disabled in Kconfig, but its header is being used; it is on with TLK_PM of the second core, in both images of a multi-core SoC (TL322X).
#endif

#include <stdbool.h>
#include <stdint.h>

#include "common/include/tlk_linked_list.h"
#include "core/include/tlk_pm.h"
#include "properties/tlk_chip.h"

/*
 * The wake-ups of the second core of a multi-core SoC and the interrupts they raise
 * (core/multicore/src/tlk_remote_wakeup.c).
 *
 * Only the main core (TL322X: the D25) puts the chip to sleep and owns the wake-up sources: the
 * second core's (the N22's) are set on it over the mailbox
 * (tlk_pm_set_gpio_wakeup(), packages/TL322X/drivers/tlk_pm.c). A wake-up source is often an
 * interrupt source too - a key is a pad wake-up and a GPIO interrupt - and that interrupt is lost
 * in the sleep: the chip was powered down, the second core held in reset. So after a sleep:
 *
 * 1. Wake-up: the SoC PM driver takes what woke the chip up at the earliest moment, before the
 *    restore - the wake-up status, the levels of the pad wake-up pins (TL322X:
 *    tl322x_pm_wakeup_snapshot()). The levels may be gone by the time the chip is restored.
 * 2. Restore: the chip, then the second core (resumed where it was, or cold-started - its
 *    interrupts and events are then queued for its new run).
 * 3. Delivery, the interrupts still off: the main core's own interrupts are made pending by its
 *    PM driver; the second core's by this module (tlk_remote_wakeup_dispatch()). Each wake-up
 *    source kind has a route: the wake-up sources the second core has armed of that kind, and how
 *    a wake-up by them is delivered there - as the interrupts of its remote drivers (e.g. the GPIO
 *    interrupt of TLK_GPIO_REMOTE_IRQ) and as a wake-up event (tlk_remote_wakeup_set_handler()).
 * 4. The interrupts run on both cores once they are back on.
 *
 * The pad route is built in. The other wake-up sources (timer, comparator, core: USB, QDEC, ...)
 * plug in with their own route, registered on the main core (tlk_remote_wakeup_route_register()).
 *
 * Event (main core to second core, TLK_REMOTE_SERVICE_WAKEUP, high priority channel):
 *   PAD     parameter = [15:8] port, [7:0] its pins that were at their wake-up level
 *   SOURCE  parameter = the other enum tlk_pm_wakeup_source bits of the second core that woke
 *           the chip up
 */

/** Event operations (keep the numbers: both images use them). */
enum tlk_remote_wakeup_event
{
    TLK_REMOTE_WAKEUP_EVENT_PAD    = 1,
    TLK_REMOTE_WAKEUP_EVENT_SOURCE = 2,
};

#if UNISDK_CHIP_CPU_MASTER

/* ==== Main core (TLK_PM_SERVER) ==== */

/**
 * @brief A wake-up source kind, as the second core may have it (the main core's are its own).
 */
struct tlk_remote_wakeup_route
{
    struct tlk_list_node node;

    /**
     * @brief The wake-up sources of this kind the second core has armed: they are armed for the
     * sleep with the main core's own. RAM code: called while the chip is put to sleep.
     */
    enum tlk_pm_wakeup_source (*armed)(void);

    /**
     * @brief After a wake-up (reason: what woke the chip up): deliver to the second core what its
     * wake-up sources of this kind raised - its interrupts, its wake-up events
     * (tlk_remote_wakeup_send()). The chip is restored, the second core resumed, the interrupts
     * are off.
     */
    void (*deliver)(enum tlk_pm_wakeup_source reason);
};

/**
 * @brief Add a wake-up source kind (once, at the initialization).
 */
void tlk_remote_wakeup_route_register(struct tlk_remote_wakeup_route* route);

/**
 * @brief Send a wake-up event to the second core (a route's deliver()).
 * @param source TLK_PM_WAKEUP_SOURCE_PAD: port and pins; another: its bits, port and pins unused.
 */
void tlk_remote_wakeup_send(enum tlk_pm_wakeup_source source, uint32_t port, uint8_t pins);

/* -- The SoC PM driver (packages/TL322X/drivers/tlk_pm.c) -- */

/** @brief The wake-up sources the second core has armed, of all kinds. RAM code. */
enum tlk_pm_wakeup_source tlk_remote_wakeup_sources(void);

/** @brief After a wake-up: deliver to the second core what its wake-up sources raised. */
void tlk_remote_wakeup_dispatch(enum tlk_pm_wakeup_source reason);

/** @brief The main core cleared the pad wake-up registers: the second core's are set again. */
void tlk_remote_wakeup_restore(void);

/* -- The second core's requests (packages/TL322X/drivers/tlk_pm.c) -- */

/** @brief A pad wake-up source of the second core. */
enum tlk_pm_sleep_status tlk_remote_wakeup_set_pad(uint32_t port, uint8_t pins,
                                                   enum tlk_pm_gpio_wakeup_level level);

/** @brief The second core's wake-up sources off (the main core's own stay). */
void tlk_remote_wakeup_clear(void);

#else

/* ==== Second core ==== */

/**
 * @brief A wake-up by this core's wake-up sources, after its interrupts were delivered.
 * @param source TLK_PM_WAKEUP_SOURCE_PAD: port and its pins that were at their wake-up level;
 *               other bits: those wake-up sources (port and pins 0).
 * Runs in the mailbox interrupt or tlk_mailbox_poll(): don't wait in it.
 */
typedef void (*tlk_remote_wakeup_handler)(enum tlk_pm_wakeup_source source, uint32_t port,
                                          uint8_t pins);

/**
 * @brief Set the handler of this core's wake-ups (NULL: none).
 */
void tlk_remote_wakeup_set_handler(tlk_remote_wakeup_handler handler);

#endif /* UNISDK_CHIP_CPU_MASTER */

#endif
