# cpa-remote (AGENTS.md)

Operational guide for AI agents working in this repository.

## Overview

`cpa-remote` is a PlatformIO (Arduino, C++) universal IR remote firmware for the **M5Stack Cardputer-Adv** (`m5stack-stamps3`, ESP32-S3).

### Structure

```text
cpa-remote/
├── .agents/
│   ├── design.md               # Catppuccin Mocha design tokens (on-device + web portal)
│   ├── rules/                  # Global rule symlinks + cpa-remote-rules.md
│   ├── skills/                 # Repo-specific agent skills
│   └── skills_catalog.md       # Skills index table
├── .github/workflows/
│   ├── ci.yaml                 # Branch/PR build + unit tests
│   └── release.yaml            # Tag build, SHA256SUMS, zip & draft GitHub release
├── examples/
│   ├── cpa-remote.json         # Sample JSON config (Apple TV, hybrid BLE, LG TV)
│   └── remotes/lg_tv.ir        # Sample Flipper .ir file with key: overrides
├── include/
│   ├── app_prefs.h             # Isolated NVS app preferences API (sound, display, radio, last device)
│   ├── ble_remote.h            # Isolated BLE HID Keyboard API (no BleKeyboard.h leak)
│   ├── config.h                # Pins (IR GPIO 44, SD SPI), display constants, theme
│   ├── config_loader.h         # Runtime JSON + Flipper .ir config loader API
│   ├── ha_utils.h              # Pure C++17 Home Assistant URL/token, shorthand & state tracker
│   ├── ir_learn_utils.h        # Pure C++17 Flipper .ir encoder, raw fallback & path sanitizer
│   ├── ir_learner.h            # Isolated Grove Port.A IRrecv capture API
│   ├── ir_types.h              # IrProtocol, WebhookAction, MacroStep, IrCommand, DeviceMode, Device types
│   ├── devices.h               # Built-in default device builder declarations
│   ├── lan_http.h              # Isolated ESP32 async LAN HTTP & streaming STT API (no WiFi.h leak)
│   ├── macro_runner.h          # Pure C++17 non-blocking multi-device macro scheduler
│   ├── power_policy.h          # Pure C++17 display/radio power presets, timers & label formatters
│   ├── screenshot_utils.h      # Pure C++17 CRC32, CPA: serial command parser & Improv SerialMux
│   ├── ui.h                    # UI declarations and SettingsItem enum
│   ├── voice_stt_utils.h       # Pure C++17 streaming WAV header, multipart & STT response parser
│   ├── web_api_utils.h         # Pure C++17 config validation, REST JSON & send queue
│   ├── webhook_utils.h         # Pure C++17 HTTP URL/request/chunked/Now Playing parser
│   ├── wifi_manager.h          # Isolated custom Wi-Fi manager API (no WiFi/WebServer leak)
│   └── wifi_portal_html.h      # Catppuccin Mocha PROGMEM HTML/CSS/JS portal templates
├── scripts/
│   ├── capture_screenshots.py  # Captures RGB888 screenshots over USB-C serial and encodes PNGs
│   ├── capture_web_screenshots.py # Captures Web UI PNG screenshots offline or live via Playwright
│   ├── ir_to_json.py           # Converts Flipper .ir files into cpa-remote JSON config
│   ├── merge_firmware.py       # Injects FW_VERSION + runs esptool merge_bin
│   ├── release.sh              # Pre-release check, version bump, tag & atomic push
│   ├── release_summary.py      # Categorized GitHub release notes generator
│   └── web_health.sh           # HTTP health check script for live STA/AP web endpoints
├── src/
│   ├── app_prefs.cpp           # NVS-backed sound toggle, display/radio prefs, IR RX pin & last device
│   ├── ble_remote.cpp          # NimBLE HID Keyboard implementation (isolated headers)
│   ├── config_loader.cpp       # SD/LittleFS JSON + Flipper .ir parser & defaults
│   ├── ir_learner.cpp          # IRrecv capture implementation (isolated headers)
│   ├── lan_http.cpp            # Async FreeRTOS HTTP webhooks, Now Playing & chunked STT stream
│   ├── main.cpp                # Setup, loop, state machine, keyboard, IR, macro, voice & BLE dispatch
│   ├── ui.cpp                  # 240x135 M5Canvas sprite renderer
│   └── wifi_manager.cpp        # Captive portal, STA dashboard, OTA /update, Improv serial
├── test/
│   ├── test_config_loader/     # PlatformIO native Unity tests for config_loader
│   ├── test_ha/                # PlatformIO native Unity tests for ha_utils
│   ├── test_ir_learn/          # PlatformIO native Unity tests for ir_learn_utils
│   ├── test_macro_runner/      # PlatformIO native Unity tests for macro_runner
│   ├── test_power_policy/      # PlatformIO native Unity tests for power_policy
│   ├── test_screenshot_utils/  # PlatformIO native Unity tests for screenshot_utils
│   ├── test_voice_stt/         # PlatformIO native Unity tests for voice_stt_utils
│   ├── test_web_api/           # PlatformIO native Unity tests for web_api_utils
│   └── test_webhook/           # PlatformIO native Unity tests for webhook_utils
├── tests/
│   ├── test_capture_screenshots.py # pytest suite for scripts/capture_screenshots.py
│   ├── test_capture_web_screenshots.py # pytest suite for scripts/capture_web_screenshots.py
│   └── test_ir_to_json.py      # pytest suite for scripts/ir_to_json.py
├── Taskfile.yml                # go-task build/flash/monitor/merge/clean workflows
├── platformio.ini              # Board env, lib_deps, extra_scripts
└── version.txt                 # Semantic version injected as FW_VERSION
```

