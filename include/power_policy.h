#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

enum class DisplayPowerState {
  ACTIVE,
  DIMMED,
  OFF,
};

constexpr uint8_t BRIGHTNESS_PRESETS[] = {26, 64, 128, 192, 255};
constexpr size_t BRIGHTNESS_PRESET_COUNT =
    sizeof(BRIGHTNESS_PRESETS) / sizeof(BRIGHTNESS_PRESETS[0]);
constexpr uint8_t BRIGHTNESS_DEFAULT = 192;
constexpr uint8_t DISPLAY_DIM_BRIGHTNESS = 12;

constexpr uint16_t DIM_TIMEOUT_PRESETS[] = {0, 15, 30, 60, 120};
constexpr size_t DIM_TIMEOUT_PRESET_COUNT =
    sizeof(DIM_TIMEOUT_PRESETS) / sizeof(DIM_TIMEOUT_PRESETS[0]);
constexpr uint16_t DIM_TIMEOUT_DEFAULT_SEC = 30;

constexpr uint16_t OFF_TIMEOUT_PRESETS[] = {0, 30, 60, 120, 300};
constexpr size_t OFF_TIMEOUT_PRESET_COUNT =
    sizeof(OFF_TIMEOUT_PRESETS) / sizeof(OFF_TIMEOUT_PRESETS[0]);
constexpr uint16_t OFF_TIMEOUT_DEFAULT_SEC = 60;

constexpr uint16_t WIFI_TIMEOUT_PRESETS[] = {0, 180, 300, 600, 900};
constexpr size_t WIFI_TIMEOUT_PRESET_COUNT =
    sizeof(WIFI_TIMEOUT_PRESETS) / sizeof(WIFI_TIMEOUT_PRESETS[0]);
constexpr uint16_t WIFI_TIMEOUT_DEFAULT_SEC = 300;

constexpr bool BLE_DEFAULT_ENABLED = true;

template <typename T, size_t N>
inline T sanitizePreset(T value, const T (&presets)[N], T fallback) {
  for (size_t i = 0; i < N; ++i) {
    if (presets[i] == value) {
      return value;
    }
  }
  return fallback;
}

template <typename T, size_t N>
inline T cyclePreset(T current, const T (&presets)[N], int delta) {
  size_t idx = 0;
  bool found = false;
  for (size_t i = 0; i < N; ++i) {
    if (presets[i] == current) {
      idx = i;
      found = true;
      break;
    }
  }
  if (!found) {
    return presets[0];
  }
  const int count = static_cast<int>(N);
  int step = delta % count;
  int next = (static_cast<int>(idx) + step + count) % count;
  return presets[static_cast<size_t>(next)];
}

inline uint8_t sanitizeBrightness(uint8_t value) {
  return sanitizePreset(value, BRIGHTNESS_PRESETS, BRIGHTNESS_DEFAULT);
}

inline uint16_t sanitizeDimTimeout(uint16_t seconds) {
  return sanitizePreset(seconds, DIM_TIMEOUT_PRESETS, DIM_TIMEOUT_DEFAULT_SEC);
}

inline uint16_t sanitizeOffTimeout(uint16_t seconds) {
  return sanitizePreset(seconds, OFF_TIMEOUT_PRESETS, OFF_TIMEOUT_DEFAULT_SEC);
}

inline uint16_t sanitizeWifiTimeout(uint16_t seconds) {
  return sanitizePreset(seconds, WIFI_TIMEOUT_PRESETS, WIFI_TIMEOUT_DEFAULT_SEC);
}

inline uint8_t cycleBrightness(uint8_t current, int delta) {
  return cyclePreset(sanitizeBrightness(current), BRIGHTNESS_PRESETS, delta);
}

inline uint16_t cycleDimTimeout(uint16_t current, int delta) {
  return cyclePreset(sanitizeDimTimeout(current), DIM_TIMEOUT_PRESETS, delta);
}

inline uint16_t cycleOffTimeout(uint16_t current, int delta) {
  return cyclePreset(sanitizeOffTimeout(current), OFF_TIMEOUT_PRESETS, delta);
}

