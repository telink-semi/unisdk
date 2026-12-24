# Multi-core Power Management (PM) Sample

## Overview
This sample runs on both cores of a multi-core SoC (TL322X: D25 + N22) at
once and shows how the two cores share the chip's sleep:

- **The N22 acts like a hardware thread of the D25.** Its `tlk_pm_sleep()`
  only marks it idle in the shared memory. Only the D25 puts the chip to
  sleep, and only while the N22 is idle.
- **A sleep with no timer wake-up.** Both cores sleep until a key press
  wakes the chip up.
- **A key wake-up still raises the key's GPIO interrupt**, on the core that
  owns the key, even though the edge itself happened while the chip slept.
- **What happens to the N22 across a sleep**: it continues where it stopped,
  or has a cold start - depending on the sleep mode (see "Sleep modes").

Only the D25 drives the peripherals. Every N22 call to `tlk_gpio` or `tlk_pm`
is a request to the D25 over the remote protocol (`tlk_remote`).

## Keys and LEDs

| Core | Key: GPIO IRQ (rising) + wake-up (high) | LED toggled per press |
|------|-----------------------------------------|-----------------------|
| D25  | KEY0                                    | LED1                  |
| N22  | KEY1                                    | LED2                  |

KEY2 is pulled up by the D25: pressing a key connects KEY2 to KEY0 / KEY1,
which are pulled down. It is a pull, not an output, so it holds in deep
retention.

## How it works

Everything is in `main.c`. `main()` sets the key up and then loops between
two steps:
- `demo_sleep_until_key()`: sleep with no timer until a key press;
- `demo_wait_for_key_release()`: after a press, the key's wake-up is off
  (a held key would wake the chip up again at once) and the key is checked
  every 20 ms with a timed sleep until it is released.

Each key is both a GPIO interrupt (rising edge) and a pad wake-up source
(high level). The edge is lost while the chip sleeps, so it is caught at the
wake-up:

- **Latched at the earliest moment.** The first thing the D25 runs after the
  wake-up (before its context, clocks and drivers are restored) reads the
  wake-up pins. The ones at their wake level are latched as pending edges and
  delivered once the restore is done, even if the key is released by then.
- **D25 (KEY0):** its GPIO interrupt handler takes the latched edge and
  toggles LED1.
- **N22 (KEY1):** after the wake-up the D25 forwards the interrupt to the N22
  (`TLK_GPIO_REMOTE_IRQ`). The N22's GPIO callback runs in its mailbox
  interrupt, where it can't wait for the D25's answer to a `tlk_gpio` call.
  So it raises the N22's software interrupt (SWI), and the SWI handler
  toggles LED2 through the D25.

A press while the chip is awake comes through the same handlers, without the
sleep.

If the chip can't sleep because the N22 is still busy, the D25 waits in WFI
until the N22 rings the mailbox doorbell (it is idle), at most 20 ms, and
tries again.

## Building

Give the sample to both cores: `APP_N22` also turns the N22 on. One build makes
both images; flash both of them:

```
make cmake SOC_SERIES=TL322X BOARD=TL322X_EVK APP=samples/pm_multicore_demo APP_N22=samples/pm_multicore_demo
make build
```

The sample builds only with the N22 on (`TLK_CPU_N22`). It has no
`ci/` configs, so the CI sample build (which builds every sample for every
SoC) skips it.

## Sleep modes (`CONFIG_TLK_PM_MULTICORE_DEMO_SLEEP`, D25)

The N22 image is the same for every mode: its `tlk_pm_sleep()` only says it
is idle, and the D25's mode applies. `prj.conf` shows the lines to add for a
suspend.

| D25 options | The chip | The N22 |
|-------------|----------|---------|
| `TLK_PM_MULTICORE_DEMO_SLEEP_DEEP_RETENTION` (default) | powered down, SRAM kept; the D25 reboots into its saved context | held in reset, restarted into its saved context |
| `TLK_PM_MULTICORE_DEMO_SLEEP_SUSPEND` + `TLK_PM_N22_SUSPEND_POWER_DOWN` (default) | clocks stopped, the D25 and its peripherals kept | its baseband power domain off, held in reset; a cold start after the wake-up, as in the vendor PM demo: `main()` again, nothing of its state kept |
| `TLK_PM_MULTICORE_DEMO_SLEEP_SUSPEND` + `TLK_PM_N22_SUSPEND_KEEP` | clocks stopped, the D25 and its peripherals kept | its domain stays powered: it stops with the clocks in its idle; the D25 rings its doorbell after the wake-up and it goes on, its mtimer moved forward |

With `TLK_PM_N22_SUSPEND_POWER_DOWN` the N22 has a cold start after every
suspend: its `main()` turns LED2 off again. It isn't running yet when the D25
handles the wake-up, so the press that woke the chip doesn't reach the N22 as
a KEY1 interrupt - only the next ones, while it's awake, do.

`TLK_PM_N22_SUSPEND_POWER_DOWN` gives the lower suspend current;
`TLK_PM_N22_SUSPEND_KEEP` the faster N22 wake-up and its state kept (no
restart, no re-initialization of its interrupt controller and mailbox).

A deep sleep without retention reboots both cores, so the N22 starts over.

## Checking it

1. After the start no LED changes: the chip is asleep. The current should
   drop to the sleep mode's level.
2. Press KEY0 (bridge KEY2-KEY0) briefly: LED1 toggles.
3. Press KEY1 (bridge KEY2-KEY1) briefly: LED2 toggles. With
   `TLK_PM_N22_SUSPEND_POWER_DOWN` the N22 restarts on every wake-up and
   turns LED2 off, so KEY1 shows nothing unless the chip is kept awake
   (hold KEY0, then press KEY1).
4. Hold a key: its LED toggles once. Its wake-up is off until you release it.

The current should only rise during a press: a periodic rise with no key
pressed means the chip wakes up without a reason.
