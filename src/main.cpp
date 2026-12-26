#include <Arduino.h>
#include <IRsend.h>
#include <M5Cardputer.h>
#include <stdio.h>

#include "ble_remote.h"
#include "config.h"
#include "devices.h"
#include "ir_types.h"
#include "ui.h"

namespace {

enum class ScreenState {
  LAUNCHER,
  REMOTE,
};

IRsend irsend(IR_LED_PIN);
ScreenState currentScreen = ScreenState::LAUNCHER;
size_t selectedDevice = 0;
int batteryPct = 100;
uint32_t lastBatteryPollMs = 0;
char statusText[40] = "Ready";
bool bleTypeMode = false;
bool lastBleConnected = false;

void renderCurrentScreen() {
  if (currentScreen == ScreenState::LAUNCHER) {
    uiDrawLauncher(DEVICES, DEVICE_COUNT, selectedDevice, batteryPct);
  } else if (DEVICES[selectedDevice].mode == DeviceMode::BLE_KEYBOARD) {
    uiDrawBleRemote(DEVICES[selectedDevice], bleIsConnected(), bleTypeMode, statusText, batteryPct);
  } else {
    uiDrawRemote(DEVICES[selectedDevice], statusText, batteryPct);
  }
}

void setStatus(const char* prefix, const char* label) {
  snprintf(statusText, sizeof(statusText), "%s%s", prefix, label);
}

void transmitCommand(const IrCommand& cmd) {
  if (cmd.code == 0) {
    snprintf(statusText, sizeof(statusText), "%s (No Code)", cmd.label);
    return;
  }

  switch (cmd.protocol) {
    case IrProtocol::NEC:
      irsend.sendNEC(cmd.code, cmd.bits);
      break;
    case IrProtocol::SAMSUNG:
      irsend.sendSAMSUNG(cmd.code, cmd.bits);
      break;
    case IrProtocol::SONY:
      irsend.sendSony(cmd.code, cmd.bits);
      break;
    case IrProtocol::LG:
      irsend.sendLG(cmd.code, cmd.bits);
      break;
    case IrProtocol::RAW:
      // Placeholder: add raw timing buffer support when a RAW device is added.
      snprintf(statusText, sizeof(statusText), "%s (No Code)", cmd.label);
      return;
  }

  setStatus("Sent: ", cmd.label);
}

const IrCommand* findCommand(const Device& device, char key) {
  for (size_t i = 0; i < device.commandCount; ++i) {
    if (device.commands[i].key == key) {
      return &device.commands[i];
    }
  }
  return nullptr;
}

const IrCommand* findHybridTvCommand(char key) {
  char normalized = key;
  if (key == '+') {
    normalized = '=';
  } else if (key == '_') {
    normalized = '-';
  } else if (key == 'M') {
    normalized = 'm';
  } else if (key == 'P') {
    normalized = 'p';
  }
  if (normalized != '=' && normalized != '-' && normalized != 'm' && normalized != 'p') {
    return nullptr;
  }
  for (size_t i = 0; i < LG_TV_COMMAND_COUNT; ++i) {
    if (LG_TV_COMMANDS[i].key == normalized) {
      return &LG_TV_COMMANDS[i];
    }
  }
  return nullptr;
}

void handleKey(char key, bool fnHeld) {
  if (currentScreen == ScreenState::LAUNCHER) {
    if (key == ',') {
      if (selectedDevice > 0) {
        --selectedDevice;
        renderCurrentScreen();
      }
    } else if (key == '/') {
      if (selectedDevice + 1 < DEVICE_COUNT) {
        ++selectedDevice;
        renderCurrentScreen();
      }
    } else if (key == '\n') {
      currentScreen = ScreenState::REMOTE;
      if (DEVICES[selectedDevice].mode == DeviceMode::BLE_KEYBOARD) {
        bleInit(batteryPct);
        bleTypeMode = false;
        lastBleConnected = bleIsConnected();
        snprintf(statusText, sizeof(statusText), "%s",
                 lastBleConnected ? "BLE Connected" : "Pair: cpa-remote");
      } else {
        snprintf(statusText, sizeof(statusText), "Ready");
      }
      renderCurrentScreen();
    }
    return;
  }

  // Remote screen
  if (key == '`' || key == 0x1B) {
    currentScreen = ScreenState::LAUNCHER;
    renderCurrentScreen();
    return;
  }

  const Device& device = DEVICES[selectedDevice];
  if (device.mode == DeviceMode::BLE_KEYBOARD) {
    if (!bleTypeMode) {
      const IrCommand* tvCmd = findHybridTvCommand(key);
      if (tvCmd != nullptr) {
        transmitCommand(*tvCmd);
        setStatus("IR: ", tvCmd->label);
        renderCurrentScreen();
        return;
      }
    }

    if (!bleIsConnected()) {
      snprintf(statusText, sizeof(statusText), "Pair: cpa-remote");
      renderCurrentScreen();
      return;
    }

    char label[24] = {};
    const bool sent = bleTypeMode ? bleSendTypeKey(key, fnHeld, label, sizeof(label))
                                  : bleSendNavKey(key, label, sizeof(label));
    if (sent) {
      setStatus(bleTypeMode ? "Key: " : "BLE: ", label);
      renderCurrentScreen();
    }
    return;
  }

  const IrCommand* cmd = findCommand(device, key);
  if (cmd != nullptr) {
    transmitCommand(*cmd);
    renderCurrentScreen();
  }
}

}  // namespace

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  M5Cardputer.Display.setRotation(SCREEN_ROTATION);

  irsend.begin();
  uiInit();

  batteryPct = M5Cardputer.Power.getBatteryLevel();
  lastBatteryPollMs = millis();

  renderCurrentScreen();
}