inline uint16_t cycleWifiTimeout(uint16_t current, int delta) {
  return cyclePreset(sanitizeWifiTimeout(current), WIFI_TIMEOUT_PRESETS, delta);
}

inline uint8_t computeDimBrightness(uint8_t activeBrightness) {
  return activeBrightness < DISPLAY_DIM_BRIGHTNESS ? activeBrightness : DISPLAY_DIM_BRIGHTNESS;
}

inline bool isIdleTimeoutExpired(uint32_t nowMs, uint32_t lastActivityMs, uint16_t timeoutSec) {
  if (timeoutSec == 0) {
    return false;
  }
  const uint32_t elapsedMs = nowMs - lastActivityMs;
  return elapsedMs >= static_cast<uint32_t>(timeoutSec) * 1000UL;
}

inline DisplayPowerState evaluateDisplayPower(uint32_t nowMs, uint32_t lastActivityMs,
                                              uint16_t dimTimeoutSec, uint16_t offTimeoutSec) {
  if (isIdleTimeoutExpired(nowMs, lastActivityMs, offTimeoutSec)) {
    return DisplayPowerState::OFF;
  }
  if (isIdleTimeoutExpired(nowMs, lastActivityMs, dimTimeoutSec)) {
    return DisplayPowerState::DIMMED;
  }
  return DisplayPowerState::ACTIVE;
}

inline void formatBrightnessLabel(uint8_t brightness, char* buf, size_t bufLen) {
  if (buf == nullptr || bufLen == 0) {
    return;
  }
  const char* label = nullptr;
  switch (brightness) {
    case 26:
      label = "10%";
      break;
    case 64:
      label = "25%";
      break;
    case 128:
      label = "50%";
      break;
    case 192:
      label = "75%";
      break;
    case 255:
      label = "100%";
      break;
    default:
      break;
  }
  if (label != nullptr) {
    snprintf(buf, bufLen, "%s", label);
    return;
  }
  const unsigned pct = (static_cast<unsigned>(brightness) * 100U + 127U) / 255U;
  snprintf(buf, bufLen, "%u%%", pct);
}

inline void formatTimeoutLabel(uint16_t seconds, char* buf, size_t bufLen) {
  if (buf == nullptr || bufLen == 0) {
    return;
  }
  if (seconds == 0) {
    snprintf(buf, bufLen, "Off");
  } else if (seconds % 60 == 0) {
    snprintf(buf, bufLen, "%um", static_cast<unsigned>(seconds / 60));
  } else {
    snprintf(buf, bufLen, "%us", static_cast<unsigned>(seconds));
  }
}

inline bool isWifiAlwaysOn(uint16_t wifiTimeoutSec) {
  return sanitizeWifiTimeout(wifiTimeoutSec) == 0;
}

inline uint16_t toggleWifiAlwaysOn(uint16_t currentTimeoutSec) {
  return isWifiAlwaysOn(currentTimeoutSec) ? WIFI_TIMEOUT_DEFAULT_SEC : 0;
}

inline void formatWifiTimeoutLabel(uint16_t seconds, char* buf, size_t bufLen) {
  if (buf == nullptr || bufLen == 0) {
    return;
  }
  if (seconds == 0) {
    snprintf(buf, bufLen, "Always On");
    return;
  }
  formatTimeoutLabel(seconds, buf, bufLen);
}

inline const char* formatWifiDisconnectReason(uint8_t reason) {
  switch (reason) {
    case 0:
    case 8:  // WIFI_REASON_ASSOC_LEAVE
      return "";
    case 201:  // WIFI_REASON_NO_AP_FOUND
      return "SSID not found";
    case 2:    // WIFI_REASON_AUTH_EXPIRE
    case 15:   // WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT
    case 202:  // WIFI_REASON_AUTH_FAIL
    case 204:  // WIFI_REASON_HANDSHAKE_TIMEOUT
      return "Auth / wrong pass";
    case 200:  // WIFI_REASON_BEACON_TIMEOUT
      return "Weak signal / lost";
    case 203:  // WIFI_REASON_ASSOC_FAIL
    case 205:  // WIFI_REASON_CONNECTION_FAIL
      return "Assoc / conn failed";
    default:
      return "Conn failed";
  }
}
