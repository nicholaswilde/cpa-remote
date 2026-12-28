#pragma once

#include <stdint.h>

#include <string>
#include <vector>

#include "config.h"
#include "menu_order_utils.h"
#include "power_policy.h"

struct AppPrefs {
  bool soundEnabled = true;
  std::string lastDevice;
  uint8_t brightness = BRIGHTNESS_DEFAULT;
  uint16_t dimTimeoutSec = DIM_TIMEOUT_DEFAULT_SEC;
  uint16_t offTimeoutSec = OFF_TIMEOUT_DEFAULT_SEC;
  bool bleEnabled = BLE_DEFAULT_ENABLED;
  uint16_t wifiTimeoutSec = WIFI_TIMEOUT_DEFAULT_SEC;
  uint8_t irRxPin = IR_RX_DEFAULT_PIN;
  bool imuWakeEnabled = true;
  bool flipMuteEnabled = false;
  bool voiceSttEnabled = false;
  std::string sttUrl;
  std::string haUrl;
  std::string haToken;
  bool haStatePollEnabled = true;
  std::vector<std::string> menuOrder;
  std::vector<std::string> hiddenMenus;
};

AppPrefs loadAppPrefs();
void saveSoundEnabled(bool enabled);
void saveLastDevice(const std::string& deviceName);
void saveBrightness(uint8_t brightness);
void saveDimTimeoutSec(uint16_t seconds);
void saveOffTimeoutSec(uint16_t seconds);
void saveBleEnabled(bool enabled);
void saveWifiTimeoutSec(uint16_t seconds);
uint8_t sanitizeIrRxPin(uint8_t pin);
void saveIrRxPin(uint8_t pin);
void saveImuWakeEnabled(bool enabled);
void saveFlipMuteEnabled(bool enabled);
void saveVoiceSttEnabled(bool enabled);
void saveSttUrl(const std::string& url);
void saveHaUrl(const std::string& url);
void saveHaToken(const std::string& token);
void saveHaStatePollEnabled(bool enabled);
void saveMenuOrder(const std::vector<std::string>& order);
void saveHiddenMenus(const std::vector<std::string>& hidden);