void loop() {
  M5Cardputer.update();

  const uint32_t now = millis();
  if (now - lastBatteryPollMs >= BATTERY_POLL_INTERVAL_MS) {
    lastBatteryPollMs = now;
    const int latestPct = M5Cardputer.Power.getBatteryLevel();
    if (latestPct != batteryPct) {
      batteryPct = latestPct;
      if (bleIsStarted()) {
        bleSetBatteryLevel(batteryPct);
      }
      renderCurrentScreen();
    }
  }

  if (currentScreen == ScreenState::REMOTE &&
      DEVICES[selectedDevice].mode == DeviceMode::BLE_KEYBOARD) {
    const bool connected = bleIsConnected();
    if (connected != lastBleConnected) {
      lastBleConnected = connected;
      snprintf(statusText, sizeof(statusText), "%s",
               connected ? "BLE Connected" : "Pair: cpa-remote");
      renderCurrentScreen();
    }
  }

  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    const auto status = M5Cardputer.Keyboard.keysState();

    if (currentScreen == ScreenState::REMOTE &&
        DEVICES[selectedDevice].mode == DeviceMode::BLE_KEYBOARD) {
      if (status.tab) {
        bleTypeMode = !bleTypeMode;
        snprintf(statusText, sizeof(statusText), "%s",
                 bleIsConnected() ? (bleTypeMode ? "Type mode" : "Nav mode") : "Pair: cpa-remote");
        renderCurrentScreen();
        delay(10);
        return;
      }
      if (status.opt && status.del) {
        bleClearBonds();
        lastBleConnected = false;
        snprintf(statusText, sizeof(statusText), "Bonds cleared");
        renderCurrentScreen();
        delay(10);
        return;
      }
    }

    // Note: M5Cardputer puts ' ' into status.word in addition to setting status.space,
    // so only dispatch printable keys (including space) via status.word to avoid double-fire.
    if (status.enter) {
      handleKey('\n', status.fn);
    }
    if (status.del) {
      handleKey('\b', status.fn);
    }
    for (char c : status.word) {
      handleKey(c, status.fn);
    }
  }

  delay(10);
}
