#include "ble_remote.h"

#include <BleKeyboard.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <esp_mac.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "ble_profile_utils.h"
#include "config.h"
#include "nimble/nimble/host/include/host/ble_hs_id.h"

namespace {

struct HeldBleKey {
  bool active = false;
  bool isMedia = false;
  uint8_t keyCode = 0;
  const MediaKeyReport* mediaKey = nullptr;
};

constexpr const char* BLE_NVS_NAMESPACE = "cpa_ble";

BleKeyboard bleKeyboard(BLE_DEVICE_NAME, BLE_MANUFACTURER, 100);
bool started = false;
bool radioEnabled = true;
bool advertisingAllowed = false;
uint8_t activeSlot = 0;
std::string activeAdvName;
HeldBleKey heldKey;

void slotNvsKey(uint8_t slot, char out[4]) {
  snprintf(out, 4, "p%u", static_cast<unsigned>(sanitizeBleSlot(slot)));
}

bool loadSlotPeerAddr(uint8_t slot, uint8_t* typeOut, uint8_t addrOut[6]) {
  Preferences prefs;
  if (!prefs.begin(BLE_NVS_NAMESPACE, true)) {
    return false;
  }
  char key[4];
  slotNvsKey(slot, key);
  uint8_t buf[7] = {};
  const size_t n = prefs.getBytes(key, buf, sizeof(buf));
  prefs.end();
  if (n != sizeof(buf)) {
    return false;
  }
  if (typeOut != nullptr) {
    *typeOut = buf[0];
  }
  memcpy(addrOut, buf + 1, 6);
  return true;
}

void saveSlotPeerAddr(uint8_t slot, uint8_t type, const uint8_t addr[6]) {
  Preferences prefs;
  if (!prefs.begin(BLE_NVS_NAMESPACE, false)) {
    return;
  }
  char key[4];
  slotNvsKey(slot, key);
  uint8_t buf[7];
  buf[0] = type;
  memcpy(buf + 1, addr, 6);
  prefs.putBytes(key, buf, sizeof(buf));
  prefs.end();
}

void eraseSlotPeerAddr(uint8_t slot) {
  Preferences prefs;
  if (!prefs.begin(BLE_NVS_NAMESPACE, false)) {
    return;
  }
  char key[4];
  slotNvsKey(slot, key);
  prefs.remove(key);
  prefs.end();
}

bool hasAnyOtherSlotPeer(uint8_t exceptSlot) {
  const uint8_t skip = sanitizeBleSlot(exceptSlot);
  uint8_t type = 0;
  uint8_t addr[6] = {};
  for (uint8_t s = 0; s < MAX_BLE_SLOTS; ++s) {
    if (s != skip && loadSlotPeerAddr(s, &type, addr)) {
      return true;
    }
  }
  return false;
}

void applySlotIdentity(uint8_t slot, const char* advName) {
  const uint8_t targetSlot = sanitizeBleSlot(slot);
  const std::string nameStr =
      (advName != nullptr && advName[0] != '\0') ? advName : BLE_DEVICE_NAME;

  bleReleaseHeldKey();
  bool needSettle = false;
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  if (adv != nullptr && adv->isAdvertising()) {
    NimBLEDevice::stopAdvertising();
    needSettle = true;
  }
  NimBLEServer* server = NimBLEDevice::getServer();
  if (server != nullptr) {
    server->advertiseOnDisconnect(false);
    const auto peers = server->getPeerDevices();
    if (!peers.empty()) {
      for (uint16_t connId : peers) {
        server->disconnect(connId);
      }
      needSettle = true;
    }
  }
  if (needSettle) {
    delay(40);
  }

  if (targetSlot == 0) {
    NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_PUBLIC);
  } else {
    uint8_t efuseMac[6] = {};
    esp_efuse_mac_get_default(efuseMac);
    uint8_t rnd[6] = {};
    deriveBleSlotStaticAddr(efuseMac, targetSlot, rnd);
    ble_hs_id_set_rnd(rnd);
    NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM);
  }

  NimBLEDevice::setDeviceName(nameStr);
  if (adv != nullptr) {
    adv->setName(nameStr);
  }
  activeSlot = targetSlot;
  activeAdvName = nameStr;
}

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

