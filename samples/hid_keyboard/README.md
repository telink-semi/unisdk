# BLE HID Keyboard Sample

## Overview
The board acts as a Bluetooth LE keyboard (HID over GATT). Pair it with a PC,
press the button on the board, and it types a test string into whatever window
has focus on the PC.

This sample shows:
- An application-defined HID over GATT service (`hid_service.c`) with a keyboard report map.
- Sending key press/release Input Reports, in both Report and Boot protocol modes.
- Handling the LED Output Report from the host (Caps Lock).
- Legacy "Just Works" pairing, with bonds stored in flash through FlashDB.
- Sleeping between BLE events in deep retention or suspend, woken by the BLE timing or KEY0.

## How It Works

### HID service
`hid_service.c` defines the HID service GATT table itself and registers it with
`blc_gatts_addAttributeServiceGroup()`, instead of using the BLE host's HIDS profile, whose
report characteristics are fixed when the host library is built. It has Protocol Mode,
Boot Keyboard Input/Output, Report Map, HID Information, HID Control Point, one Input
Report and one Output Report (both Report ID 1), and includes the Battery Service.
Every characteristic needs an encrypted link, so the host pairs before it uses the service.

### Advertising
Connectable undirected advertising with the flags, the Keyboard appearance (0x03C1),
the HID service UUID (0x1812) and the device name `TLK HID Keyboard`.
Advertising restarts after every disconnection.

### Typing
- **LED0** is on while a paired host is connected over an encrypted link.
- Pressing **KEY0** types `APP_TEST_TEXT` (see `main.c`), followed by Enter when
  `CONFIG_TLK_HID_KEYBOARD_TEXT_ENTER` is set.
- Every character is sent as a key press report followed by a key release report,
  one report every `CONFIG_TLK_HID_KEYBOARD_KEY_INTERVAL_MS`. A report that cannot be
  queued is retried on the next interval.
- The button is ignored while no paired host is connected.
- **LED1** follows the host's Caps Lock state.

The EVK keys form a matrix: KEY2 is wired to VBAT (see Usage) and KEY0 is read with a
pull-down.

### Power management
With `CONFIG_TLK_PM`, the main loop follows the controller power-management contract
of `samples/ble_controller_demo`: once the BLE and application work is done it asks the
controller for its idle window (`tlk_ble_ll_pm_get_idle_time()`), sleeps through it with
`tlk_pm_sleep()` and reports the slept time with `tlk_ble_ll_pm_resume()`.
- The window is shortened to the BLE host's next SAL timer and, while typing, to the next
  key report. There is no sleep while the host has work pending or KEY0 is pressed or bouncing.
- One sleep mode is used, chosen by `CONFIG_TLK_HID_KEYBOARD_SLEEP_DEEP_RETENTION` (default) or `CONFIG_TLK_HID_KEYBOARD_SLEEP_SUSPEND`, so each can be tested on its own.
  The modes are never mixed: an idle window too short for the selected mode is not slept through.
- KEY0 is a wakeup source (high level), so a key press is seen while the chip sleeps. The key
  matrix must stay powered during the sleep, which a GPIO can't do reliably (its pad voltage
  isn't stable during the sleep), so KEY2 is fed from VBAT, as in `samples/pm_demo`.
- The LEDs are digital outputs, which deep retention doesn't keep: they go off while the chip
  sleeps and are restored on wakeup, so they look dimmed.
- Log lines are queued (`CONFIG_TLK_DEBUG_LOG_PRIO_QUEUED`) and sent at the end of the loop.

## Configuration Options
- `CONFIG_TLK_HID_KEYBOARD_TEXT_ENTER`: press Enter after the test text (default: y).
- `CONFIG_TLK_HID_KEYBOARD_KEY_INTERVAL_MS`: delay between key reports (default: 20 ms).
- `CONFIG_TLK_HID_KEYBOARD_SLEEP_DEEP_RETENTION` / `CONFIG_TLK_HID_KEYBOARD_SLEEP_SUSPEND`:
  the only sleep mode used between BLE events (default: deep retention).
- `APP_DEVICE_NAME`, `APP_TEST_TEXT` in `main.c`: advertised name (up to 16 characters)
  and test text (US layout; letters, digits, space and printable ASCII punctuation).

## Dependencies
- `ble_host`, and `ble_controller`, which `ble_host` declares in its `tlkpkg.yaml`.
- `flashdb` - stores the bonds (`CONFIG_TLK_FLASHDB`). Without it the bonds are lost, and
  Windows fails to re-encrypt the link with the keys it keeps.

In an application project, install `ble_host` (it brings `ble_controller`) and `flashdb`
with `registry_client.py install-module`. In an SDK source checkout they are submodules
(`git submodule update --init modules/ble_controller modules/ble_host modules/FlashDB`).

## Usage
1. Connect KEY_2 (KEY3 on the board markup) to VBAT on the back side of the board. The build
   prints a reminder (`#pragma message`).
2. Build and flash the sample, for example from an SDK source checkout:
   ```
   make APP=modules/ble_host/samples/hid_keyboard SOC_SERIES=TL721X SOC=TL7218X BOARD=TL7218X_EVK cmake build
   ```
3. On Windows, open **Settings > Bluetooth & devices > Add device > Bluetooth** and select
   `TLK HID Keyboard`. No PIN is needed.
4. Wait until LED0 turns on, put the cursor into a text editor and press KEY0.

## Limitations
- Pairing is legacy Just Works. LE Secure Connections needs ECDH and ECC key pairs in
  mbedtls, which the common `tlk_mbedtls_config.h` disables.
- One host connection at a time.
- The BLE host's SAL timers are not implemented in the unisdk port yet, so the SMP
  30-second pairing timeout is not enforced.