## Hardware & Libraries

- **Board**: `m5stack-stamps3` (ESP32-S3), `espressif32@6.9.0`, Arduino framework.
- **IR Emitter & Learner**: Built-in IR LED GPIO `44` (38 kHz) via `crankyoldgit/IRremoteESP8266` (`IRsend.h`); optional Grove Port.A (`G1`/`G2`) RX capture isolated inside `src/ir_learner.cpp` (`IRrecv.h`/`IRutils.h`) decoding `NEC`, `SAMSUNG`, `SONY`/`SIRC15`/`SIRC20`, `LG`, `RC5`/`RC5X`, `RC6`, `PANASONIC`/`KASEIKYO`, `JVC`, `DENON`, `SHARP`, with `RAW` fallback saved as `/remotes/<name>.ir`.
- **Config Storage**: microSD SPI (`SCK=40, MISO=39, MOSI=14, CS=12`) → LittleFS (`formatOnFail=false`) → built-in defaults; parses `/cpa-remote.json` (`bblanchon/ArduinoJson@^7.3.0`) incl. macro `steps[]` and Flipper `/remotes/*.ir` (no C++ exceptions `-fno-exceptions`).
- **BLE HID Keyboard**: `h2zero/NimBLE-Arduino@^1.4.2` + `t-vk/ESP32 BLE Keyboard@^0.3.2` (`-D USE_NIMBLE`); isolate `<BleKeyboard.h>` / `<NimBLEDevice.h>` inside `src/ble_remote.cpp` only to avoid `KEY_*` collisions with `M5Cardputer`. Supports `press()`/`release()` long-press (release media keys explicitly since `BleKeyboard::releaseAll()` skips `_mediaKeyReport`), media/search keys (`[`, `]`, `s`), and BLE `Vol±`/`Mute` fallback. Manage radio lifecycle via `advertiseOnDisconnect(false)`, peer `disconnect()`, and `stopAdvertising()` (never `NimBLEDevice::deinit()` since `BleKeyboard::end()` is a no-op holding raw pointers).
- **Wi-Fi Manager**: Custom NVS-backed (`Preferences`), AP-on-demand (`cpa-remote-XXXX`, DNS captive portal on `192.168.4.1`), STA dashboard (`http://cpa-remote.local` via `ESPmDNS`), Catppuccin Mocha config manager (`/config` CRUD + hot-reload), REST API (`GET /api/devices`, `POST /api/send` queued onto main loop), web OTA (`/update` via `Update`), and Improv Wi-Fi serial provisioning (`jnthas/Improv WiFi Library@^0.0.4`, `CF_ESP32_S3`). Isolate `<WiFi.h>`, `<WebServer.h>`, `<DNSServer.h>`, `<ESPmDNS.h>`, `<Preferences.h>`, `<Update.h>`, and `<ImprovWiFiLibrary.h>` inside `src/wifi_manager.cpp` only; derive AP MAC suffix via `esp_efuse_mac_get_default`. Idle auto-off timeout pauses during active OTA/config uploads and manual connect attempts; web requests and on-device Wi-Fi screens refresh activity.
- **Display**: `240x135`, rotation `0` (`M5GFX@0.3.x` applies `offset_rotation = 1`), single 16-bit `M5Canvas` sprite pushed with `pushSprite(0, 0)`. Supports NVS-persisted brightness presets, idle auto-dim, and `sleep()`/`wakeup()` screen-off (re-applies active brightness after `wakeup()`).
- **Keyboard**: Cardputer-Adv TCA8418 I2C expander (auto-selected by `M5Cardputer@1.1.1` when `M5.getBoard() == board_M5CardputerADV`).
  - `status.space` duplicates `' '` in `status.word` — handle printable chars (including `' '`) from `status.word` only.
  - `KeysState` has no `esc` field in `M5Cardputer@1.1.1`; check `` '`' `` and `0x1B` to return from remote view.
