/*
 * Multi-core PM demo (TL322X: D25 + N22)
 *
 * Built once for each core (README.md). Each core has its own key and LED:
 *
 *   core   key    LED
 *   D25    KEY0   LED1
 *   N22    KEY1   LED2
 *
 * A key press toggles that core's LED. Between presses both cores sleep, with no timer:
 * - The N22 never puts the chip to sleep: its tlk_pm_sleep() only marks it as idle.
 * - The D25 puts the whole chip to sleep, but only while the N22 is idle.
 * - A key press wakes the chip up, and that key's GPIO interrupt still comes after the wake-up.
 *
 * Only the D25 drives the peripherals. On the N22, every tlk_gpio and tlk_pm call is a request that
 * the D25 carries out (tlk_remote).
 *
 * After the sleep the N22 either continues where it stopped, or - after a suspend that powered it
 * down - starts again from main(). README.md, "Sleep modes", has the details.
 */

#include "api/include/tlk_sleep.h"
#include "common/include/tlk_utils.h"
#include "core/include/tlk_core.h"
#include "core/include/tlk_gpio.h"
#include "core/include/tlk_pm.h"
#include "properties/tlk_chip.h"

#if TLK_IS_DISABLED(CONFIG_TLK_PM_MULTICORE_DEMO)
#error "pm_multicore_demo needs a multi-core SoC with the N22 enabled (TL322X, APP_D25 and APP_N22)"
#endif

#if !UNISDK_CHIP_CPU_MASTER
#include "core/include/tlk_swi.h"
#else
#include "core/include/tlk_mtimer.h"
#include "properties/tlk_mtimer.h"
#endif

/* ==== Settings ==== */

#if !UNISDK_CHIP_CPU_MASTER
#define DEMO_KEY_PORT PINMUX_KEY_1_PORT
#define DEMO_KEY_PIN  PINMUX_KEY_1_PIN
#define DEMO_LED_PORT PINMUX_LED_2_PORT
#define DEMO_LED_PIN  PINMUX_LED_2_PIN
#else
#define DEMO_KEY_PORT PINMUX_KEY_0_PORT
#define DEMO_KEY_PIN  PINMUX_KEY_0_PIN
#define DEMO_LED_PORT PINMUX_LED_1_PORT
#define DEMO_LED_PIN  PINMUX_LED_1_PIN
#endif

/*
 * The sleep mode is chosen on the D25 (CONFIG_TLK_PM_MULTICORE_DEMO_SLEEP). The N22 passes a mode
 * too, but it is ignored: the N22 only reports that it is idle, and the chip sleeps in the D25's
 * mode.
 */
#if !UNISDK_CHIP_CPU_MASTER || TLK_IS_ENABLED(CONFIG_TLK_PM_MULTICORE_DEMO_SLEEP_SUSPEND)
#define DEMO_SLEEP_MODE TLK_PM_SLEEP_MODE_SUSPEND
#else
#define DEMO_SLEEP_MODE TLK_PM_SLEEP_MODE_DEEP_RETENTION
#endif

/* How often a held key is checked for its release, and how long the D25 waits for the N22. */
#define DEMO_POLL_MS 20

/* ==== The key ==== */

/*
 * main() sets the key up twice:
 * - as a GPIO interrupt on its rising edge, for a press while the chip is awake;
 * - as a pad wake-up source on its high level, for a press while the chip sleeps.
 *
 * A press during a sleep wakes the chip up, and the same GPIO interrupt still comes after the
 * wake-up: the D25's PM driver latches the edge (tl322x_pm_wakeup.c), and for the N22's key the D25
 * forwards the interrupt to it (core/multicore/src/tlk_remote_wakeup.c). So demo_key_cb() runs once
 * per press, whether the chip was asleep or not.
 *
 * A pad wake-up is a level, not an edge: while the key is held it would wake the chip up again at
 * once. So after a press main() turns this core's key wake-up off until the key is released
 * (demo_wait_for_key_release()). Until then demo_key_held also makes the callback ignore the key's
 * bounces.
 */
static volatile bool demo_key_held; /* set by demo_key_cb(), cleared once the key is released */
static bool          demo_led_on;

/* What a press does: toggle the LED. */
static void demo_key_pressed(void)
{
    demo_led_on = !demo_led_on;
    tlk_gpio_pin_write(DEMO_LED_PORT, DEMO_LED_PIN, demo_led_on);
}

/*
 * The key's GPIO interrupt callback.
 * - D25: it runs in the GPIO interrupt and handles the press right there.
 * - N22: it runs in the mailbox interrupt, because the D25 forwards the GPIO interrupt over the
 *   mailbox. It can't make tlk_gpio calls there: each waits for the D25's answer, which comes
 *   over the same mailbox. So it raises the N22's software interrupt (SWI), which handles the
 *   press right after the mailbox interrupt returns.
 */
static void demo_key_cb(enum tlk_gpio_port port, enum tlk_gpio_pin pin)
{
    (void) port;
    (void) pin;

    if (demo_key_held)
    {
        return; /* a bounce of the press being handled */
    }
    demo_key_held = true;

#if !UNISDK_CHIP_CPU_MASTER
    tlk_swi_set_pending(); /* -> demo_key_pressed() */
#else
    demo_key_pressed();
#endif
}

