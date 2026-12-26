---
name: flash-and-monitor
description: Flash cpa-remote firmware to M5Stack Cardputer-Adv over USB and monitor 115200 baud serial logs. Trigger: /flash-and-monitor, "flash cardputer", "upload firmware", "serial monitor".
---

# Flash and Monitor

Upload firmware to M5Stack Cardputer-Adv (`m5stack-stamps3`) and inspect USB CDC serial output.

## Commands

```bash
task flash    # Alias for task upload; flash via USB
task monitor  # Open 115200 baud serial monitor
task uam      # Upload and monitor
task eau      # Erase flash and upload
task erase    # Erase ESP32-S3 flash memory
```

## Troubleshooting

- `platformio.ini` enables `ARDUINO_USB_CDC_ON_BOOT=1` and `ARDUINO_USB_MODE=1`.
- If upload port is not detected, hold `BtnG0` (BOOT), tap reset or reconnect USB-C to enter bootloader mode, then rerun `task flash`.
- Use `task eau` when switching partition layout or recovering from corrupted NVS.
- Include `Fixes #<number>` in commits that close GitHub issues.
