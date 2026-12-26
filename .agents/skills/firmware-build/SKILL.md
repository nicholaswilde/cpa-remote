---
name: firmware-build
description: Build cpa-remote firmware, verify merged ESP32-S3 binary, and run PlatformIO static analysis. Trigger: /firmware-build, "build firmware", "verify merged bin", "check firmware".
---

# Firmware Build

Build, merge, and statically check `cpa-remote` for `m5stack-stamps3`.

## Commands

```bash
task build   # Compile firmware and run scripts/merge_firmware.py
task merge   # Build and verify .pio/build/m5stack-stamps3/cpa-remote-merged.bin
task check   # Run PlatformIO static analysis (pio check -e m5stack-stamps3)
task clean   # Remove build artifacts
```

`Taskfile.yml` resolves `pio` on `PATH` with fallback to `$HOME/.platformio/penv/bin/pio`.

## Rules

- Keep `version.txt` as single source of truth for `FW_VERSION`.
- Never hardcode classic ESP32 bootloader offset `0x1000`; `scripts/merge_firmware.py` reads `FLASH_EXTRA_IMAGES` and `ESP32_APP_OFFSET` (ESP32-S3 bootloader `0x0000`).
- Confirm `.pio/build/m5stack-stamps3/cpa-remote-merged.bin` is non-empty after `task merge`.
- Stage explicitly (`git add <file>`) and include `Fixes #<number>` in commit message when closing an issue.