static struct tlk_gpio_irq_callback demo_key_callback = {.handler = demo_key_cb,
                                                         .pin     = DEMO_KEY_PIN};

/* ==== Sleeping ==== */

/*
 * tlk_pm_sleep() doesn't always put the chip to sleep: it returns at once with another status when
 * the N22 is still busy, a wake-up source is already active, etc.
 */
static bool demo_slept(enum tlk_pm_sleep_status status)
{
    return status == TLK_PM_SLEEP_OK || status == TLK_PM_SLEEP_SUSPEND_FALLBACK;
}

/*
 * A timed sleep in the demo's mode. If the chip can't sleep, tlk_api_sleep() instead: it tries the
 * chip sleep again and otherwise waits in WFI for the time left.
 */
static void demo_sleep_ms(uint32_t ms)
{
    if (!demo_slept(TLK_PM_SLEEP_MS(DEMO_SLEEP_MODE, ms)))
    {
        tlk_api_sleep(ms);
    }
}

#if UNISDK_CHIP_CPU_MASTER
/*
 * D25: wait in WFI until any interrupt, at most ms.
 *
 * Used when the chip couldn't sleep because the N22 is still busy - e.g. it has just started
 * again after the last sleep. The N22 rings the mailbox doorbell once it is idle, which ends the
 * wait; the mtimer ends it if the doorbell already came.
 *
 * Not a timed chip sleep: that sleep would restart the N22 again after it, the next try would find
 * the N22 busy again, and so on - the chip would wake up every few tens of ms.
 */
static void demo_wait_ms(uint32_t ms)
{
    uint32_t irq = tlk_core_interrupt_disable();

    tlk_mtimer_set_mtime_compare(tlk_mtimer_get_mtime() +
                                 (uint64_t) ms * UNISDK_MTIMER_CYCLES_PER_SECOND / 1000u);
    tlk_mtimer_irq_enable();

    /* With the interrupts off, an interrupt still ends the WFI; it is taken after the restore. */
    __asm__ volatile("wfi");

    tlk_mtimer_irq_disable();
    tlk_core_interrupt_restore(irq);
}
#else
/* N22: its tlk_pm_sleep() was refused: a short timed sleep instead. */
#define demo_wait_ms(ms) demo_sleep_ms(ms)
#endif

/*
 * Sleep with no timer wake-up (UINT32_MAX ticks), until a key press.
 * - D25: puts the chip to sleep once the N22 is idle, returns after the wake-up.
 * - N22: idle until one of its interrupts, or until the chip's sleep is over.
 */
static void demo_sleep_until_key(void)
{
    struct tlk_pm_sleep_tick forever = TLK_PM_SLEEP_MS_TICKS(1);

    forever.ticks = UINT32_MAX;

    enum tlk_pm_sleep_status status = tlk_pm_sleep(DEMO_SLEEP_MODE, forever);
    if (!demo_slept(status))
    {
        demo_wait_ms(DEMO_POLL_MS);
    }
}

/* After a press: the key's wake-up off until it's released (timed sleeps meanwhile), then on. */
static void demo_wait_for_key_release(void)
{
    /* Only this core's wake-up sources: the other core's key still wakes the chip up. */
    tlk_pm_clear_wakeup_sources();

    while (tlk_gpio_pin_read(DEMO_KEY_PORT, DEMO_KEY_PIN))
    {
        demo_sleep_ms(DEMO_POLL_MS);
    }

    tlk_pm_set_gpio_wakeup(DEMO_KEY_PORT, DEMO_KEY_PIN, TLK_PM_GPIO_WAKEUP_LEVEL_HIGH);
    demo_key_held = false;
}

/* ==== main() ==== */

int main(void)
{
    /* N22: after a suspend that powered it down, it starts here again. */
#if UNISDK_CHIP_CPU_MASTER
    /* KEY2: the high side of both keys. A pull, not an output: it holds in deep retention. */
    tlk_gpio_configure(PINMUX_KEY_2_PORT, PINMUX_KEY_2_PIN, TLK_GPIO_INPUT_PULL_UP);
#endif

    tlk_gpio_configure(DEMO_LED_PORT, DEMO_LED_PIN, TLK_GPIO_OUTPUT);
    tlk_gpio_pin_write(DEMO_LED_PORT, DEMO_LED_PIN, demo_led_on);
    tlk_gpio_configure(DEMO_KEY_PORT, DEMO_KEY_PIN, TLK_GPIO_INPUT_PULL_DOWN);

    /* The key: a GPIO interrupt on its rising edge and a wake-up on its high level. */
    tlk_gpio_irq_add_callback(DEMO_KEY_PORT, &demo_key_callback);
    tlk_gpio_irq_configure(DEMO_KEY_PORT, DEMO_KEY_PIN, TLK_GPIO_INTR_RISING_EDGE);
    tlk_pm_set_gpio_wakeup(DEMO_KEY_PORT, DEMO_KEY_PIN, TLK_PM_GPIO_WAKEUP_LEVEL_HIGH);

#if !UNISDK_CHIP_CPU_MASTER
    tlk_swi_register_callback(demo_key_pressed);
    tlk_swi_interrupt_enable();
#endif
    tlk_core_interrupt_enable();

    while (1)
    {
        if (demo_key_held)
        {
            demo_wait_for_key_release();
        }
        else
        {
            demo_sleep_until_key();
        }
    }
}
