# MCUboot Bootloader Sample
## Overview
This example builds MCUboot as the bootloader stage: it validates and jumps to the signed application in Slot 0, and can optionally provide a way to upload new images without a debugger:

- MCUboot serial recovery (`boot_serial`) over UART or USB CDC ACM.
- USB mass-storage DFU: the bootloader appears as a disk and a signed image is copied onto it.

This sample shows:
- Bootloader startup and handoff to the application.
- Board-specific DFU-entry detection and recovery transport setup.
- UART or USB CDC ACM serial recovery transport configuration for `boot_serial`.
- USB mass-storage DFU for drag-and-drop firmware updates.

## How It Works

### Initialization
1. **Global interrupts** are enabled via `tlk_core_interrupt_enable()`.
2. **Debug UART0** is configured if `CONFIG_TLK_DEBUG_LOG_INTERFACE_UART` is enabled, so bootloader log messages are visible.
3. `tlk_mcuboot_run()` is called, handing control to the bootloader core.

### Boot Sequence (`tlk_mcuboot_run`)
1. Logs startup and warns if the development signing key is in use (see `modules/mcuboot/port/tlk_mcuboot_keys.c`).
2. Initializes the crypto backend used for signature verification.
3. If USB MSC DFU is enabled, the bootloader may serve a mass-storage disk first (see [USB MSC DFU Entry](#usb-msc-dfu-entry)).
4. If recovery was requested (see [DFU-Entry Detection](#dfu-entry-detection)), it enters serial recovery over the transport selected in Kconfig and stays there until reset.
5. Otherwise, `boot_go()` validates the images in Slot 0/Slot 1 and the sample jumps to the result. If no valid image is found, the bootloader logs an error and halts.

### DFU-Entry Detection
`tlk_mcuboot_recovery_requested()` in `main.c` is checked **once, at boot, before `boot_go()` runs**, and enters recovery if *either* of two independent triggers fires:

- **Button**: the `KEY_0` button must be held through power-up/reset, not pressed after the app has already booted -- a 30 ms debounce confirms the press.
- **Magic word**: an application running under `CONFIG_TLK_MCUBOOT_MODE_APP` can request recovery in software by calling `tlk_mcuboot_request_recovery()` (declared in `modules/mcuboot/include/tlk_mcuboot_recovery.h`) and then resetting. This writes a magic/inverted-magic pair to a small fixed-address RAM mailbox (`.boot_mailbox`, carved out of the top of physical IRAM in `flash_boot.link`, independent of PM retention settings) that survives a warm reset. `tlk_mcuboot_recovery_mailbox_pending()` checks and consumes it on the bootloader side -- the request is one-shot, so a normal reset afterward boots the application again.

When recovery is entered (by either trigger), `tlk_mcuboot_prepare_recovery()` turns on `LED1` as a visual indicator. With the UART transport it also configures the recovery UART (`RECOVERY_UART_TX_PORT`/`PIN` = PC4, `RECOVERY_UART_RX_PORT`/`PIN` = PC5) at 115200 baud on the `tlk_uart_module` selected by `CONFIG_TLK_MCUBOOT_SERIAL_UART`. With the USB transport, the device enumerates as a CDC ACM virtual COM port instead — no extra pin setup is needed, `tlk_mcuboot_serial_usb_init()` brings up the USB stack directly.

### USB MSC DFU Entry
Applies only with `CONFIG_TLK_MCUBOOT_USB_MSC_DFU`. Unlike serial recovery, it can start without any trigger:

- **No bootable firmware**: the disk is served automatically.
- **Bootable firmware present**: the disk is served only on the same button or magic-word request that enters serial recovery.

## Configuration Options
This sample uses the following configuration settings:

`CONFIG_TLK_MCUBOOT_SERIAL_RECOVERY`
Compiles in `boot_serial` and enables serial recovery, including both DFU-entry detection mechanisms (`KEY_0` and the `tlk_mcuboot_request_recovery()` mailbox). Disabled by default — without it, the sample only boots the application.

`CONFIG_TLK_MCUBOOT_SERIAL_TRANSPORT_UART` / `CONFIG_TLK_MCUBOOT_SERIAL_TRANSPORT_USB`
Selects which transport carries the recovery console (default: UART). Only one can be active at a time.

`CONFIG_TLK_MCUBOOT_SERIAL_UART`
UART transport only. Selects which `tlk_uart_module` carries the recovery console (default `TLK_UART0`). The corresponding `TLK_UARTx` must be enabled.

For USB transport, device descriptor fields come from the TinyUSB "Device parameters" Kconfig menu (`CONFIG_TLK_USB_VENDOR_ID`, `CONFIG_TLK_USB_PRODUCT_ID`, `CONFIG_TLK_USB_DEVICE_MANUFACTURER`, etc.); CDC endpoint addresses and buffer sizes come from "CDC ACM settings" (`CONFIG_TLK_USB_CDC_NOTIF_EP`, `CONFIG_TLK_USB_CDC_OUT_EP`, `CONFIG_TLK_USB_CDC_IN_EP`, `CONFIG_TLK_USB_CDC_RX_BUF_SIZE`, `CONFIG_TLK_USB_CDC_TX_BUF_SIZE`).

`CONFIG_TLK_MCUBOOT_USB_MSC_DFU`
Enumerates the bootloader as a USB mass-storage disk for drag-and-drop image updates. Mutually exclusive with `CONFIG_TLK_MCUBOOT_SERIAL_TRANSPORT_USB`. Entered automatically when no bootable firmware is available, otherwise only with the DFU-entry button held through reset.

`CONFIG_TLK_MCUBOOT_USB_MSC_DFU_FILENAME` / `CONFIG_TLK_MCUBOOT_USB_MSC_DFU_TIMEOUT_MS`
Placeholder 8.3 file name shown on the disk (default `FIRMWARE.BIN`) and the enumeration timeout before the normal boot continues (default 5000 ms).

`CONFIG_TLK_MCUBOOT_PRODUCTION_KEY`
Silences the development-key warning once the public key in `modules/mcuboot/port/tlk_mcuboot_keys.c` has been replaced with a real release key.

`CONFIG_TLK_MCUBOOT_BOOTLOADER_SIZE`, `CONFIG_TLK_MCUBOOT_HEADER_SIZE`, `CONFIG_TLK_MCUBOOT_SLOT_SIZE`, `CONFIG_TLK_MCUBOOT_SCRATCH_SIZE`
Flash partition layout; must match the values used when signing the application image (see below).

## Signing an Application Image
An application built with `CONFIG_TLK_MCUBOOT_MODE_APP` is linked with space reserved for the MCUboot header, but still needs to be signed with `imgtool` before the bootloader will accept it:

```
imgtool sign \
    --header-size   <CONFIG_TLK_MCUBOOT_HEADER_SIZE> \
    --pad-header \
    --slot-size     <CONFIG_TLK_MCUBOOT_SLOT_SIZE> \
    --version       1.0.0 \
    --key           <path-to-signing-key>.pem \
    app.bin app_signed.bin
```

Concrete example using the Kconfig defaults (`CONFIG_TLK_MCUBOOT_HEADER_SIZE=0x200`, `CONFIG_TLK_MCUBOOT_SLOT_SIZE=0xB0000`):

```bash
imgtool sign \
    --header-size   0x200 \
    --pad-header \
    --slot-size     0xB0000 \
    --version       1.0.0 \
    --key           my-release-key.pem \
    app.bin app_signed.bin
```

The SDK's development private key (matching the public key baked into `modules/mcuboot/port/tlk_mcuboot_keys.c`) ships with the SDK docs, not in this repo — `*.pem` is git-ignored on purpose. For local testing without it, or before release, generate your own pair, matching `modules/mcuboot/port/tlk_mcuboot_keys.c`'s own instructions:

```bash
imgtool keygen -k my-release-key.pem -t ecdsa-p256
imgtool getpub -k my-release-key.pem
```

Copy the printed public key bytes into `mcuboot_dev_ec256_pub_key[]` in `modules/mcuboot/port/tlk_mcuboot_keys.c`, then set `CONFIG_TLK_MCUBOOT_PRODUCTION_KEY` and sign with `--key my-release-key.pem` as above.

## Testing Serial Recovery (DFU)
1. Build and flash this sample with `CONFIG_TLK_MCUBOOT_SERIAL_RECOVERY=y` and the desired transport (`CONFIG_TLK_MCUBOOT_SERIAL_TRANSPORT_UART` or `CONFIG_TLK_MCUBOOT_SERIAL_TRANSPORT_USB`).
2. Enter recovery mode by either trigger — `LED1` turns on once recovery mode is entered:
   - Hold `KEY_0` down **through power-up or reset**.
   - Or, from an app built with `CONFIG_TLK_MCUBOOT_MODE_APP`, call `tlk_mcuboot_request_recovery()` and reset — the bootloader picks up the mailbox flag on the next boot.
3. Connect to `boot_serial` and use an `mcumgr`-compatible client:
   - UART transport: connect to the recovery UART pins at 115200 baud.
   - USB transport: plug in the board — it enumerates as a CDC ACM virtual COM port — and connect to that port at any baud rate (ignored by CDC ACM).
4. Interact with `boot_serial`, e.g.:
   - `image list` — list images currently in the slots.
   - `image upload` — upload a signed image. By default this targets the **primary** slot; pass the client's image-index flag (e.g. `-n 2`) to target the secondary slot for a normal test/confirm upgrade flow.
   - `image test` / `reset` / `image confirm` — mark the uploaded image for one-time boot or permanent confirmation.

Example session with the `mcumgr` CLI, UART transport (Windows `COM5`; on Linux/macOS use e.g. `/dev/ttyUSB0`):

```bash
mcumgr --conntype serial --connstring "dev=COM5,baud=115200" image list

# Upload to the secondary slot (-n 2) for a normal test/confirm upgrade
mcumgr --conntype serial --connstring "dev=COM5,baud=115200" image upload app_signed.bin -n 2

# Hash comes from the "image list" output above
mcumgr --conntype serial --connstring "dev=COM5,baud=115200" image test <image-hash>

mcumgr --conntype serial --connstring "dev=COM5,baud=115200" reset

# After reboot, once the new image is confirmed running correctly:
mcumgr --conntype serial --connstring "dev=COM5,baud=115200" image confirm
```

Same session over the USB transport — only the port changes (Windows: the `COM` port assigned to the CDC ACM device; Linux/macOS: e.g. `/dev/ttyACM0`). The baud rate is required by the CLI syntax but ignored by CDC ACM:

```bash
mcumgr --conntype serial --connstring "dev=COM7,baud=115200" image list
mcumgr --conntype serial --connstring "dev=COM7,baud=115200" image upload app_signed.bin -n 2
mcumgr --conntype serial --connstring "dev=COM7,baud=115200" image test <image-hash>
mcumgr --conntype serial --connstring "dev=COM7,baud=115200" reset
mcumgr --conntype serial --connstring "dev=COM7,baud=115200" image confirm
```

## Testing USB MSC DFU
1. Build and flash this sample with `CONFIG_TLK_MCUBOOT_USB_MSC_DFU=y`.
2. Connect the board over USB. With an empty device the disk appears right away; otherwise hold `KEY_0` **through power-up or reset**. The USB cable must already be connected at reset, because the disk is offered only for `CONFIG_TLK_MCUBOOT_USB_MSC_DFU_TIMEOUT_MS` unless a host mounts it.
3. Copy a signed MCUboot image (for example `app_signed.bin`) onto the disk. The destination file name does not matter.
4. Wait for the copy to finish. The bootloader validates the upload and marks it pending, but does not reset by itself. Invalid uploads are logged and rejected, so the copy can be retried.
5. Reset or power-cycle the board. MCUboot applies the pending image on the next boot.

### Limitations
- FAT12 only; the firmware file must be stored contiguously.
- The disk is meant for firmware updates only, not general storage.
- Cannot be used together with the USB CDC ACM transport.
- The USB cable must be connected before reset: the disk is offered only for `CONFIG_TLK_MCUBOOT_USB_MSC_DFU_TIMEOUT_MS` unless a host mounts it.
- Adds about 3 KB of static RAM; check the budget on chips with small RAM.
