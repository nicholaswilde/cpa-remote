---
name: capturing-web-screenshots
description: Captures PNG screenshots of cpa-remote Web UI pages offline from include/wifi_portal_html.h or live from a Cardputer-Adv device using headless Chromium (Playwright). Trigger: /capturing-web-screenshots, "capture web screenshots", "screenshot web ui", "web screenshots", "screenshot portal".
---

# Capturing Web UI Screenshots

Capture rendered PNG screenshots of `cpa-remote`'s Catppuccin Mocha Web UI pages using headless Chromium via `scripts/capture_web_screenshots.py`.

## Prerequisites

- `uv` installed on the host.
- First run downloads Playwright's Chromium binary into `~/.cache/ms-playwright/` via `--install-browser`.
- On Debian/Ubuntu, Chromium requires `libnspr4` and `libnss3` (`sudo apt-get install -y libnspr4 libnss3`, or `uv run --with playwright playwright install-deps chromium`).
- For live captures: Cardputer-Adv powered on and reachable on LAN (STA mode) or connected to `cpa-remote-XXXX` (AP mode).

## Usage

```bash
# Offline mode (default): renders templates from include/wifi_portal_html.h with mock API data
task screenshots:web -- --install-browser

# Subsequent offline runs (Chromium already cached)
task screenshots:web

# Live STA mode (uses CPA_DEVICE_IP env var / .env, else http://cpa-remote.local)
task screenshots:web -- --live
task screenshots:web -- --url http://192.168.1.42

# Live AP setup mode (http://192.168.4.1)
task screenshots:web -- --ap

# Specific pages, custom viewport, or HiDPI scaling
task screenshots:web -- --page portal --page dashboard --scale 2
task screenshots:web -- --page config --viewport 900x900
```

## Generated Files

Offline mode writes:

- `screenshots/web_portal.png` — AP captive portal setup page
- `screenshots/web_dashboard.png` — STA dashboard landing hub
- `screenshots/web_remote.png` — Apple TV BLE text sub-page (`/remote`)
- `screenshots/web_integrations.png` — Integrations sub-page (`/integrations`: Home Assistant + Voice Search STT)
- `screenshots/web_wifi.png` — Wi-Fi & Network sub-page (`/wifi`: details, settings, AP reboot & reset)
- `screenshots/web_config.png` — Web Config Manager (`/config`)
- `screenshots/web_update.png` — OTA Firmware Update (`/update`)
- `screenshots/web_saved.png` — Configuration Saved confirmation page

Live STA defaults to `dashboard`, `remote`, `integrations`, `wifi`, `config`, `update`. Live AP defaults to `portal`, `update`.

## Inspecting Screenshots

After capturing, open the generated PNGs directly (e.g. `read_file` on `screenshots/web_portal.png`, `screenshots/web_dashboard.png`, `screenshots/web_config.png`) to verify layout, contrast, and updated template fields.
