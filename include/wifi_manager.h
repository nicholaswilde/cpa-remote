#pragma once

#include <stdint.h>

#include <string>
#include <vector>

#include "config_loader.h"
#include "ir_types.h"

// Keep WiFi/WebServer/DNSServer/ESPmDNS/Improv/Preferences/Update headers
// isolated inside src/wifi_manager.cpp to avoid collisions with M5Cardputer.

enum class WifiState {
  IDLE,
  DISCONNECTED,
  CONNECTING,
  CONNECTED,
  AP_MODE,
};

struct WifiSnapshot {
  WifiState state = WifiState::IDLE;
  std::string ssid;
  std::string apSsid;
  std::string ip;
  std::string hostname;
  int8_t rssi = -100;
  bool hasCredentials = false;
  std::string lastError;
};

enum class ApiCommandTransport {
  IR,
  BLE_NAV,
  MACRO,
  BLE_TYPE_TEXT,
  WEBHOOK,
};

struct RemoteSendRequest {
  ApiCommandTransport transport = ApiCommandTransport::IR;
  std::string deviceName;
  std::string label;
  char key = 0;
  IrCommand irCommand;
  std::string text;
  bool clearBeforeType = false;
  bool submitAfterType = false;
};

struct WifiAppHooks {
  const std::vector<Device>* (*getDevices)() = nullptr;
  ConfigSource (*getConfigSource)() = nullptr;
  bool (*isBleEnabled)() = nullptr;
  bool (*isBleConnected)() = nullptr;
  bool (*reloadConfig)() = nullptr;
  std::string (*getSttUrl)() = nullptr;
  bool (*setSttUrl)(const std::string& url, std::string* errorOut) = nullptr;
  bool (*isSttEnabled)() = nullptr;
  std::string (*getHaUrl)() = nullptr;
  bool (*hasHaToken)() = nullptr;
  std::string (*getHaToken)() = nullptr;
  bool (*setHaConfig)(const std::string& url, bool updateToken, const std::string& token,
                      std::string* errorOut) = nullptr;
  void (*setWifiTimeoutSec)(uint16_t seconds) = nullptr;
};

class WifiManager {
 public:
  WifiManager();
  ~WifiManager();

  WifiManager(const WifiManager&) = delete;
  WifiManager& operator=(const WifiManager&) = delete;

  void begin(const char* configSourceLabel = "");
  void update();
  void feedImprovByte(uint8_t byte);
  void setAppHooks(const WifiAppHooks& hooks);
  void setConfigSource(const char* configSourceLabel);
  bool popQueuedCommand(RemoteSendRequest* out);
  void startAPMode(bool manual = true);
  void reconnect();
  void connectManual(const char* ssid, const char* password);
  void cancelManualConnect();
  void stopWifi();
  void forgetCredentials();
  void setIdleTimeoutSec(uint16_t seconds);
  uint16_t getIdleTimeoutSec() const;
  void touchActivity();

  void getSavedCredentials(std::string& ssidOut, std::string& passOut) const;
  WifiState getState() const;
  WifiSnapshot getSnapshot() const;
  bool isActiveServer() const;

 private:
  struct Impl;
  Impl* impl_;
};
