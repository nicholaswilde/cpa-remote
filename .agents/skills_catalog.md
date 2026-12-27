# Agent Skills Catalog

Catalog of custom Antigravity agent skills available in `cpa-remote`.

| Skill | Description | Task / Command |
|---|---|---|
| [`add-ir-device`](skills/add-ir-device/SKILL.md) | Add or update IR device profiles and button keybindings in `include/devices.h` / `src/main.cpp`. | `task merge && task check` |
| [`capturing-screenshots`](skills/capturing-screenshots/SKILL.md) | Capture PNG screenshots of `cpa-remote` screens over USB-C serial via `scripts/capture_screenshots.py`. | `task screenshots` |
| [`capturing-web-screenshots`](skills/capturing-web-screenshots/SKILL.md) | Capture PNG screenshots of `cpa-remote` Web UI pages offline or live via headless Chromium (`scripts/capture_web_screenshots.py`). | `task screenshots:web` |
| [`firmware-build`](skills/firmware-build/SKILL.md) | Build firmware, verify merged ESP32-S3 binary, and run PlatformIO static analysis. | `task merge`, `task check` |
| [`flash-and-monitor`](skills/flash-and-monitor/SKILL.md) | Flash firmware to Cardputer-Adv via USB and open 115200 baud serial monitor. | `task flash`, `task uam`, `task monitor` |
| [`release`](skills/release/SKILL.md) | Validate, bump `version.txt`, tag, and atomically push release via `scripts/release.sh`. | `task release`, `./scripts/release.sh` |
| [`release-summary`](skills/release-summary/SKILL.md) | Generate categorized GitHub release notes via `scripts/release_summary.py`. | `task release:summary`, `uv run scripts/release_summary.py` |
| [`web-health-check`](skills/web-health-check/SKILL.md) | Run HTTP health checks against a live `cpa-remote` web server (STA or AP mode) via `scripts/web_health.sh`. | `task test:web` |
