#include "app_prefs.h"

#include <Preferences.h>

#include "config.h"

AppPrefs loadAppPrefs() {
  AppPrefs out;
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, true)) {
    out.soundEnabled = prefs.getBool("sound", true);
    out.lastDevice = prefs.getString("last_dev", "").c_str();
    out.brightness = sanitizeBrightness(prefs.getUChar("bright", BRIGHTNESS_DEFAULT));
    out.dimTimeoutSec = sanitizeDimTimeout(prefs.getUShort("dim_s", DIM_TIMEOUT_DEFAULT_SEC));
    out.offTimeoutSec = sanitizeOffTimeout(prefs.getUShort("off_s", OFF_TIMEOUT_DEFAULT_SEC));
    out.bleEnabled = prefs.getBool("ble_en", BLE_DEFAULT_ENABLED);
    out.wifiTimeoutSec = sanitizeWifiTimeout(prefs.getUShort("wifi_to", WIFI_TIMEOUT_DEFAULT_SEC));
    out.irRxPin = sanitizeIrRxPin(prefs.getUChar("ir_rx", IR_RX_DEFAULT_PIN));
    out.imuWakeEnabled = prefs.getBool("imu_wk", true);
    out.flipMuteEnabled = prefs.getBool("imu_fm", false);
    out.voiceSttEnabled = prefs.getBool("stt_en", false);
    out.sttUrl = prefs.getString("stt_url", "").c_str();
    out.haUrl = prefs.getString("ha_url", "").c_str();
    out.haToken = prefs.getString("ha_tok", "").c_str();
    out.haStatePollEnabled = prefs.getBool("ha_poll", true);
    out.menuOrder = parseMenuOrder(prefs.getString("menu_ord", "").c_str());
    out.hiddenMenus = parseMenuOrder(prefs.getString("menu_hid", "").c_str());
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

void saveBrightness(uint8_t brightness) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    prefs.putUChar("bright", sanitizeBrightness(brightness));
    prefs.end();
  }
}

void saveDimTimeoutSec(uint16_t seconds) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    prefs.putUShort("dim_s", sanitizeDimTimeout(seconds));
    prefs.end();
  }
}

void saveOffTimeoutSec(uint16_t seconds) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    prefs.putUShort("off_s", sanitizeOffTimeout(seconds));
    prefs.end();
  }
}

void saveBleEnabled(bool enabled) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    prefs.putBool("ble_en", enabled);
    prefs.end();
  }
}

void saveWifiTimeoutSec(uint16_t seconds) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    prefs.putUShort("wifi_to", sanitizeWifiTimeout(seconds));
    prefs.end();
  }
}

uint8_t sanitizeIrRxPin(uint8_t pin) {
  return pin == GROVE_PIN_G2 ? GROVE_PIN_G2 : GROVE_PIN_G1;
}

void saveIrRxPin(uint8_t pin) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    prefs.putUChar("ir_rx", sanitizeIrRxPin(pin));
    prefs.end();
  }
}

void saveImuWakeEnabled(bool enabled) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    prefs.putBool("imu_wk", enabled);
    prefs.end();
  }
}

void saveFlipMuteEnabled(bool enabled) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    prefs.putBool("imu_fm", enabled);
    prefs.end();
  }
}

void saveVoiceSttEnabled(bool enabled) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    prefs.putBool("stt_en", enabled);
    prefs.end();
  }
}

void saveSttUrl(const std::string& url) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    if (url.empty()) {
      prefs.remove("stt_url");
    } else {
      prefs.putString("stt_url", url.c_str());
    }
    prefs.end();
  }
}

void saveHaUrl(const std::string& url) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    if (url.empty()) {
      prefs.remove("ha_url");
    } else {
      prefs.putString("ha_url", url.c_str());
    }
    prefs.end();
  }
}

void saveHaToken(const std::string& token) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    if (token.empty()) {
      prefs.remove("ha_tok");
    } else {
      prefs.putString("ha_tok", token.c_str());
    }
    prefs.end();
  }
}

void saveHaStatePollEnabled(bool enabled) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    prefs.putBool("ha_poll", enabled);
    prefs.end();
  }
}

void saveMenuOrder(const std::vector<std::string>& order) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    const std::string encoded = serializeMenuOrder(order);
    if (encoded.empty()) {
      prefs.remove("menu_ord");
    } else {
      prefs.putString("menu_ord", encoded.c_str());
    }
    prefs.end();
  }
}

void saveHiddenMenus(const std::vector<std::string>& hidden) {
  Preferences prefs;
  if (prefs.begin(APP_NVS_NAMESPACE, false)) {
    const std::string encoded = serializeMenuOrder(hidden);
    if (encoded.empty()) {
      prefs.remove("menu_hid");
    } else {
      prefs.putString("menu_hid", encoded.c_str());
    }
    prefs.end();
  }
}
