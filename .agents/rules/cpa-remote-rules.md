# cpa-remote Project Rules

Hardware, firmware, and commit invariants for M5Stack Cardputer-Adv IR remote.

## Hardware & Display

- Board: `m5stack-stamps3` (ESP32-S3), `espressif32@6.9.0`, Arduino framework.
- IR emitter: GPIO `44` (38 kHz) via `crankyoldgit/IRremoteESP8266` (`IRsend.h`).
- microSD SPI: `SCK=40, MISO=39, MOSI=14, CS=12`; Arduino-ESP32 compiles with `-fno-exceptions` (no `try`/`catch`/`throw`/`std::stoul`).
- Display: `240x135`, rotation `0` (`M5GFX@0.3.x` applies `offset_rotation = 1`), single 16-bit `M5Canvas` sprite pushed with `pushSprite(0, 0)`.

## Keyboard (`M5Cardputer@1.1.1`)

- Auto-selects TCA8418 I2C expander when `M5.getBoard() == board_M5CardputerADV`.
- Handle printable chars including `' '` from `status.word` only (`status.space` duplicates `' '`).
- `KeysState` has no `esc` field; check `` '`' `` and `0x1B` for back/return from remote view.

## Bootloader & Versioning

- Never hardcode classic ESP32 bootloader offset `0x1000`.
- `platformio.ini` sets `upload_flags = --no-stub` (`upload_speed = 460800`): required because `esptool v4.5.1` flasher stub hangs on ESP32-S3 USB-Serial/JTAG under VM/CDC (`task erase` / `task eau` require stub).
- `scripts/merge_firmware.py` reads `FLASH_EXTRA_IMAGES` and `ESP32_APP_OFFSET` from PlatformIO (ESP32-S3 bootloader `0x0000`).
- `version.txt` is single source of truth for `FW_VERSION`.

## Theme & IR Codes

- Map all UI colors in `include/config.h` (`Theme::*`) using lowercase `Catppuccin::Mocha::*`.
- Placeholder IR commands use `code = 0` (renders `<Label> (No Code)`, no transmit).

## Verification & Commits

- Verify firmware edits with `task merge` and `task check`.
- Conventional Commits, explicit `git add <file>`, include `Fixes #<number>` to auto-close GitHub issues.
