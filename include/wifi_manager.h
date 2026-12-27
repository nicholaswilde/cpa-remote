#pragma once

#include <stdint.h>

#include <string>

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
};

class WifiManager {
 public:
  WifiManager();
  ~WifiManager();

  WifiManager(const WifiManager&) = delete;
  WifiManager& operator=(const WifiManager&) = delete;

  void begin(const char* configSourceLabel = "");
  void update();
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