- **Theme**: Catppuccin Mocha exclusively via `nicholaswilde/catppuccin-rgb565` (`#include <CatppuccinRGB565.h>`, lowercase constants in `Catppuccin::Mocha::*`).

## Task Commands

- `task build` — compile firmware and run `scripts/merge_firmware.py`.
- `task merge` — build and verify `.pio/build/m5stack-stamps3/cpa-remote-merged.bin`.
- `task upload` (alias `task flash`) — flash via USB.
- `task monitor` — open 115200 baud serial monitor.
- `task uam` — upload and monitor.
- `task eau` — erase flash and upload.
- `task clean` — remove build artifacts.
- `task erase` — erase ESP32-S3 flash.
- `task check` — run PlatformIO static analysis.
- `task test` — run unit tests (`task test:py` + `task test:native`).
- `task screenshots` — capture device PNG screenshots over USB-C serial into `screenshots/`.
- `task screenshots:web` — capture Web UI PNG screenshots offline (or live with `-- --live` / `-- --ap` / `-- --url`) via Playwright into `screenshots/`.
- `task test:web` — run HTTP health checks against a live `cpa-remote` web server (STA or AP mode).

`Taskfile.yml` resolves `pio` on `PATH` with fallback to `$HOME/.platformio/penv/bin/pio`.

## Conventions

- Keep `version.txt` as single source of truth for `FW_VERSION` (injected by `scripts/merge_firmware.py`).
- Never hardcode ESP32 classic bootloader offset (`0x1000`); `merge_firmware.py` reads `FLASH_EXTRA_IMAGES` and `ESP32_APP_OFFSET` from PlatformIO for ESP32-S3 (`0x0000` bootloader).
- Keep all colors mapped in `include/config.h` (`Theme::*`) using `Catppuccin::Mocha::*`.
- Placeholder IR commands use `code = 0` so UI shows `<Label> (No Code)` without transmitting.
- Commits: Conventional Commits, explicit file staging (`git add <file>`).

---

<!-- rtk-begin -->
## RTK Command Guidelines

- **Git Operations**: Prefix `git` commands with `rtk` (e.g., `rtk git status`, `rtk git diff`, `rtk git log`, `rtk git commit`, `rtk git push`).
- **GitHub CLI**: Prefix `gh` commands with `rtk` and pipe to `cat` (e.g., `rtk gh issue list | cat`, `rtk gh pr status | cat`). Always pipe to bypass interactive pagers.
- **File & Directory Inspection**: Use `rtk ls`, `rtk tree`, `rtk find`, `rtk fd`, or `rtk read` when listing or reading files for token-optimized output.
- **Searching**: Use `rtk rg` or `rg` (ripgrep) for pattern matching to save tokens.
- **Ripwire Operations**: Prefix `ripwire` commands with `rtk` (e.g., `rtk ripwire <dir> --for="<task>"`). Always invoke via CLI, never register or use MCP.
- **Build & Test Outputs**: Use `rtk err` or `rtk test` when running build/test commands to filter output to errors/failures only (e.g., `rtk err task build`).
- **Exceptions**: Inside `ctx_execute` / `ctx_batch` sandbox code, skip `rtk` (only printed output enters context). Drop `rtk` when exact raw bytes or patch required (`git diff` patch).
<!-- rtk-end -->

<!-- context-mode-begin -->
## Context-Mode Routing Guidelines

