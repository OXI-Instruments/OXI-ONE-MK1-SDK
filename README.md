# OXI ONE (MK1) SDK

## Disclaimer

This SDK is provided as is, without warranty of any kind. Firmware built with
it has full control of the OXI ONE's hardware. OXI Instruments does not
provide support for custom firmware and is not liable for damage it causes.
You can always go back to the official firmware through bootloader mode.

- **Writing to the processor's internal flash is strongly discouraged.** It
  holds the bootloader.
- **Excessive writing to the external flash (`storage.h`) can damage it, and
  it holds your projects from the official firmware.** Only write when the
  user asks for it, e.g. by saving, never automatically or on a timer. The
  SDK refuses erases that come too often, and it never writes the sectors
  with the official settings and the unit's factory CV calibration.
- **CV and gate outputs drive whatever is connected.** Check what a voltage
  does to the connected gear before sending it.
- **Only install Bluetooth firmware with the SDK's own tools.** The Bluetooth
  chip's bootloader overwrites itself if the firmware it receives is too big,
  and the SDK's tools refuse such files.

If you use an AI coding assistant, it finds these rules in
[AGENTS.md](AGENTS.md).

Write your own firmware for the [OXI ONE](https://oxiinstruments.com) (MK1)
sequencer.

The SDK gives you small C drivers for the OXI ONE's hardware, a build system,
and startup code that works with the OXI ONE's built-in bootloader, so custom
firmware can be installed over USB like an official update and swapped back
at any time. It also brings a debugger that works over USB, without a debug
probe.

This SDK is for the OXI ONE MK1 only. The MKII has different hardware.

## Requirements

- [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) (`arm-none-eabi-gcc` on your `PATH`, or set `ARM_TOOLCHAIN_DIR`)
- CMake 3.20+
- Git
- Python 3, plus `pip install -r tools/requirements.txt` for uploading and debugging

## Build

```sh
git clone --recursive https://github.com/OXI-Instruments/OXI-ONE-MK1-SDK.git
cd OXI-ONE-MK1-SDK
make
```

Output lands in `build/examples/`: `pads.elf`, `pads.bin` (the raw image),
`pads.syx` (the update file) and `pads.hex` (for SWD probes).

The submodules are pinned to the versions the SDK is tested with. Without git
(for example a ZIP download), clone them into `external/` at these versions:

| Folder | Repository | Version |
|---|---|---|
| `external/tinyusb` | hathach/tinyusb | tag `0.21.0` |
| `external/cmsis_core` | STMicroelectronics/cmsis_core | tag `v5.9.0_20250520` |
| `external/cmsis_device_f4` | STMicroelectronics/cmsis_device_f4 | tag `v2.6.9` |
| `external/stm32f4xx_hal_driver` | STMicroelectronics/stm32f4xx_hal_driver | tag `v1.8.5` |

Other TinyUSB versions are refused at configure time: the GD32 patch applies
to newer ones with offsets, but the result hangs during USB start-up.

## Your own firmware

```c
#include "controls.h"
#include "leds.h"
#include "system.h"

int main(void)
{
    system_init();
    leds_init();
    controls_init();

    for (;;) {
        for (int y = 0; y < LEDS_ROWS; y++) {
            for (int x = 0; x < LEDS_COLUMNS; x++) {
                leds_set(x, y, 0, pad_pressed(x, y) ? 50 : 0, 0);
            }
        }
        leds_show();
    }
}
```

In your `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.20)
set(CMAKE_TOOLCHAIN_FILE path/to/OXI-ONE-MK1-SDK/cmake/arm-none-eabi.cmake)
project(my_firmware C CXX ASM)

add_subdirectory(path/to/OXI-ONE-MK1-SDK oxi_one_sdk)
oxi_one_add_firmware(my_firmware main.c)
```

Every firmware shows up to the host (e.g. in a MIDI port picker) as "OXI ONE
Custom" unless you give it its own USB product name:

```cmake
oxi_one_add_firmware(my_firmware main.c USB_NAME "My Firmware")
```

macOS keeps showing the name it first saw for the OXI ONE's USB ID in Audio
MIDI Setup; remove the device there to see a new one.

[docs/panel.md](docs/panel.md) shows where every pad, button, encoder, LED
and jack is, and what the SDK calls it.

## Examples

| Example | Shows |
|---|---|
| `hello` | the smallest firmware: USB MIDI echo and the debug log |
| `pads` | pad LEDs, pads and function buttons with their LEDs |
| `display` | a frame buffer and text on the OLED, the encoders |
| `midi` | pads play notes, encoders send CCs, incoming MIDI listed |
| `storage` | a pad pattern saved to the external flash with Save |
| `cv_keyboard` | pads play CV 1 and gate 1 (1 V per octave) |
| `clock` | clock and start/stop out at a set tempo, clock in measured |
| `ble_midi` | Bluetooth MIDI, with its own firmware for the Bluetooth chip |

## Installing firmware

1. Put the OXI ONE in bootloader mode: with it switched off, hold **Mute**
   and switch it on. It appears as the USB MIDI device "OXI ONE FW Update".
2. Upload:

   ```sh
   cmake --build build --target pads-upload
   # or directly:
   python3 tools/oxi_one_upload.py upload build/examples/pads.bin
   ```

The OXI ONE restarts with the new firmware when the upload finishes.

Mute at power-on works whatever firmware is installed, even a broken one.
To go back to the official firmware, install the official update file the
same way. From your own firmware, `system_enter_bootloader()` restarts into
bootloader mode, e.g. from a menu entry.

`tools/oxi_one_upload.py syx` builds a `.syx` file without uploading it,
e.g. to share a release. Send it with `tools/oxi_one_upload.py upload` too:
general SysEx tools don't wait for the OXI ONE to confirm each page. Run
`tools/oxi_one_upload.py --help` for all options.

## Debugging without a debug probe

A firmware that calls `debug_init()` (`bsp/include/debug.h`) can be
inspected over USB with `tools/oxi_one_debug.py`:

```sh
python3 tools/oxi_one_debug.py info                     # chip, uptime, last reset
python3 tools/oxi_one_debug.py log                      # debug_log() output
python3 tools/oxi_one_debug.py --elf build/examples/hello.elf read32 uwTick
python3 tools/oxi_one_debug.py --elf build/examples/hello.elf crash
python3 tools/oxi_one_debug.py bootloader               # restart into the bootloader
```

It reads and writes memory (by address or variable name), reads hardware
registers, and shows the last crash with the source line it happened in.
A firmware that crashes three times in a row at start-up restarts into the
bootloader by itself. Use it during development only: anything connected
over USB can read the OXI ONE's memory while it runs.

## Power

The SDK always switches the OXI ONE off when the power button is held for
400 ms, and on battery when the battery stays below 2.9 V, as the official
firmware does. `power.h` reports the battery voltage and charge.

## Bluetooth chip

Bluetooth runs on a separate chip, a Nordic nRF52832, connected to the main
processor by a serial port (57600 baud) and two control lines. Its flash holds:

| Address | Contents | Replaceable |
|---|---|---|
| `0x00000` | Nordic MBR and S132 7.0.1 SoftDevice | no |
| `0x26000` | Bluetooth application | yes |
| `0x64000` | OXI's bootloader | no |

Your own Bluetooth application must be built with the nRF5 SDK 16.0.0 for
S132 7.0.1 and linked at `0x26000`. The SoftDevice can't be changed: the
bootloader only writes the application.

The chip is only reachable through the main processor, so the SDK installs
Bluetooth applications with a small updater firmware. In your CMakeLists.txt:

```cmake
oxi_one_add_ble_updater(ble_update path/to/your_app.hex)
```

This builds `ble_update`, which contains your application (`.hex`, `.bin`
from `0x26000`, or an OXI Bluetooth `.syx` update file). Install it like any
firmware. It writes the Bluetooth chip, shows the result, and on a press of
Shift restarts in bootloader mode so you can install your main firmware again.
Your own firmware can also call `ble_update()` directly.

> [!WARNING]
> **The Bluetooth chip's bootloader does not protect itself.** It writes the
> application wherever the data takes it. An application larger than 248 KB
> (`0x26000` up to `0x64000`) would overwrite the bootloader, and the chip
> could then only be repaired with a debug probe on the nRF52832 itself.
> The SDK's tools refuse such files. Don't install Bluetooth firmware any
> other way.

If an update is interrupted, the Bluetooth chip has no working application,
but its bootloader is intact: run the updater again.

## Hardware

| Part | Details |
|---|---|
| MCU | GigaDevice GD32F405RG (STM32F405 compatible), Cortex-M4F, 168 MHz |
| Memory | 496 KB flash for your app, 128 KB RAM, 64 KB CCM RAM |
| Controls | 16 x 8 pads, 32 function buttons and Mute, 4 push encoders |
| LEDs | 128 RGB LEDs under the pads (WS2812), 55 button label LEDs |
| Display | 128×64 monochrome OLED (SH1106-style controller) |
| MIDI | USB, TRS in, TRS out, Bluetooth (nRF52832) |
| CV | 8 CV outputs (-3 V to +5 V, factory calibrated), 8 gates (5 V or 10 V), CV in |
| Clock | clock and start/stop out, clock in |
| Storage | 8 MB SPI NOR flash, shared with the official firmware's data |
| Power | Li-ion battery, charged over USB |

The full pin map is in [`bsp/include/board.h`](bsp/include/board.h), the
panel and jacks in [docs/panel.md](docs/panel.md).

The OXI ONE uses a GD32F405, which runs ST's STM32F4 HAL unchanged with two
differences the SDK already handles: the first 512 KB of flash runs with zero
wait states, and the USARTs can invert their TX pin (used for the TRS MIDI
output).

## Layout

```
bsp/include/    driver headers (system.h, controls.h, leds.h, display.h,
                midi.h, cv.h, clock.h, storage.h, power.h, usb.h,
                ble_update.h, debug.h, board.h)
bsp/src/        driver implementations
bsp/platform/   linker script, HAL and TinyUSB configuration, TinyUSB patch for the GD32
cmake/          toolchain file and oxi_one_add_firmware()
docs/           the front panel and jacks
examples/       example firmware
tools/          oxi_one_upload.py, oxi_one_debug.py, oxi_one_ble_image.py, the Bluetooth updater
external/       ST CMSIS and HAL, TinyUSB (git submodules)
```

## License

The SDK is released under the [MIT License](LICENSE), except for the
third-party code below.

## Third-party code

`external/` contains STMicroelectronics' CMSIS and STM32F4 HAL and the
[TinyUSB](https://github.com/hathach/tinyusb) USB stack, fetched as git
submodules under their own licenses (Apache-2.0 / BSD-3-Clause / MIT).
`bsp/platform/stm32f4xx_hal_conf.h` is derived from ST's template.
`bsp/platform/tinyusb-gd32.patch` adapts TinyUSB's USB driver to the GD32's
USB core; the build applies it to copies, so the submodule stays unchanged.
`examples/common/font.h` is the public-domain X11 5x7 font.
`examples/ble_midi/nrf/sdk_config.h` and `ble_midi_nrf.ld` are based on
Nordic's nRF5 SDK and keep Nordic's licence (use with Nordic chips only); the
SDK itself is downloaded separately, see `examples/ble_midi/README.md`.
