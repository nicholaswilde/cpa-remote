#include "ble_remote.h"

#include <BleKeyboard.h>
#include <NimBLEDevice.h>
#include <stdint.h>
#include <stdio.h>

#include "config.h"

namespace {

struct HeldBleKey {
  bool active = false;
  bool isMedia = false;
  uint8_t keyCode = 0;
  const MediaKeyReport* mediaKey = nullptr;
};

BleKeyboard bleKeyboard(BLE_DEVICE_NAME, BLE_MANUFACTURER, 100);
bool started = false;
bool radioEnabled = true;
bool advertisingAllowed = false;
HeldBleKey heldKey;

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

bool lookupBleNavKey(char key, bool* isMediaOut, uint8_t* keyCodeOut,
                     const MediaKeyReport** mediaKeyOut, const char** labelOut) {
  *isMediaOut = false;
  *keyCodeOut = 0;
  *mediaKeyOut = nullptr;
  *labelOut = "";

  switch (key) {
    case ';':
      *keyCodeOut = KEY_UP_ARROW;
      *labelOut = "UP";
      return true;
    case '.':
      *keyCodeOut = KEY_DOWN_ARROW;
      *labelOut = "DOWN";
      return true;
    case ',':
      *keyCodeOut = KEY_LEFT_ARROW;
      *labelOut = "LEFT";
      return true;
    case '/':
      *keyCodeOut = KEY_RIGHT_ARROW;
      *labelOut = "RIGHT";
      return true;
    case '\n':
      *keyCodeOut = KEY_RETURN;
      *labelOut = "OK";
      return true;
    case ' ':
      *isMediaOut = true;
      *mediaKeyOut = &KEY_MEDIA_PLAY_PAUSE;
      *labelOut = "PLAY/PAUSE";
      return true;
    case '\b':
      *keyCodeOut = KEY_ESC;
      *labelOut = "MENU";
      return true;
    case 'h':
    case 'H':
      *isMediaOut = true;
      *mediaKeyOut = &KEY_MEDIA_WWW_HOME;
      *labelOut = "HOME";
      return true;
    case 'x':
    case 'X':
      *isMediaOut = true;
      *mediaKeyOut = &KEY_MEDIA_STOP;
      *labelOut = "STOP";
      return true;
    case 'b':
    case 'B':
      *keyCodeOut = KEY_LEFT_ARROW;
      *labelOut = "SCRUB-";
      return true;
    case 'f':
    case 'F':
      *keyCodeOut = KEY_RIGHT_ARROW;
      *labelOut = "SCRUB+";
      return true;
    case ']':
      *isMediaOut = true;
      *mediaKeyOut = &KEY_MEDIA_NEXT_TRACK;
      *labelOut = "NEXT";
      return true;
    case '[':
      *isMediaOut = true;
      *mediaKeyOut = &KEY_MEDIA_PREVIOUS_TRACK;
      *labelOut = "PREV";
      return true;
    case 's':
    case 'S':
      *isMediaOut = true;
      *mediaKeyOut = &KEY_MEDIA_WWW_SEARCH;
      *labelOut = "SEARCH";
      return true;
    case '=':
    case '+':
      *isMediaOut = true;
      *mediaKeyOut = &KEY_MEDIA_VOLUME_UP;
      *labelOut = "VOL+";
      return true;
    case '-':
    case '_':
      *isMediaOut = true;
      *mediaKeyOut = &KEY_MEDIA_VOLUME_DOWN;
      *labelOut = "VOL-";
      return true;
    case 'm':
    case 'M':
      *isMediaOut = true;
      *mediaKeyOut = &KEY_MEDIA_MUTE;
      *labelOut = "MUTE";
      return true;
    default:
      return false;
  }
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
  bleReleaseHeldKey();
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
  bleReleaseHeldKey();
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

  if (key == 'r' || key == 'R') {
    bleReleaseHeldKey();
    bleKeyboard.write(KEY_MEDIA_WWW_HOME);
    delay(80);
    bleKeyboard.write(KEY_MEDIA_WWW_HOME);
    writeLabel(labelOut, labelLen, "RECENTS");
    return true;
  }

  bool isMedia = false;
  uint8_t keyCode = 0;
  const MediaKeyReport* mediaKey = nullptr;
  const char* label = nullptr;
  if (!lookupBleNavKey(key, &isMedia, &keyCode, &mediaKey, &label)) {
    return false;
  }

  if (isMedia) {
    return sendMediaWithLabel(*mediaKey, label, labelOut, labelLen);
  }
  return sendKeyWithLabel(keyCode, label, labelOut, labelLen);
}

bool blePressNavKey(char key, char* labelOut, size_t labelLen) {
  if (!bleIsConnected()) {
    return false;
  }

  bool isMedia = false;
  uint8_t keyCode = 0;
  const MediaKeyReport* mediaKey = nullptr;
  const char* label = nullptr;
  if (!lookupBleNavKey(key, &isMedia, &keyCode, &mediaKey, &label)) {
    return false;
  }

  bleReleaseHeldKey();
  if (isMedia) {
    bleKeyboard.press(*mediaKey);
    heldKey.active = true;
    heldKey.isMedia = true;
    heldKey.keyCode = 0;
    heldKey.mediaKey = mediaKey;
  } else {
    bleKeyboard.press(keyCode);
    heldKey.active = true;
    heldKey.isMedia = false;
    heldKey.keyCode = keyCode;
    heldKey.mediaKey = nullptr;
  }
  writeLabel(labelOut, labelLen, label);
  return true;
}

void bleReleaseHeldKey() {
  if (!heldKey.active) {
    return;
  }
  // BleKeyboard::releaseAll() does not send _mediaKeyReport, so release explicitly.
  if (bleIsConnected()) {
    if (heldKey.isMedia && heldKey.mediaKey != nullptr) {
      bleKeyboard.release(*heldKey.mediaKey);
    } else if (!heldKey.isMedia && heldKey.keyCode != 0) {
      bleKeyboard.release(heldKey.keyCode);
    }
  }
  heldKey = HeldBleKey{};
}

bool bleHasHeldKey() {
  return heldKey.active;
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

bool bleClearTextField(char* labelOut, size_t labelLen) {
  if (!bleIsConnected()) {
    return false;
  }

  bleReleaseHeldKey();
  bleKeyboard.press(KEY_LEFT_GUI);
  bleKeyboard.press('a');
  delay(20);
  bleKeyboard.release('a');
  bleKeyboard.release(KEY_LEFT_GUI);
  delay(20);
  bleKeyboard.write(KEY_BACKSPACE);
  writeLabel(labelOut, labelLen, "CLEAR");
  return true;
}
