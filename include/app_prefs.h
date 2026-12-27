#pragma once

#include <string>

struct AppPrefs {
  bool soundEnabled = true;
  std::string lastDevice;
};

AppPrefs loadAppPrefs();
void saveSoundEnabled(bool enabled);
void saveLastDevice(const std::string& deviceName);