void bleInit(int batteryPct, const char* deviceName, uint8_t slot) {
  radioEnabled = true;
  const uint8_t targetSlot = sanitizeBleSlot(slot);
  const std::string nameStr =
      (deviceName != nullptr && deviceName[0] != '\0') ? deviceName : BLE_DEVICE_NAME;
  if (!started) {
    bleKeyboard.setName(nameStr);
    bleKeyboard.setBatteryLevel(clampBattery(batteryPct));
    bleKeyboard.begin();
    // Bonding + Secure Connections (Just Works) required by Apple TV / tvOS.
    NimBLEDevice::setSecurityAuth(true, false, true);
    started = true;
    if (targetSlot != 0) {
      applySlotIdentity(targetSlot, nameStr.c_str());
    } else {
      activeSlot = 0;
      activeAdvName = nameStr;
    }
  } else {
    bleSetBatteryLevel(batteryPct);
    if (targetSlot != activeSlot || nameStr != activeAdvName) {
      applySlotIdentity(targetSlot, nameStr.c_str());
    }
  }
  bleSetAdvertising(true);
}

uint8_t bleGetActiveSlot() {
  return activeSlot;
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

void bleSyncConnectedPeer() {
  if (!bleIsConnected()) {
    return;
  }
  NimBLEServer* server = NimBLEDevice::getServer();
  if (server == nullptr) {
    return;
  }
  const auto peers = server->getPeerDevices();
  if (peers.empty()) {
    return;
  }
  const NimBLEAddress idAddr = server->getPeerIDInfo(peers[0]).getIdAddress();
  saveSlotPeerAddr(activeSlot, idAddr.getType(), idAddr.getNative());
}

void bleClearSlotBond(uint8_t slot) {
  const uint8_t targetSlot = sanitizeBleSlot(slot);
  bleReleaseHeldKey();
  bool deletedAny = false;

  if (started && targetSlot == activeSlot) {
    NimBLEServer* server = NimBLEDevice::getServer();
    if (server != nullptr) {
      const auto peers = server->getPeerDevices();
      for (uint16_t connId : peers) {
        const NimBLEAddress idAddr = server->getPeerIDInfo(connId).getIdAddress();
        server->disconnect(connId);
        NimBLEDevice::deleteBond(idAddr);
        deletedAny = true;
      }
    }
  }

  uint8_t savedType = 0;
  uint8_t savedAddr[6] = {};
  if (loadSlotPeerAddr(targetSlot, &savedType, savedAddr)) {
    NimBLEDevice::deleteBond(NimBLEAddress(savedAddr, savedType));
    eraseSlotPeerAddr(targetSlot);
    deletedAny = true;
  }

  if (!deletedAny && started && targetSlot == 0 && !hasAnyOtherSlotPeer(0)) {
    NimBLEDevice::deleteAllBonds();
  }

  if (started && radioEnabled && advertisingAllowed && targetSlot == activeSlot) {
    NimBLEDevice::startAdvertising();
  }
}

void bleClearBonds() {
  bleReleaseHeldKey();
  if (started) {
    NimBLEServer* server = NimBLEDevice::getServer();
    if (server != nullptr) {
      const auto peers = server->getPeerDevices();
      for (uint16_t connId : peers) {
        server->disconnect(connId);
      }
    }
    NimBLEDevice::deleteAllBonds();
  }
  for (uint8_t s = 0; s < MAX_BLE_SLOTS; ++s) {
    eraseSlotPeerAddr(s);
  }
  if (started && radioEnabled && advertisingAllowed) {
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
