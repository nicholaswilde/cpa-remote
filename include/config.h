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

// Display geometry & layout
constexpr int16_t SCREEN_WIDTH = 240;
constexpr int16_t SCREEN_HEIGHT = 135;
// M5GFX@0.3.x already sets offset_rotation = 1 for Cardputer-Adv, so 0 gives 240x135 landscape.
constexpr uint8_t SCREEN_ROTATION = 0;
constexpr int16_t STATUS_BAR_HEIGHT = 22;

// Power monitoring
constexpr uint32_t BATTERY_POLL_INTERVAL_MS = 5000;
constexpr int BATTERY_LOW_THRESHOLD = 20;

// BLE HID Keyboard identity
constexpr const char* BLE_DEVICE_NAME = "cpa-remote";
constexpr const char* BLE_MANUFACTURER = "M5Stack";

// Catppuccin Mocha color tokens (RGB565)
namespace Theme {
constexpr uint16_t BG = Catppuccin::Mocha::base;
constexpr uint16_t SURFACE = Catppuccin::Mocha::surface0;
constexpr uint16_t MANTLE = Catppuccin::Mocha::mantle;
constexpr uint16_t TEXT = Catppuccin::Mocha::text;
constexpr uint16_t SUBTEXT = Catppuccin::Mocha::subtext0;
constexpr uint16_t ACCENT_APPLE_TV = Catppuccin::Mocha::blue;
constexpr uint16_t ACCENT_BLE = Catppuccin::Mocha::teal;
constexpr uint16_t ACCENT_TV = Catppuccin::Mocha::mauve;
constexpr uint16_t BLE_WAIT = Catppuccin::Mocha::yellow;
constexpr uint16_t BATTERY_OK = Catppuccin::Mocha::green;
constexpr uint16_t BATTERY_LOW = Catppuccin::Mocha::red;
}  // namespace Theme
