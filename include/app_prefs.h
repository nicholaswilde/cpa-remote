#pragma once

#include <stdint.h>

#include <string>

#include "power_policy.h"

struct AppPrefs {
  bool soundEnabled = true;
  std::string lastDevice;
  uint8_t brightness = BRIGHTNESS_DEFAULT;
  uint16_t dimTimeoutSec = DIM_TIMEOUT_DEFAULT_SEC;
  uint16_t offTimeoutSec = OFF_TIMEOUT_DEFAULT_SEC;
  bool bleEnabled = BLE_DEFAULT_ENABLED;
  uint16_t wifiTimeoutSec = WIFI_TIMEOUT_DEFAULT_SEC;
};

AppPrefs loadAppPrefs();
void saveSoundEnabled(bool enabled);
void saveLastDevice(const std::string& deviceName);
void saveBrightness(uint8_t brightness);
void saveDimTimeoutSec(uint16_t seconds);
void saveOffTimeoutSec(uint16_t seconds);
void saveBleEnabled(bool enabled);
void saveWifiTimeoutSec(uint16_t seconds);
