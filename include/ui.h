#pragma once

#include <stddef.h>

#include <string>
#include <vector>

#include "ir_types.h"
#include "wifi_manager.h"

enum class WifiManualStep {
  WAIT_SSID,
  WAIT_PASSWORD,
  CONNECTING,
  SUCCESS,
  FAILED,
};

struct WifiManualView {
  WifiManualStep step = WifiManualStep::WAIT_SSID;
  std::string ssid;
  std::string inputBuffer;
  std::string ip;
  bool cursorVisible = true;
  bool maskPassword = false;
};

void uiInit();
void uiDrawLauncher(const std::vector<Device>& devices, size_t selected, int batteryPct,
                    const char* sourceLabel = "", WifiState wifiState = WifiState::IDLE);
void uiDrawRemote(const Device& device, const char* statusText, int batteryPct, size_t page = 0,
                  WifiState wifiState = WifiState::IDLE);
void uiDrawBleRemote(const Device& device, bool connected, bool typeMode, const char* statusText,
                     int batteryPct, WifiState wifiState = WifiState::IDLE);
void uiDrawWifiScreen(const WifiSnapshot& wifi, int batteryPct);
void uiDrawSettings(size_t selected, const WifiSnapshot& wifi, int batteryPct, bool soundEnabled);
void uiDrawWifiManual(const WifiManualView& view, WifiState wifiState, int batteryPct);
