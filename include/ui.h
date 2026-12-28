#pragma once

#include <stddef.h>

#include <string>
#include <vector>

#include "app_prefs.h"
#include "config.h"
#include "ha_utils.h"
#include "ir_types.h"
#include "wifi_manager.h"

enum class SettingsItem : size_t {
  WIFI = 0,
  WIFI_ALWAYS_ON,
  HOME_ASSISTANT,
  HA_STATE_POLL,
  WIFI_TIMEOUT,
  MANUAL_WIFI,
  START_AP,
  WIFI_STATUS,
  FORGET_WIFI,
  BLE_RADIO,
  BRIGHTNESS,
  AUTO_DIM,
  SCREEN_OFF,
  IMU_WAKE,
  FLIP_MUTE,
  SOUND,
  IR_LEARN,
  IR_RX_PIN,
  VOICE_STT,
  MENU_ORDER,
  RELOAD_CONFIG,
  ABOUT,
  COUNT,
};

constexpr size_t SETTINGS_ITEM_COUNT = static_cast<size_t>(SettingsItem::COUNT);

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

enum class IrLearnStep {
  ENTER_REMOTE_NAME,
  WAIT_SIGNAL,
  NAME_BUTTON,
  SAVED,
  SAVE_FAILED,
};

struct IrLearnView {
  IrLearnStep step = IrLearnStep::ENTER_REMOTE_NAME;
  uint8_t rxPin = IR_RX_DEFAULT_PIN;
  std::string remoteName;
  std::string inputBuffer;
  std::string savedPath;
  std::string storageName;
  std::string errorText;
  std::string lastSummary;
  size_t capturedCount = 0;
  bool cursorVisible = true;
};

struct BleVoiceOverlay {
  bool recording = false;
  bool transcribing = false;
  uint8_t levelPct = 0;
};

enum class HaSetupStep {
  WAIT_URL,
  WAIT_TOKEN,
  SAVED,
};

struct HaSetupView {
  HaSetupStep step = HaSetupStep::WAIT_URL;
  std::string url;
  std::string inputBuffer;
  std::string errorText;
  bool hasExistingToken = false;
  bool clearExistingToken = false;
  bool tokenSavedResult = false;
  bool maskToken = true;
  bool cursorVisible = true;
};

void uiInit();
void uiReadRowRGB(int16_t y, uint8_t* rgbBuf);
void uiDrawLauncher(const std::vector<Device>& devices, size_t selected, int batteryPct,
                    const char* sourceLabel = "", WifiState wifiState = WifiState::IDLE);
void uiDrawRemote(const Device& device, const char* statusText, int batteryPct, size_t page = 0,
                  WifiState wifiState = WifiState::IDLE,
                  const std::vector<HaEntityState>* commandStates = nullptr);
void uiDrawBleRemote(const Device& device, bool connected, bool typeMode, const char* statusText,
                     int batteryPct, WifiState wifiState = WifiState::IDLE,
                     const char* nowPlayingText = nullptr,
                     const BleVoiceOverlay* voice = nullptr, bool voiceEnabled = false);
void uiDrawWifiScreen(const WifiSnapshot& wifi, int batteryPct);
void uiDrawSettings(size_t selected, const WifiSnapshot& wifi, int batteryPct,
                    const AppPrefs& prefs, bool bleConnected,
                    const char* configReloadLabel = "", bool imuAvailable = true,
                    const char* sttSourceLabel = "None",
                    const char* haSourceLabel = "None", bool haTokenSet = false,
                    size_t hiddenMenuCount = 0);
void uiDrawWifiManual(const WifiManualView& view, WifiState wifiState, int batteryPct);
void uiDrawHaSetup(const HaSetupView& view, WifiState wifiState, int batteryPct);
void uiDrawAbout(WifiState wifiState, int batteryPct, const char* configSourceName,
                 size_t deviceCount);
void uiDrawMenuOrder(const std::vector<Device>& devices, size_t selected, bool grabbed,
                     WifiState wifiState, int batteryPct);
void uiDrawIrLearn(const IrLearnView& view, WifiState wifiState, int batteryPct);
