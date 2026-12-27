#include "ble_remote.h"

#include <BleKeyboard.h>
#include <NimBLEDevice.h>
#include <stdint.h>
#include <stdio.h>

#include "config.h"

namespace {

BleKeyboard bleKeyboard(BLE_DEVICE_NAME, BLE_MANUFACTURER, 100);
bool started = false;
bool radioEnabled = true;
bool advertisingAllowed = false;

uint8_t clampBattery(int batteryPct) {
  if (batteryPct < 0) {
    return 0;
  }
  if (batteryPct > 100) {
    return 100;
  }
  return static_cast<uint8_t>(batteryPct);
}

void writeLabel(char* out, size_t outLen, const char* text) {
  if (out != nullptr && outLen > 0) {
    snprintf(out, outLen, "%s", text);
  }
}

bool sendKeyWithLabel(uint8_t code, const char* label, char* labelOut, size_t labelLen) {
  bleKeyboard.write(code);
  writeLabel(labelOut, labelLen, label);
  return true;
}

bool sendMediaWithLabel(const MediaKeyReport key, const char* label, char* labelOut,
                        size_t labelLen) {
  bleKeyboard.write(key);
  writeLabel(labelOut, labelLen, label);
  return true;
}

}  // namespace

void bleInit(int batteryPct, const char* deviceName) {
  radioEnabled = true;
  if (!started) {
    if (deviceName != nullptr && deviceName[0] != '\0') {
      bleKeyboard.setName(deviceName);
    }
    bleKeyboard.setBatteryLevel(clampBattery(batteryPct));
    bleKeyboard.begin();
    // Bonding + Secure Connections (Just Works) required by Apple TV / tvOS.
    NimBLEDevice::setSecurityAuth(true, false, true);
    started = true;
  } else {
    bleSetBatteryLevel(batteryPct);
  }
  bleSetAdvertising(true);
}

bool bleIsStarted() {
  return started;
}

bool bleIsConnected() {
  return started && radioEnabled && bleKeyboard.isConnected();
}

bool bleIsAdvertising() {
  if (!started) {
    return false;
  }
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  return adv != nullptr && adv->isAdvertising();
}

void bleSetAdvertising(bool allowed) {
  advertisingAllowed = allowed && radioEnabled;
  if (!started) {
    return;
  }

  NimBLEServer* server = NimBLEDevice::getServer();
  if (server != nullptr) {
    server->advertiseOnDisconnect(advertisingAllowed);
  }

  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  if (advertisingAllowed) {
    if (!bleKeyboard.isConnected() && adv != nullptr && !adv->isAdvertising()) {
      NimBLEDevice::startAdvertising();
    }
  } else if (adv != nullptr && adv->isAdvertising()) {
    NimBLEDevice::stopAdvertising();
  }
}

void bleDisable() {
  radioEnabled = false;
  advertisingAllowed = false;
  if (!started) {
    return;
  }

  NimBLEServer* server = NimBLEDevice::getServer();
  if (server != nullptr) {
    server->advertiseOnDisconnect(false);
    const auto peers = server->getPeerDevices();
    for (uint16_t connId : peers) {
      server->disconnect(connId);
    }
  }

  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  if (adv != nullptr && adv->isAdvertising()) {
    NimBLEDevice::stopAdvertising();
  }
}

void bleSetBatteryLevel(int batteryPct) {
  if (started) {
    bleKeyboard.setBatteryLevel(clampBattery(batteryPct));
  }
}

void bleClearBonds() {
  if (!started) {
    return;
  }

  NimBLEServer* server = NimBLEDevice::getServer();
  if (server != nullptr) {
    const auto peers = server->getPeerDevices();
    for (uint16_t connId : peers) {
      server->disconnect(connId);
    }
  }

  NimBLEDevice::deleteAllBonds();
  if (radioEnabled && advertisingAllowed) {
    NimBLEDevice::startAdvertising();
  }
}

bool bleSendNavKey(char key, char* labelOut, size_t labelLen) {
  if (!bleIsConnected()) {
    return false;
  }

  switch (key) {
    case ';':
      return sendKeyWithLabel(KEY_UP_ARROW, "UP", labelOut, labelLen);
    case '.':
      return sendKeyWithLabel(KEY_DOWN_ARROW, "DOWN", labelOut, labelLen);
    case ',':
      return sendKeyWithLabel(KEY_LEFT_ARROW, "LEFT", labelOut, labelLen);
    case '/':
      return sendKeyWithLabel(KEY_RIGHT_ARROW, "RIGHT", labelOut, labelLen);
    case '\n':
      return sendKeyWithLabel(KEY_RETURN, "OK", labelOut, labelLen);
    case ' ':
      return sendMediaWithLabel(KEY_MEDIA_PLAY_PAUSE, "PLAY/PAUSE", labelOut, labelLen);
    case '\b':
      return sendKeyWithLabel(KEY_ESC, "MENU", labelOut, labelLen);
    case 'h':
    case 'H':
      return sendMediaWithLabel(KEY_MEDIA_WWW_HOME, "HOME", labelOut, labelLen);
    default:
      return false;
  }
}

bool bleSendTypeKey(char key, bool fnHeld, char* labelOut, size_t labelLen) {
  if (!bleIsConnected()) {
    return false;
  }

  if (fnHeld) {
    switch (key) {
      case ';':
        return sendKeyWithLabel(KEY_UP_ARROW, "UP", labelOut, labelLen);
      case '.':
        return sendKeyWithLabel(KEY_DOWN_ARROW, "DOWN", labelOut, labelLen);
      case ',':
        return sendKeyWithLabel(KEY_LEFT_ARROW, "LEFT", labelOut, labelLen);
      case '/':
        return sendKeyWithLabel(KEY_RIGHT_ARROW, "RIGHT", labelOut, labelLen);
      case '\b':
        return sendKeyWithLabel(KEY_ESC, "ESC", labelOut, labelLen);
      default:
        break;
    }
  }

  switch (key) {
    case '\n':
      return sendKeyWithLabel(KEY_RETURN, "Enter", labelOut, labelLen);
    case '\b':
      return sendKeyWithLabel(KEY_BACKSPACE, "Backspace", labelOut, labelLen);
    case ' ':
      return sendKeyWithLabel(' ', "Space", labelOut, labelLen);
    default:
      break;
  }

  if (key >= 0x21 && key <= 0x7E) {
    bleKeyboard.write(static_cast<uint8_t>(key));
    if (labelOut != nullptr && labelLen > 0) {
      snprintf(labelOut, labelLen, "%c", key);
    }
    return true;
  }

  return false;
}