- **Derive, Do Not Dump**: Do NOT use `ctx_execute` (with or without `file`) to dump whole file or full config. Print only specific value, matches, count, or known line range needed.
- **Tool Call Surface**: When using MCP wrappers, call `call_mcp_tool` with `ServerName: "context-mode_context-mode"` (or `"context-mode"`) and `ToolName: "ctx_execute"`, `"ctx_batch"`, `"ctx_index"`, `"ctx_search"`, `"ctx_resume"`, `"ctx_stats"`, or `"ctx_doctor"`.
- **Plugin MCP Server**: Retain plugin MCP server; do not duplicate `context-mode` in `mcp_config.json`.
- **Mandatory Routing**:
  - For analyze/count/filter/compare/search/parse/transform tasks, write code with `ctx_execute` and print only final answer.
  - For analyzing/exploring inside file, use `ctx_execute` with `file` param (pass absolute path if MCP CWD differs from repo root). Use native `read_file` only when editing requires exact bytes or small known range.
  - Use `ctx_batch` for multi-command repository reconnaissance.
  - Use `ctx_execute` for shell commands whose output may exceed short fixed answer.
  - Use `ctx_index` (`url`) for web content, then `ctx_search` to query it.
  - Return only derived answers, concise summaries, selected snippets, or file paths.
<!-- context-mode-end -->

<!-- ponytail-begin -->
## Ponytail (Lazy Senior Dev Mode) Guidelines

- **Stop at first rung that holds**:
  1. Need to build at all? (YAGNI)
  2. Already in codebase? Reuse existing helpers/utils/patterns.
  3. Stdlib does it? Use it.
  4. Native platform feature covers it? Use it.
  5. Installed dependency solves it? Use it.
  6. Can be one line? One line.
  7. Only then: write minimum working code.
- **Bug fix = root cause, not symptom**: Fix shared function/path rather than individual callers.
- **Rules**: No unrequested abstractions, boilerplate, or avoidable dependencies. Mark deliberate simplifications with `// ponytail: [reason] -> [upgrade path]` (or `# ponytail:` in Python).
<!-- ponytail-end -->

<!-- caveman-begin -->
## Caveman Guidelines

Respond terse like smart caveman. All technical substance stay. Only fluff die.

- Drop articles (a/an/the), filler, pleasantries, hedging. Fragments OK. Technical terms and code verbatim.
- Auto-Clarity: drop caveman for security warnings, irreversible actions, or user confusion. Resume after.
- Boundaries: code, commits, PRs written normal.
<!-- caveman-end -->

<!-- codegraph-begin -->
## CodeGraph

In repositories indexed by CodeGraph (`.codegraph/` directory exists at repo root), reach for it BEFORE grep/find or reading files when exploring code:

- **MCP tool**: `codegraph_explore` answers source + call path + blast radius in one call. Dynamic-dispatch hops included. Name file or symbol in query to read current line-numbered source.
- **Shell**: `codegraph explore "<symbol names or question>"`.

If no `.codegraph/` directory exists, skip CodeGraph entirely.
<!-- codegraph-end -->

<!-- serena-begin -->
## Serena Semantic Navigation & LSP Integration

Use Serena (`serena`) MCP tools for semantic navigation, AST symbol inspection, LSP diagnostics, and project memories:

1. **Map first**: Call `get_symbols_overview` on target file instead of reading entire file.
2. **Read target symbol only**: Call `find_symbol` with `include_body: true` for target function/class/method.
3. **Check callers**: Call `find_referencing_symbols` or `find_implementations` before signature or behavior changes.
4. **Edit by symbol**: Use `replace_symbol_body`, `insert_after_symbol`, `insert_before_symbol`, or `rename_symbol`. Use standard edit for small tweaks or non-code files.
5. **Verify diagnostics**: Call `get_diagnostics_for_file` after edits to catch LSP errors before full build.
<!-- serena-end -->

<!-- headroom-begin -->
## Headroom MCP (Context Window Compression)

Use Headroom (`headroom`) MCP tools to manage context window consumption on large payloads:

- `headroom_compress`: Shrink large tool outputs or raw data.
- `headroom_retrieve`: Retrieve original content by hash if specific details needed.
- `headroom_stats`: Monitor headroom cache usage.
<!-- headroom-end -->

<!-- ripwire-begin -->
## Ripwire CLI Guidelines

Use `ripwire` CLI (prefixed with `rtk ripwire`) for AST codebase mapping, call graphs, blast radius, and structural queries:

