---
name: lilygo-tdisplay-s3-pro-lr1121
description: Use for LilyGO T-Display S3 Pro LR1121 development on this Microsoft Surface Snapdragon setup, especially when creating or debugging VS Code/PlatformIO ESP32-S3 projects, configuring the board/display, building or uploading firmware, monitoring serial output, handling Windows-on-ARM Python/PlatformIO issues, or reusing the proven minimal smoke-test project setup.
---

# LilyGO T-Display S3 Pro LR1121

Use this skill when working on firmware for the LilyGO T-Display S3 Pro LR1121 in VS Code + PlatformIO on the Surface Snapdragon PC.

## Known-Good Environment

- Work from PowerShell on Windows.
- Prefer `py -3.12 -m platformio ...` for PlatformIO commands.
- Avoid plain `pio` on this machine unless its target Python is checked first. It has pointed at Python 3.14 ARM64, which installs PlatformIO Core but fails during ESP32 tool setup when `cryptography` builds from source without MSVC `link.exe`.
- Python launcher entries observed:
  - `3.14-arm64`: default ARM64 Python, problematic for PlatformIO ESP32 tools
  - `3.13-arm64`: also problematic for the same native wheel path
  - `3.12`: x64 Python under emulation, known-good for PlatformIO builds/uploads
- Board appeared as `COM6` with USB VID/PID `303A:1001` during the smoke test.

## Proven Commands

Build:

```powershell
py -3.12 -m platformio run
```

Upload to the observed board port:

```powershell
py -3.12 -m platformio run --target upload --upload-port COM6
```

Monitor serial:

```powershell
py -3.12 -m platformio device monitor --port COM6 --baud 115200
```

List devices:

```powershell
py -3.12 -m platformio device list
```

Use `scripts/check-env.ps1` from this skill or from a copied project to check VS Code, Python, PlatformIO, and COM ports.

## Project Defaults

Use these core PlatformIO settings for a minimal Arduino project:

```ini
[platformio]
default_envs = t-display-s3-pro-lr1121
boards_dir = boards

[env:t-display-s3-pro-lr1121]
platform = espressif32@6.12.0
board = T-Display-AMOLED
framework = arduino
upload_speed = 921600
monitor_speed = 115200
monitor_filters =
    default
    esp32_exception_decoder
build_flags =
    -DBOARD_HAS_PSRAM
    -DARDUINO_USB_CDC_ON_BOOT=1
    -DCORE_DEBUG_LEVEL=1
    -DDISABLE_ALL_LIBRARY_WARNINGS
lib_deps =
    moononournation/GFX Library for Arduino @ 1.3.7
```

Important: pin `GFX Library for Arduino` to `1.3.7`. Newer releases, such as `1.6.5`, expect ESP32 Arduino core 3.x headers like `esp32-hal-periman.h`; LilyGO's pinned PlatformIO stack currently uses Arduino ESP32 core 2.x through `espressif32@6.12.0`.

The custom board JSON should be named `boards/T-Display-AMOLED.json`. Use the copied template in `references/T-Display-AMOLED.json`.

## Firmware Smoke-Test Pattern

For a first project or a suspected environment issue, create a minimal sketch that verifies:

- USB CDC serial at `115200`
- ESP32-S3 chip identity and flash size
- PSRAM detected
- RM67162 AMOLED display init over QSPI
- display power pin `GPIO38`
- BOOT `GPIO0`, `GPIO12`, and `GPIO16` inputs if needed

Known display wiring from LilyGO Arduino_GFX example:

```cpp
Arduino_DataBus *bus = new Arduino_ESP32QSPI(
    6 /* CS */, 47 /* SCK */, 18 /* D0 */, 7 /* D1 */, 48 /* D2 */, 5 /* D3 */);
Arduino_GFX *gfx = new Arduino_RM67162(bus, 17 /* RST */, 0 /* rotation */);
```

Brightness command:

```cpp
bus->beginWrite();
bus->writeC8D8(0x51, value);
bus->endWrite();
```

Set `GPIO38` high before display init:

```cpp
pinMode(38, OUTPUT);
digitalWrite(38, HIGH);
```

## Troubleshooting

If upload fails:

1. Confirm the board is visible with `py -3.12 -m platformio device list`.
2. Specify the upload port explicitly, for example `--upload-port COM6`.
3. If needed, enter bootloader mode: hold BOOT, tap RESET, release RESET, release BOOT, retry upload.
4. Lower `upload_speed` from `921600` to `460800` if uploads are flaky through a hub.

If serial monitor shows no output:

- Ensure baud is `115200`.
- Close lingering monitor processes before reopening the port.
- Reset the board after opening the monitor to catch startup logs.

If `cryptography` fails to build:

- Use `py -3.12 -m platformio ...`.
- Do not spend time debugging the ARM64 Python path unless there is a specific reason; it failed due to missing MSVC linker while building Rust/native dependencies.

## References

- Read `references/board-notes.md` when exact observed logs, board IDs, or source links are needed.
- Use `references/T-Display-AMOLED.json` when creating the custom PlatformIO board file.
- Use `scripts/scaffold-project.ps1` to copy the known-good minimal project files into a new empty repo.
- Use `scripts/check-env.ps1` to check local tools and serial ports.
