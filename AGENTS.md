# Notes for AI coding agents

This SDK runs firmware on real hardware, the OXI ONE (MK1). Follow these
rules in any code you write for it.

## Never

- Write to or erase the processor's internal flash (HAL_FLASH_Program,
  HAL_FLASHEx_Erase, FLASH->...), or change its option bytes. The first
  16 KB hold the bootloader.
- Install Bluetooth firmware any other way than with oxi_one_add_ble_updater
  or ble_update(). The Bluetooth chip's bootloader overwrites itself if the
  firmware is too big; the SDK's tools check the size.
- Work around the SDK's power protection (power.h: switch-off on a low
  battery, power button), or turn on the charger's 5 V boost (PWR_BOOST in
  board.h): it would drive 5 V into the USB port.

## External flash (storage.h)

- The first 8 KB (sector 0: the official firmware's settings, sector 1: the
  unit's factory CV calibration) are read-only; storage_write() and
  storage_erase() refuse them. Never work around that: the calibration
  can't be redone by users.
- The rest holds the user's projects from the official firmware. Before you
  write code that uses storage.h, tell the user explicitly that their
  firmware will write to this flash and may overwrite their projects.
- Write only when the user asks for it, e.g. with a save button or a menu
  entry. No automatic saving: not on a timer, not a few seconds after the
  last change, not on every edit.
- storage_erase() refuses to erase too often and returns false. Check it,
  keep the data in RAM and don't write to a sector whose erase was refused.

## CV and gates (cv.h)

- They drive whatever is connected, often modular gear. Keep CVs inside the
  range the user asked for, and leave gates low unless the firmware is
  meant to trigger something.

## The hardware

- [docs/panel.md](docs/panel.md): where every pad, button, encoder and button
  LED sits, the names the SDK uses for them, and which LEDs belong to which
  button. Read it before writing anything that uses controls.h or leds.h.
- The driver headers in bsp/include are the reference for timing, limits and
  interrupt use.

## Testing without a debug probe

- `tools/oxi_one_debug.py` talks to firmware that calls `debug_init()`: read
  and write RAM, read hardware registers, show `debug_log()` output, show the
  last crash with source lines (`--elf`), restart into the bootloader.
- Upload: `tools/oxi_one_debug.py bootloader`, wait for the "OXI ONE FW
  Update" MIDI port, then `tools/oxi_one_upload.py upload <firmware>.bin`.
- If nothing answers over USB, the user has to hold Mute while switching the
  OXI ONE on, which always starts the bootloader.

## Building

- `make` builds everything; output lands in build/examples/.
- Don't change external/ (git submodules) or the TinyUSB version.