- **CLI First**: Always invoke `rtk ripwire <dir> [flags]` via CLI; do NOT use MCP server.
- **Task Orientation**: `rtk ripwire <dir> --for="<task>"` for ranked signatures and bodies.
- **Task Bundle**: `rtk ripwire <dir> --pack-task="<task>" --legend=compact`.
- **Stack Trace / Error**: `rtk ripwire <dir> --from-trace=FILE --legend=compact` (`-` for stdin).
- **Call Graph**: `rtk ripwire <dir> --callers=SYM`, `--callees=SYM`, `--uses=SYM`.
- **Blast Radius**: `rtk ripwire <dir> --impact=SYM --legend=compact` before changing shared code.
- **Quality Delta & Gate**: `rtk ripwire <dir> --quality-delta --legend=compact` and `--test-gate --legend=compact`.
- **Atomic Edits**: `rtk ripwire <dir> --replace-symbol-body=SYM --edit-payload=FILE` without whole-file re-reading.
<!-- ripwire-end -->

<!-- context7-begin -->
## Context7 CLI Live Docs (`ctx7`)

Use `ctx7` CLI inside `ctx_execute` (`language: "shell"`) FIRST for library, framework, SDK, CLI, or GitHub-indexed project docs before `search_web`:

- **CLI Only**: Invoke `ctx7` directly (`npx -y ctx7@latest` fallback). Never register or use Context7 as MCP server.
- **Skip `rtk`**: Skip `rtk` inside `ctx_execute`.
- **Commands**: `ctx7 search "<query>" --library <name>`, `ctx7 library <name> "<query>"`, `ctx7 docs <libraryId> "<query>"`, `ctx7 code <libraryId> "<pattern>"`, `ctx7 get-upgrade-guide <libraryId> <from> [to]`.
<!-- context7-end -->

<!-- ripgrep-guidelines-begin -->
## Ripgrep Guidelines

- **Pattern Searching**: Always use `rg` (ripgrep) or `rtk rg` instead of `grep` for recursive directory searches to save tokens.
- **Scope**: Keep context small (`-C 1`).
<!-- ripgrep-guidelines-end -->

<!-- fd-rules-begin -->
## File Discovery (`fd`)

- **Discovery**: Prefer `rtk fd` over `find`. Respects `.gitignore`, skips build dirs, parallel execution.
- **Common commands**: `rtk fd <pattern>`, `rtk fd -e <ext>`, `rtk fd -t d <dir>`, `rtk fd -t f --max-depth 2`.
<!-- fd-rules-end -->

<!-- uv-rules-begin -->
## Python Tooling & Execution with `uv`

- **Execution**: Run tools via `rtk uv run <cmd>` and scripts via `rtk uv run <script>`. Never run bare `python`, `pip`, or `uv`.
- **Dependencies**: Manage via `rtk uv add` / `rtk uv remove`. Always keep `pyproject.toml` and `uv.lock` synchronized and committed.
- **Lock & Sync**: Run `rtk uv lock` or `rtk uv sync`. Use `uv sync --frozen` in CI.
<!-- uv-rules-end -->

<!-- sensitive-information-protection-begin -->
## Sensitive Information & Secrets Protection

NEVER commit or stage sensitive personal, financial, or security data:

1. **Secrets & Credentials**: Strictly forbid staging or committing passwords, API tokens, auth credentials, private keys (`*.pem`, `*.key`, `id_rsa`, `id_ed25519`), `.env` files, or unencrypted secrets.
2. **Sanitized Configurations**: Ensure config files (`settings.json`, `mcp_config.json`) contain no plaintext secrets or personal access tokens.
3. **Explicit Staging**: Never use `git add .` when untracked secret files exist; stage explicitly by name.
4. **Review Before Committing**: Always inspect `git status` and staged diffs before committing.
<!-- sensitive-information-protection-end -->

<!-- issue-management-begin -->
## GitHub Issue Management

- **Commit Closing**: GitHub issues only close automatically when commits containing `Fixes #<number>` are pushed to remote repository.
<!-- issue-management-end -->

<!-- design-md-begin -->
## Google DESIGN.md Specification for GUIs

When designing, scaffolding, or styling GUIs or display layouts, adhere to Google's [DESIGN.md](https://github.com/google-labs-code/design.md) spec:

- Check for or establish `DESIGN.md` in repository root when building UI from scratch.
- Treat YAML tokens as normative single source of truth; avoid ad-hoc colors or spacings.
- Default to **Catppuccin Mocha** palette (`Catppuccin::Mocha::*` via `Theme::*` in `include/config.h`).
- Ensure WCAG AA contrast compliance (≥ 4.5:1 ratio).
<!-- design-md-end -->
