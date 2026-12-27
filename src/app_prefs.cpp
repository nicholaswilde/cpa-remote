#include "app_prefs.h"

#include <Preferences.h>

#include "config.h"

AppPrefs loadAppPrefs() {
  AppPrefs out;
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, true)) {
    out.soundEnabled = prefs.getBool("sound", true);
    out.lastDevice = prefs.getString("last_dev", "").c_str();
    prefs.end();
  }
  return out;
}

void saveSoundEnabled(bool enabled) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    prefs.putBool("sound", enabled);
    prefs.end();
  }
}

void saveLastDevice(const std::string& deviceName) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    prefs.putString("last_dev", deviceName.c_str());
    prefs.end();
  }
}
