---
name: capturing-screenshots
description: Automates capturing PNG screenshots of cpa-remote screens over the USB-C serial port from M5Stack Cardputer-Adv. Trigger: /capturing-screenshots, "capture screenshots", "take screenshot", "screenshot device", "update screenshots".
---

# Capturing Screenshots

Capture pixel-exact PNG screenshots of `cpa-remote` directly from the Cardputer-Adv `M5Canvas` framebuffer over USB-C serial.

## Prerequisites

- M5Stack Cardputer-Adv connected over USB-C and powered on.
- Latest firmware flashed (`task flash`).
- No active serial monitor holding the port open.
- `uv` installed on the host.

## Usage

```bash
# Capture all 8 screens into screenshots/ and restore launcher
task screenshots

# Explicit serial port and 2x nearest-neighbor scaling
task screenshots -- --port /dev/ttyACM0 --scale 2

# Capture only the currently displayed screen
task screenshots -- --current -o screenshots/current.png

# Capture specific screen targets
task screenshots -- --screen launcher --screen settings
```

## Generated Files

Default capture writes:

- `screenshots/launcher.png`
- `screenshots/remote.png`
- `screenshots/ble_remote.png`
- `screenshots/ble_type.png`
- `screenshots/settings.png`
- `screenshots/wifi.png`
- `screenshots/wifi_manual.png`
- `screenshots/ir_learn.png`

## Serial Protocol

Commands are multiplexed cleanly alongside Improv Wi-Fi serial provisioning (`include/screenshot_utils.h` + `src/wifi_manager.cpp`):

- `CPA:PING` → `CPA_OK PONG`
- `CPA:SCREEN <target>` → `CPA_OK SCREEN <target>` (`launcher`, `remote`, `ble`, `ble_type`, `settings`, `wifi`, `wifi_manual`, `ir_learn`, or `device <N>`)
- `CPA:SCREENSHOT` → `CPA_SCR_BEGIN <w> <h> RGB888 <bytes>` + raw RGB888 rows + `CPA_SCR_END <crc32_hex>`

## Updating README.md

After capturing updated screenshots, reference them in [README.md](../../../README.md) inside a Screenshots section using a Markdown/HTML table or standard Markdown image links.
