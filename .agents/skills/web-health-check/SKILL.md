---
name: web-health-check
description: Runs HTTP health checks against a live cpa-remote Cardputer-Adv web server in STA or AP mode. Trigger: /web-health-check, "web health check", "test web server", "check web ui".
---

# Web Server Health Check

Verify that `cpa-remote`'s embedded HTTP server responds cleanly across all active endpoints without timeouts, refused connections, or crashes.

## Prerequisites

- Cardputer-Adv powered on and running `cpa-remote` with Wi-Fi active (STA or AP mode).
- `curl` installed on the host.
- Optional: set `CPA_DEVICE_IP` in `.env` (or pass the host/IP as an argument).

## Usage

```bash
# Uses CPA_DEVICE_IP from env/.env, else cpa-remote.local
task test:web

# Explicit host or IP
task test:web -- 192.168.1.42
bash scripts/web_health.sh cpa-remote.local

# AP setup mode (http://192.168.4.1)
task test:web -- --ap
bash scripts/web_health.sh --ap
```

## Checked Endpoints

- **STA mode**: `/`, `/remote`, `/integrations`, `/wifi`, `/config`, `/config/files`, `/update`, `/api/status`, `/api/devices`
- **AP mode** (`--ap` or `192.168.4.1`): `/`, `/update`

Every checked endpoint must return `HTTP 200` within 5 seconds; any other status or timeout exits non-zero.
