# Agent Skills Catalog

Catalog of custom Antigravity agent skills available in `cpa-remote`.

| Skill | Description | Task / Command |
|---|---|---|
| [`add-ir-device`](skills/add-ir-device/SKILL.md) | Add or update IR device profiles and button keybindings in `include/devices.h` / `src/main.cpp`. | `task merge && task check` |
| [`firmware-build`](skills/firmware-build/SKILL.md) | Build firmware, verify merged ESP32-S3 binary, and run PlatformIO static analysis. | `task merge`, `task check` |
| [`flash-and-monitor`](skills/flash-and-monitor/SKILL.md) | Flash firmware to Cardputer-Adv via USB and open 115200 baud serial monitor. | `task flash`, `task uam`, `task monitor` |
