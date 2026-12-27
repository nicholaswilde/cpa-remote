#pragma once

#include <CatppuccinRGB565.h>
#include <stdint.h>

// Firmware version injected from version.txt via scripts/merge_firmware.py
#ifndef FW_VERSION
#define FW_VERSION "0.1.0"
#endif

// Hardware pins (M5Stack Cardputer-Adv)
constexpr uint16_t IR_LED_PIN = 44;
constexpr uint16_t IR_FREQ_KHZ = 38;
constexpr int8_t SD_SPI_SCK_PIN = 40;
constexpr int8_t SD_SPI_MISO_PIN = 39;
constexpr int8_t SD_SPI_MOSI_PIN = 14;
constexpr int8_t SD_SPI_CS_PIN = 12;

// Grove Port.A pins (M5Stack Cardputer-Adv HY2.0-4P: G1=White, G2=Yellow)
constexpr uint8_t GROVE_PIN_G1 = 1;
constexpr uint8_t GROVE_PIN_G2 = 2;
constexpr uint8_t IR_RX_DEFAULT_PIN = GROVE_PIN_G1;

// Config paths (microSD or LittleFS)
constexpr const char* CONFIG_JSON_PATH = "/cpa-remote.json";
constexpr const char* REMOTES_DIR_PATH = "/remotes";

// Display geometry & layout
constexpr int16_t SCREEN_WIDTH = 240;
constexpr int16_t SCREEN_HEIGHT = 135;
// M5GFX@0.3.x already sets offset_rotation = 1 for Cardputer-Adv, so 0 gives 240x135 landscape.
constexpr uint8_t SCREEN_ROTATION = 0;
constexpr int16_t STATUS_BAR_HEIGHT = 22;

// Power monitoring
constexpr uint32_t BATTERY_POLL_INTERVAL_MS = 5000;
constexpr int BATTERY_LOW_THRESHOLD = 20;

// App preferences (NVS)
constexpr const char* APP_NVS_NAMESPACE = "cpa_prefs";

// Key hold-to-repeat timing & BLE long-press threshold
constexpr uint32_t KEY_REPEAT_DELAY_MS = 400;
constexpr uint32_t KEY_REPEAT_INTERVAL_MS = 120;
constexpr uint32_t BLE_LONG_PRESS_MS = 500;

// Speaker tactile feedback
constexpr uint8_t AUDIO_VOLUME = 64;
constexpr float AUDIO_CLICK_FREQ_HZ = 2400.0f;
constexpr uint32_t AUDIO_CLICK_DURATION_MS = 18;
constexpr float AUDIO_ERROR_FREQ_HZ = 320.0f;
constexpr uint32_t AUDIO_ERROR_DURATION_MS = 90;

// BLE HID Keyboard identity
constexpr const char* BLE_DEVICE_NAME = "cpa-remote";
constexpr const char* BLE_MANUFACTURER = "M5Stack";

// Device & Wi-Fi manager settings
constexpr const char* DEVICE_DISPLAY_NAME = "M5Stack Cardputer-Adv";
constexpr const char* WIFI_AP_PREFIX = "cpa-remote-";
constexpr const char* WIFI_DEFAULT_HOSTNAME = "cpa-remote";
constexpr const char* WIFI_NVS_NAMESPACE = "cpa_wifi";
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 30000;
constexpr uint32_t WIFI_MANUAL_CONNECT_TIMEOUT_MS = 15000;
constexpr uint32_t WIFI_RECONNECT_INTERVAL_MS = 10000;
constexpr uint32_t WIFI_AP_BG_RECONNECT_MS = 30000;

// Catppuccin Mocha color tokens (RGB565)
namespace Theme {
constexpr uint16_t BG = Catppuccin::Mocha::base;
constexpr uint16_t SURFACE = Catppuccin::Mocha::surface0;
constexpr uint16_t MANTLE = Catppuccin::Mocha::mantle;
constexpr uint16_t CRUST = Catppuccin::Mocha::crust;
constexpr uint16_t TEXT = Catppuccin::Mocha::text;
constexpr uint16_t SUBTEXT = Catppuccin::Mocha::subtext0;
constexpr uint16_t HA_ON = Catppuccin::Mocha::yellow;
constexpr uint16_t ACCENT_APPLE_TV = Catppuccin::Mocha::blue;
constexpr uint16_t ACCENT_BLE = Catppuccin::Mocha::teal;
constexpr uint16_t ACCENT_TV = Catppuccin::Mocha::mauve;
constexpr uint16_t ACCENT_WIFI = Catppuccin::Mocha::blue;
constexpr uint16_t ACCENT_SETTINGS = Catppuccin::Mocha::peach;
constexpr uint16_t BLE_WAIT = Catppuccin::Mocha::yellow;
constexpr uint16_t BATTERY_OK = Catppuccin::Mocha::green;
constexpr uint16_t BATTERY_LOW = Catppuccin::Mocha::red;
constexpr uint16_t WIFI_CONNECTED = Catppuccin::Mocha::green;
constexpr uint16_t WIFI_CONNECTING = Catppuccin::Mocha::yellow;
constexpr uint16_t WIFI_AP = Catppuccin::Mocha::mauve;
constexpr uint16_t WIFI_OFF = Catppuccin::Mocha::overlay0;
constexpr uint16_t OVERLAY1 = Catppuccin::Mocha::overlay1;
constexpr uint16_t WIFI_ERROR = Catppuccin::Mocha::red;
}  // namespace Theme
