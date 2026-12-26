# :tv: Cardputer Adv Remote :keyboard:

Modular universal **IR + BLE HID keyboard remote** firmware for the **M5Stack Cardputer-Adv** (`m5stack-stamps3`, ESP32-S3), themed with **Catppuccin Mocha** and built with PlatformIO + Arduino.

## :sparkles: Features

- Flicker-free `240x135` `M5Canvas` sprite UI with pill status bar and live battery level.
- Horizontal card launcher inspired by `M5Cardputer-UserDemo` (`,` / `/` move, `Enter` open, `` ` `` returns).
- **Hybrid BLE Remote (`BLE + LG IR`)**: Pairs over Bluetooth LE (`NimBLE`) as `cpa-remote` for Apple TV navigation, media controls, and full QWERTY typing (`Tab` toggles `NAV` / `TYPE`), while sending LG TV IR (`=`, `-`, `m`, `p`) for volume, mute, and power.
- Multi-protocol IR dispatch (`NEC`, `SAMSUNG`, `SONY`, `LG`, `RAW` stub) on built-in IR LED (**GPIO 44**, 38 kHz).
- Pre-configured **Apple TV** (IR NEC Pair ID `0xC5`), **BLE Remote** (`BLE + LG IR`), and **LG TV** (IR NEC) profiles.
- Automatic post-build merged ESP32-S3 image (`cpa-remote-merged.bin`) ready for M5Launcher or web flashers.

## :keyboard: BLE Remote (Apple TV BLE + LG TV IR)

### :link: Pairing

1. In the launcher, press `/` to select **BLE Remote**, then press `Enter`.
2. On Apple TV, open **Settings → Remotes and Devices → Bluetooth → Other Devices → `cpa-remote`**.
3. Wait for the status pill to turn green (`BLE Connected`).

### :video_game: `BLE · NAV` Keybindings

| Key | Action | Transport / Code |
| --- | --- | --- |
| `;` | UP | BLE |
| `.` | DOWN | BLE |
| `,` | LEFT | BLE |
| `/` | RIGHT | BLE |
| `Enter` | OK | BLE |
| `Space` | PLAY/PAUSE | BLE |
| `Del` | MENU (`Esc`) | BLE |
| `h` | HOME | BLE |
| `=` | VOL+ | LG TV IR (`0x20DF40BF`) |
| `-` | VOL- | LG TV IR (`0x20DFC03F`) |
| `m` | MUTE | LG TV IR (`0x20DF906F`) |
| `p` | POWER | LG TV IR (`0x20DF10EF`) |
| `Tab` | Toggle `NAV` / `TYPE` mode | — |
| `Opt + Del` | Clear BLE bonds (re-pair) | — |
| `` ` `` | Back to Devices | — |

In **`BLE · TYPE`** mode, the Cardputer-Adv keyboard sends full QWERTY text directly into Apple TV search and login fields (`Fn + ; . , /` for arrows, `Fn + Del` for `Esc`). Volume, mute, and power keys emit LG TV IR only in `NAV` mode (and work even before BLE connects).

## :tv: Apple TV (IR) Keybindings

| Key | Action | NEC Code |
| --- | --- | --- |
| `;` | UP | `0x77E150C5` |
| `.` | DOWN | `0x77E130C5` |
| `,` | LEFT | `0x77E190C5` |
| `/` | RIGHT | `0x77E160C5` |
| `Enter` | OK | `0x77E13AC5` |
| `Space` | PLAY/PAUSE | `0x77E1FAC5` |
| `Del` | MENU | `0x77E1C0C5` |
| `` ` `` | Back to Devices | — |

## :satellite: LG TV (IR) Keybindings

| Key | Action | NEC Code |
| --- | --- | --- |
| `p` | POWER | `0x20DF10EF` |
| `=` | VOL+ | `0x20DF40BF` |
| `-` | VOL- | `0x20DFC03F` |
| `m` | MUTE | `0x20DF906F` |
| `i` | INPUT | `0x20DFD02F` |
| `` ` `` | Back to Devices | — |

## :hammer_and_wrench: Commands

Requires [Task](https://taskfile.dev/) and [PlatformIO Core](https://platformio.org/):

```bash
task build     # Compile firmware and generate merged .bin
task merge     # Build and inspect .pio/build/m5stack-stamps3/cpa-remote-merged.bin
task flash     # Flash over USB (alias for task upload)
task monitor   # Serial monitor (115200 baud)
task uam       # Upload and monitor
task eau       # Erase flash and upload
task clean     # Clean build artifacts
task check     # PlatformIO static analysis
```

`platformio.ini` sets `upload_flags = --no-stub` at `460800` baud for reliable ESP32-S3 USB-Serial/JTAG flashing (note: `task erase` / `task eau` still require the esptool stub).

## :zap: Flashing Cardputer-Adv

### :radio_button: Download Mode (G0 Button)

1. Hold the **G0** button on the Cardputer-Adv.
2. Connect USB-C (or press **Reset** while holding **G0**).
3. Release **G0**, then run `task flash`.

### :rocket: M5Launcher / ESP32 Web Flasher

Build with `task merge` to produce:

```text
.pio/build/m5stack-stamps3/cpa-remote-merged.bin
```

- **M5Launcher:** Copy `cpa-remote-merged.bin` (or `firmware.bin`) to the SD card and launch from the M5Launcher menu.
- **esp32-web-flasher / esptool:** Flash `cpa-remote-merged.bin` at offset **`0x0`** with chip **`esp32s3`**.

## :heavy_plus_sign: Adding a Device

1. Define a command array in [include/devices.h](include/devices.h) (set `code = 0` for unmapped placeholders):

   ```cpp
   constexpr IrCommand SOUNDBAR_COMMANDS[] = {
       {'p', "POWER", IrProtocol::NEC, 0x00FF00FF, 32},
       {'=', "VOL+", IrProtocol::NEC, 0x00FF807F, 32},
       {'-', "VOL-", IrProtocol::NEC, 0x00FF40BF, 32},
   };
   ```

2. Add an entry to `DEVICES[]` with a `Theme::*` accent from [include/config.h](include/config.h) and a `DeviceMode` (`DeviceMode::IR` or `DeviceMode::BLE_KEYBOARD`).

3. Run `task merge && task check`, then flash with `task flash`.
