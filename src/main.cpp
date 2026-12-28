#include <Arduino.h>
#include <IRsend.h>
#include <M5Cardputer.h>
#include <ctype.h>
#include <ir_NEC.h>
#include <stdio.h>

#include "app_prefs.h"
#include "ble_profile_utils.h"
#include "ble_remote.h"
#include "config.h"
#include "config_loader.h"
#include "ha_utils.h"
#include "imu_gesture.h"
#include "ir_learn_utils.h"
#include "ir_learner.h"
#include "ir_types.h"
#include "key_edge_tracker.h"
#include "lan_http.h"
#include "macro_runner.h"
#include "menu_order_utils.h"
#include "power_policy.h"
#include "screenshot_utils.h"
#include "ui.h"
#include "voice_stt_utils.h"
#include "web_api_utils.h"
#include "webhook_utils.h"
#include "wifi_manager.h"

namespace {

enum class ScreenState {
  LAUNCHER,
  REMOTE,
  SETTINGS,
  WIFI,
  WIFI_MANUAL,
  IR_LEARN,
  HA_SETUP,
  MENU_ORDER,
  ABOUT,
};

constexpr size_t COMMANDS_PER_PAGE = 8;
constexpr uint32_t CURSOR_BLINK_INTERVAL_MS = 500;
constexpr size_t WIFI_SSID_MAX_LEN = 32;
constexpr size_t WIFI_PASS_MAX_LEN = 64;
constexpr uint32_t API_SEND_MIN_GAP_MS = 40;
constexpr uint32_t RELOAD_FEEDBACK_MS = 2000;
constexpr uint32_t NOW_PLAYING_INITIAL_DELAY_MS = 1000;
constexpr uint32_t NOW_PLAYING_POLL_INTERVAL_MS = 15000;
constexpr uint32_t BLE_TRANSIENT_STATUS_MS = 2500;
constexpr uint32_t VOICE_UI_REFRESH_MS = 120;

enum class BleTextOrigin {
  NONE,
  API,
  MACRO,
  VOICE,
};

enum class VoicePttState {
  IDLE,
  RECORDING,
  TRANSCRIBING,
};

enum class VoiceTrigger {
  NONE,
  KEY_V,
  BTN_A,
};

struct KeyRepeatState {
  bool active = false;
  char key = 0;
  bool fnHeld = false;
  uint32_t pressedAtMs = 0;
  uint32_t lastRepeatMs = 0;
  bool repeating = false;
  bool necRepeatArmed = false;

  void reset() {
    active = false;
    key = 0;
    fnHeld = false;
    pressedAtMs = 0;
    lastRepeatMs = 0;
    repeating = false;
    necRepeatArmed = false;
  }
};

struct BleHoldState {
  bool active = false;
  char key = 0;
  uint32_t pressedAtMs = 0;
  bool longPressShown = false;
  char label[24] = {};

  void reset() {
    active = false;
    key = 0;
    pressedAtMs = 0;
    longPressShown = false;
    label[0] = '\0';
  }
};

IRsend irsend(IR_LED_PIN);
WifiManager wifiManager;
SerialMux serialMux;
LoadedConfig appConfig;
ScreenState currentScreen = ScreenState::LAUNCHER;
ScreenState wifiReturnScreen = ScreenState::LAUNCHER;
WifiState lastWifiState = WifiState::IDLE;
WifiManualView wifiManual;
IrLearnView irLearnView;
HaSetupView haSetup;
CapturedIrSignal pendingCapture;
std::vector<CapturedIrSignal> learnedSignals;
std::string manualSavedSsid;
std::string manualSavedPass;
std::string manualTypedPass;
uint32_t lastCursorBlinkMs = 0;
size_t selectedDevice = 0;
size_t selectedSetting = 0;
size_t menuOrderSelected = 0;
bool menuOrderGrabbed = false;
size_t remotePage = 0;
int batteryPct = 100;
uint32_t lastBatteryPollMs = 0;
char statusText[40] = "Ready";
bool bleTypeMode = false;
bool lastBleConnected = false;
AppPrefs appPrefs;
DisplayPowerState displayPowerState = DisplayPowerState::ACTIVE;
uint32_t lastActivityMs = 0;
uint32_t lastApiSendMs = 0;
uint32_t reloadFeedbackUntilMs = 0;
bool pendingUiRefresh = false;
bool screenDirty = false;
KeyRepeatState keyRepeat;
BleHoldState bleHold;
KeyEdgeTracker keyEdgeTracker;
MacroRunner macroRunner;
BleTextTyper bleTextTyper;
BleTextOrigin bleTextOrigin = BleTextOrigin::NONE;
uint32_t pendingMacroTextDelayMs = 0;
uint32_t pendingMacroWebhookDelayMs = 0;
std::string nowPlayingText;
uint32_t lastNowPlayingPollMs = 0;
uint32_t lastBleStatusChangeMs = 0;
HaStateTracker haStateTracker;
LanSttStream lanSttStream;
int16_t voicePcmBuf[2][VOICE_CHUNK_SAMPLES];
size_t voiceReadIdx = 0;
size_t voiceQueuedCount = 0;
VoicePttState voiceState = VoicePttState::IDLE;
VoiceTrigger voiceTrigger = VoiceTrigger::NONE;
uint32_t voiceStartMs = 0;
uint32_t voiceLastUiMs = 0;
uint8_t voiceLevelPct = 0;
bool voiceMicActive = false;
bool imuAvailable = false;
uint32_t lastImuPollMs = 0;
ImuGestureDetector imuGesture;

std::string effectiveSttUrl() {
  return !appConfig.sttUrl.empty() ? appConfig.sttUrl : appPrefs.sttUrl;
}

HaCredentials storedHaCredentials() {
  HaCredentials creds;
  creds.url = appPrefs.haUrl;
  creds.token = appPrefs.haToken;
  return creds;
}

std::string effectiveHaUrl() {
  return !appConfig.haUrl.empty() ? appConfig.haUrl : appPrefs.haUrl;
}

std::string effectiveHaToken() {
  return !appConfig.haToken.empty() ? appConfig.haToken : appPrefs.haToken;
}

const char* haSourceLabel() {
  if (!appConfig.haUrl.empty()) {
    return "JSON";
  }
  if (!appPrefs.haUrl.empty()) {
    return "Saved";
  }
  return "None";
}

const char* sttSourceLabel() {
  if (!appConfig.sttUrl.empty()) {
    return "JSON";
  }
  if (!appPrefs.sttUrl.empty()) {
    return "Saved";
  }
  return "None";
}

void restoreSpeakerAfterMic() {
  if (voiceMicActive) {
    M5Cardputer.Mic.end();
    voiceMicActive = false;
    M5Cardputer.Speaker.begin();
    M5Cardputer.Speaker.setVolume(AUDIO_VOLUME);
  }
}

void abortVoicePtt(const char* msg = nullptr, bool playErr = false);
bool isVoiceTriggerHeld(VoiceTrigger trigger);

void releaseBleHold() {
  if (bleHold.active) {
    bleReleaseHeldKey();
    bleHold.reset();
  }
}

void abortActiveMacro() {
  if (macroRunner.isHolding()) {
    bleReleaseHeldKey();
  }
  macroRunner.abort();
  pendingMacroWebhookDelayMs = 0;
  if (bleTextOrigin == BleTextOrigin::MACRO) {
    bleTextTyper.abort();
    bleTextOrigin = BleTextOrigin::NONE;
    pendingMacroTextDelayMs = 0;
  }
}

bool isBleHoldableKey(char key) {
  return key == '\n' || key == 'h' || key == 'H' || key == '\b' || key == ' ' || key == '[' ||
         key == ']' || key == 's' || key == 'S' || key == 'm' || key == 'M' || key == 'x' ||
         key == 'X' || key == 'b' || key == 'B' || key == 'f' || key == 'F';
}

bool isKeyStillPressed(const Keyboard_Class::KeysState& status, char key) {
  if (key == '\n') {
    return status.enter;
  }
  if (key == '\b') {
    return status.del;
  }
  const char lowerKey = static_cast<char>(tolower(static_cast<unsigned char>(key)));
  for (char c : status.word) {
    if (c == key || (isalpha(static_cast<unsigned char>(key)) &&
                     tolower(static_cast<unsigned char>(c)) == lowerKey)) {
      return true;
    }
  }
  return false;
}

void appendSettingsCard(LoadedConfig& cfg) {
  Device settingsCard;
  settingsCard.name = "Settings";
  settingsCard.subtitle = "Wi-Fi & Device";
  settingsCard.accentColor = Theme::ACCENT_SETTINGS;
  settingsCard.mode = DeviceMode::SETTINGS;
  cfg.devices.push_back(settingsCard);
}

void formatConfigReloadLabel(char* buf, size_t bufLen) {
  if (reloadFeedbackUntilMs != 0 &&
      static_cast<int32_t>(reloadFeedbackUntilMs - millis()) > 0) {
    snprintf(buf, bufLen, "Reloaded!");
    return;
  }
  const size_t devCount = appConfig.devices.size() > 1 ? appConfig.devices.size() - 1 : 0;
  const char* src = configSourceLabel(appConfig.source);
  snprintf(buf, bufLen, "%s (%u)", (src != nullptr && src[0] != '\0') ? src : "Built-in",
           static_cast<unsigned>(devCount));
}

void playClickTone() {
  if (appPrefs.soundEnabled) {
    M5Cardputer.Speaker.tone(AUDIO_CLICK_FREQ_HZ, AUDIO_CLICK_DURATION_MS);
  }
}

void playErrorTone() {
  if (appPrefs.soundEnabled) {
    M5Cardputer.Speaker.tone(AUDIO_ERROR_FREQ_HZ, AUDIO_ERROR_DURATION_MS);
  }
}

void renderCurrentScreen();

void applyDisplayPower(DisplayPowerState target) {
  if (target == displayPowerState) {
    return;
  }
  const DisplayPowerState previous = displayPowerState;
  displayPowerState = target;
  if (target == DisplayPowerState::OFF) {
    M5Cardputer.Display.sleep();
  } else if (target == DisplayPowerState::DIMMED) {
    M5Cardputer.Display.setBrightness(computeDimBrightness(appPrefs.brightness));
  } else {
    if (previous == DisplayPowerState::OFF) {
      M5Cardputer.Display.wakeup();
      if (screenDirty) {
        screenDirty = false;
        renderCurrentScreen();
      }
    }
    M5Cardputer.Display.setBrightness(appPrefs.brightness);
  }
}

std::string activeBleAdvName(const Device& dev) {
  return formatBleSlotAdvName(appConfig.bleDeviceName, dev.bleName, dev.bleSlot);
}

void setPairPrompt() {
  if (selectedDevice < appConfig.devices.size() &&
      appConfig.devices[selectedDevice].mode == DeviceMode::BLE_KEYBOARD) {
    const std::string advName = activeBleAdvName(appConfig.devices[selectedDevice]);
    snprintf(statusText, sizeof(statusText), "Pair: %.28s", advName.c_str());
    return;
  }
  snprintf(statusText, sizeof(statusText), "Pair: %.28s", appConfig.bleDeviceName.c_str());
}

void openManualWifi() {
  wifiManager.getSavedCredentials(manualSavedSsid, manualSavedPass);
  manualTypedPass = manualSavedPass;
  wifiManual.step = WifiManualStep::WAIT_SSID;
  wifiManual.ssid.clear();
  wifiManual.inputBuffer = manualSavedSsid;
  wifiManual.ip.clear();
  wifiManual.cursorVisible = true;
  wifiManual.maskPassword = false;
  lastCursorBlinkMs = millis();
  currentScreen = ScreenState::WIFI_MANUAL;
}

void openHaSetup() {
  haSetup.step = HaSetupStep::WAIT_URL;
  haSetup.url = effectiveHaUrl();
  haSetup.inputBuffer = !haSetup.url.empty() ? haSetup.url : std::string("http://");
  haSetup.errorText.clear();
  haSetup.hasExistingToken = !appPrefs.haToken.empty();
  haSetup.clearExistingToken = false;
  haSetup.tokenSavedResult = !effectiveHaToken().empty();
  haSetup.maskToken = true;
  haSetup.cursorVisible = true;
  lastCursorBlinkMs = millis();
  currentScreen = ScreenState::HA_SETUP;
}

void renderCurrentScreen() {
  if (displayPowerState == DisplayPowerState::OFF) {
    screenDirty = true;
    return;
  }
  const WifiState wifiState = wifiManager.getState();
  if (currentScreen == ScreenState::WIFI_MANUAL) {
    uiDrawWifiManual(wifiManual, wifiState, batteryPct);
  } else if (currentScreen == ScreenState::HA_SETUP) {
    uiDrawHaSetup(haSetup, wifiState, batteryPct);
  } else if (currentScreen == ScreenState::MENU_ORDER) {
    uiDrawMenuOrder(appConfig.devices, menuOrderSelected, menuOrderGrabbed, wifiState, batteryPct);
  } else if (currentScreen == ScreenState::ABOUT) {
    const char* srcName = "Built-in";
    if (appConfig.source == ConfigSource::SD_CARD) {
      srcName = "SD Card";
    } else if (appConfig.source == ConfigSource::LITTLEFS) {
      srcName = "LittleFS";
    }
    size_t devCount = 0;
    for (const auto& dev : appConfig.devices) {
      if (dev.mode != DeviceMode::SETTINGS) {
        ++devCount;
      }
    }
    uiDrawAbout(wifiState, batteryPct, srcName, devCount);
  } else if (currentScreen == ScreenState::IR_LEARN) {
    uiDrawIrLearn(irLearnView, wifiState, batteryPct);
  } else if (currentScreen == ScreenState::WIFI) {
    uiDrawWifiScreen(wifiManager.getSnapshot(), batteryPct);
  } else if (currentScreen == ScreenState::SETTINGS) {
    char reloadBuf[24];
    formatConfigReloadLabel(reloadBuf, sizeof(reloadBuf));
    uiDrawSettings(selectedSetting, wifiManager.getSnapshot(), batteryPct, appPrefs,
                   bleIsConnected(), reloadBuf, imuAvailable, sttSourceLabel(), haSourceLabel(),
                   !effectiveHaToken().empty(), hiddenDeviceCount(appConfig.devices));
  } else if (currentScreen == ScreenState::LAUNCHER) {
    uiDrawLauncher(appConfig.devices, selectedDevice, batteryPct,
                   configSourceLabel(appConfig.source), wifiState);
  } else if (appConfig.devices[selectedDevice].mode == DeviceMode::BLE_KEYBOARD) {
    BleVoiceOverlay voiceOverlay;
    voiceOverlay.recording = (voiceState == VoicePttState::RECORDING);
    voiceOverlay.transcribing = (voiceState == VoicePttState::TRANSCRIBING);
    voiceOverlay.levelPct = voiceLevelPct;
    uiDrawBleRemote(appConfig.devices[selectedDevice], bleIsConnected(), bleTypeMode, statusText,
                    batteryPct, wifiState, nowPlayingText.c_str(),
                    voiceState == VoicePttState::IDLE ? nullptr : &voiceOverlay,
                    appPrefs.voiceSttEnabled);
  } else {
    const Device& dev = appConfig.devices[selectedDevice];
    if (appPrefs.haStatePollEnabled && dev.haStatePoll &&
        HaStateTracker::hasTrackableEntities(dev)) {
      std::vector<HaEntityState> cmdStates;
      haStateTracker.buildCommandStates(dev, &cmdStates);
      uiDrawRemote(dev, statusText, batteryPct, remotePage, wifiState, &cmdStates);
    } else {
      uiDrawRemote(dev, statusText, batteryPct, remotePage, wifiState, nullptr);
    }
  }
}

void setStatus(const char* prefix, const char* label) {
  snprintf(statusText, sizeof(statusText), "%s%s", prefix, label);
  lastBleStatusChangeMs = millis();
}

void fireWebhookAction(const WebhookAction& action, const std::string& label, bool fromMacro,
                       bool fromApi, const std::string& entityId = std::string()) {
  if (wifiManager.getState() != WifiState::CONNECTED) {
    formatWebhookStatus(-1, label, "Wi-Fi Off", statusText, sizeof(statusText));
    playErrorTone();
    if (fromMacro && macroRunner.isActive()) {
      macroRunner.delayNextStepFrom(millis(), pendingMacroWebhookDelayMs);
      pendingMacroWebhookDelayMs = 0;
    }
    return;
  }

  wifiManager.touchActivity();
  std::string err;
  if (!lanHttpStartWebhook(action, label, fromMacro, fromApi, &err, entityId)) {
    formatWebhookStatus(-1, label, err.empty() ? "Err" : err.c_str(), statusText,
                        sizeof(statusText));
    playErrorTone();
    if (fromMacro && macroRunner.isActive()) {
      macroRunner.delayNextStepFrom(millis(), pendingMacroWebhookDelayMs);
      pendingMacroWebhookDelayMs = 0;
    }
    return;
  }

  setStatus("Sending: ", label.c_str());
}

void abortVoicePtt(const char* msg, bool playErr) {
  lanSttStream.abort();
  restoreSpeakerAfterMic();
  voiceState = VoicePttState::IDLE;
  voiceTrigger = VoiceTrigger::NONE;
  voiceReadIdx = 0;
  voiceQueuedCount = 0;
  voiceLevelPct = 0;
  if (msg != nullptr && msg[0] != '\0') {
    snprintf(statusText, sizeof(statusText), "%s", msg);
    lastBleStatusChangeMs = millis();
  }
  if (playErr) {
    playErrorTone();
  }
}

bool isVoiceTriggerHeld(VoiceTrigger trigger) {
  if (trigger == VoiceTrigger::BTN_A) {
    return M5Cardputer.BtnA.isPressed();
  }
  if (trigger == VoiceTrigger::KEY_V) {
    return M5Cardputer.Keyboard.isPressed() &&
           isKeyStillPressed(M5Cardputer.Keyboard.keysState(), 'v');
  }
  return false;
}

void startVoicePtt(VoiceTrigger trigger) {
  if (!appPrefs.voiceSttEnabled || voiceState != VoicePttState::IDLE || macroRunner.isActive() ||
      bleTextTyper.isActive()) {
    return;
  }
  if (!appPrefs.bleEnabled || !bleIsConnected()) {
    snprintf(statusText, sizeof(statusText), "Voice: BLE Disc");
    lastBleStatusChangeMs = millis();
    playErrorTone();
    renderCurrentScreen();
    return;
  }
  if (wifiManager.getState() != WifiState::CONNECTED) {
    snprintf(statusText, sizeof(statusText), "Voice: Wi-Fi Off");
    lastBleStatusChangeMs = millis();
    playErrorTone();
    renderCurrentScreen();
    return;
  }
  const std::string sttUrl = effectiveSttUrl();
  if (sttUrl.empty()) {
    snprintf(statusText, sizeof(statusText), "Voice: No STT URL");
    lastBleStatusChangeMs = millis();
    playErrorTone();
    renderCurrentScreen();
    return;
  }
  if (!M5Cardputer.Mic.isEnabled()) {
    snprintf(statusText, sizeof(statusText), "Voice: No Mic");
    lastBleStatusChangeMs = millis();
    playErrorTone();
    renderCurrentScreen();
    return;
  }

  wifiManager.touchActivity();
  lastActivityMs = millis();
  snprintf(statusText, sizeof(statusText), "Voice: Conn...");
  renderCurrentScreen();

  std::string err;
  if (!lanSttStream.begin(sttUrl, appConfig.sttAuth, appConfig.sttModel, &err)) {
    char errBuf[40];
    snprintf(errBuf, sizeof(errBuf), "Voice: %.28s", err.empty() ? "Conn Err" : err.c_str());
    abortVoicePtt(errBuf, true);
    renderCurrentScreen();
    return;
  }

  // ES8311 codec is half-duplex: stop Speaker before starting Mic.
  M5Cardputer.Speaker.stop();
  M5Cardputer.Speaker.end();
  if (!M5Cardputer.Mic.begin()) {
    M5Cardputer.Speaker.begin();
    M5Cardputer.Speaker.setVolume(AUDIO_VOLUME);
    abortVoicePtt("Voice: Mic Err", true);
    renderCurrentScreen();
    return;
  }
  voiceMicActive = true;
  voiceReadIdx = 0;
  voiceQueuedCount = 0;
  voiceLevelPct = 0;

  if (M5Cardputer.Mic.record(voicePcmBuf[0], VOICE_CHUNK_SAMPLES, VOICE_SAMPLE_RATE_HZ, false)) {
    voiceQueuedCount = 1;
    if (M5Cardputer.Mic.record(voicePcmBuf[1], VOICE_CHUNK_SAMPLES, VOICE_SAMPLE_RATE_HZ, false)) {
      voiceQueuedCount = 2;
    }
  }
  if (voiceQueuedCount == 0) {
    abortVoicePtt("Voice: Rec Err", true);
    renderCurrentScreen();
    return;
  }

  const uint32_t now = millis();
  voiceState = VoicePttState::RECORDING;
  voiceTrigger = trigger;
  voiceStartMs = now;
  voiceLastUiMs = now;
  snprintf(statusText, sizeof(statusText), "REC 0.0s");
  renderCurrentScreen();
}

bool transmitCommand(const IrCommand& cmd, bool useNecRepeat = false,
                     const char* statusPrefix = "Sent: ") {
  if (!cmd.hasSignal()) {
    snprintf(statusText, sizeof(statusText), "%s (No Code)", cmd.label.c_str());
    playErrorTone();
    return false;
  }

  if (cmd.protocol == IrProtocol::NEC && useNecRepeat) {
    irsend.sendGeneric(kNecHdrMark, kNecRptSpace, 0, 0, 0, 0, kNecBitMark, kNecMinGap, 0, 0, 0, 38,
                       true, 0, 33);
  } else {
    switch (cmd.protocol) {
      case IrProtocol::NEC:
        irsend.sendNEC(cmd.code, cmd.bits);
        break;
      case IrProtocol::SAMSUNG:
        irsend.sendSAMSUNG(cmd.code, cmd.bits);
        break;
      case IrProtocol::SONY:
        irsend.sendSony(cmd.code, cmd.bits, 2);
        break;
      case IrProtocol::LG:
        irsend.sendLG(cmd.code, cmd.bits);
        break;
      case IrProtocol::RC5:
        irsend.sendRC5(cmd.code, cmd.bits);
        break;
      case IrProtocol::RC6:
        irsend.sendRC6(cmd.code, cmd.bits);
        break;
      case IrProtocol::PANASONIC:
        irsend.sendPanasonic64(cmd.code, cmd.bits);
        break;
      case IrProtocol::JVC:
        irsend.sendJVC(cmd.code, cmd.bits);
        break;
      case IrProtocol::DENON:
        irsend.sendDenon(cmd.code, cmd.bits);
        break;
      case IrProtocol::SHARP:
        irsend.sendSharpRaw(cmd.code, cmd.bits);
        break;
      case IrProtocol::RAW:
        irsend.sendRaw(cmd.rawData.data(), static_cast<uint16_t>(cmd.rawData.size()),
                       cmd.rawFreqHz);
        break;
    }
  }

  setStatus(statusPrefix, cmd.label.c_str());
  playClickTone();
  return true;
}

bool isRepeatableKey(char key, bool fnHeld, bool isBleType) {
  if (isBleType) {
    return fnHeld && (key == ';' || key == '.' || key == ',' || key == '/');
  }
  return key == ';' || key == '.' || key == ',' || key == '/' || key == '=' || key == '-' ||
         key == '+' || key == '_';
}

const IrCommand* findCommandInList(const std::vector<IrCommand>& list, char key) {
  for (const auto& cmd : list) {
    if (cmd.key == key) {
      return &cmd;
    }
  }
  return nullptr;
}

const IrCommand* findHybridCommand(const Device& device, char key) {
  char normalized = key;
  if (key == '+') {
    normalized = '=';
  } else if (key == '_') {
    normalized = '-';
  } else if (isupper(static_cast<unsigned char>(key))) {
    normalized = static_cast<char>(tolower(static_cast<unsigned char>(key)));
  }
  return findCommandInList(device.hybridIrCommands, normalized);
}

bool dispatchRemoteKey(char key, bool fnHeld, bool isRepeat, bool useNecRepeat) {
  const Device& device = appConfig.devices[selectedDevice];
  if (device.mode == DeviceMode::BLE_KEYBOARD) {
    if (!bleTypeMode) {
      const IrCommand* tvCmd = findHybridCommand(device, key);
      if (tvCmd != nullptr) {
        const bool sent = transmitCommand(*tvCmd, useNecRepeat, "IR: ");
        if (!isRepeat || !sent) {
          renderCurrentScreen();
        }
        return sent;
      }
    }

    if (!appPrefs.bleEnabled) {
      if (!isRepeat) {
        snprintf(statusText, sizeof(statusText), "BLE Off (Settings)");
        playErrorTone();
        renderCurrentScreen();
      }
      return false;
    }

    if (!bleIsConnected()) {
      if (!isRepeat) {
        setPairPrompt();
        playErrorTone();
        renderCurrentScreen();
      }
      return false;
    }

    char label[24] = {};
    bool sent = false;
    if (!bleTypeMode && !isRepeat && isBleHoldableKey(key)) {
      sent = blePressNavKey(key, label, sizeof(label));
      if (sent) {
        bleHold.active = true;
        bleHold.key = key;
        bleHold.pressedAtMs = millis();
        bleHold.longPressShown = false;
        snprintf(bleHold.label, sizeof(bleHold.label), "%s", label);
        setStatus("BLE: ", label);
        playClickTone();
        renderCurrentScreen();
      }
      return sent;
    }

    sent = bleTypeMode ? bleSendTypeKey(key, fnHeld, label, sizeof(label))
                       : bleSendNavKey(key, label, sizeof(label));
    if (sent) {
      setStatus(bleTypeMode ? "Key: " : "BLE: ", label);
      playClickTone();
      if (!isRepeat) {
        renderCurrentScreen();
      }
    }
    return sent;
  }

  const IrCommand* cmd = findCommandInList(device.commands, key);
  if (cmd == nullptr) {
    return false;
  }
  if (cmd->isMacro()) {
    macroRunner.start(cmd->label, device.name, cmd->macroSteps, millis());
    setStatus("Macro: ", cmd->label.c_str());
    playClickTone();
    renderCurrentScreen();
    return false;
  }
  if (cmd->isWebhook()) {
    fireWebhookAction(cmd->webhook, cmd->label, false, false, cmd->haEntityId);
    renderCurrentScreen();
    return false;
  }
  const bool sent = transmitCommand(*cmd, useNecRepeat, "Sent: ");
  if (!isRepeat || !sent) {
    renderCurrentScreen();
  }
  return sent;
}

void openSelectedRemote(bool persistToNvs) {
  keyRepeat.reset();
  releaseBleHold();
  abortActiveMacro();
  if (voiceState != VoicePttState::IDLE) {
    abortVoicePtt(nullptr, false);
  }
  nowPlayingText.clear();
  const uint32_t openNowMs = millis();
  lastNowPlayingPollMs = openNowMs - NOW_PLAYING_POLL_INTERVAL_MS + NOW_PLAYING_INITIAL_DELAY_MS;
  haStateTracker.reset(openNowMs);
  lastBleStatusChangeMs = openNowMs;
  currentScreen = ScreenState::REMOTE;
  remotePage = 0;
  if (persistToNvs) {
    saveLastDevice(appConfig.devices[selectedDevice].name);
  }
  if (appConfig.devices[selectedDevice].mode == DeviceMode::BLE_KEYBOARD) {
    bleTypeMode = false;
    if (!appPrefs.bleEnabled) {
      lastBleConnected = false;
      snprintf(statusText, sizeof(statusText), "BLE Off (Settings)");
    } else {
      const Device& bleDev = appConfig.devices[selectedDevice];
      const std::string advName = activeBleAdvName(bleDev);
      bleInit(batteryPct, advName.c_str(), bleDev.bleSlot);
      lastBleConnected = bleIsConnected();
      if (lastBleConnected) {
        bleSyncConnectedPeer();
        snprintf(statusText, sizeof(statusText), "BLE Connected");
      } else {
        setPairPrompt();
      }
    }
  } else {
    snprintf(statusText, sizeof(statusText), "Ready");
  }
}

bool reloadAppConfig() {
  std::string prevDeviceName;
  bool prevWasSettings = false;
  bool prevWasBle = false;
  if (selectedDevice < appConfig.devices.size()) {
    const Device& prev = appConfig.devices[selectedDevice];
    prevDeviceName = prev.name;
    prevWasSettings = prev.mode == DeviceMode::SETTINGS;
    prevWasBle = prev.mode == DeviceMode::BLE_KEYBOARD;
  }

  keyRepeat.reset();
  releaseBleHold();
  abortActiveMacro();
  if (voiceState != VoicePttState::IDLE) {
    abortVoicePtt(nullptr, false);
  }
  appConfig = loadDeviceConfig(storedHaCredentials());
  appendSettingsCard(appConfig);
  applyMenuOrder(&appConfig.devices, appPrefs.menuOrder);
  applyHiddenMenus(&appConfig.devices, appPrefs.hiddenMenus);
  haStateTracker.reset(millis());
  wifiManager.setConfigSource(configSourceLabel(appConfig.source));

  const size_t settingsIdx = appConfig.devices.size() - 1;
  if (currentScreen == ScreenState::SETTINGS || currentScreen == ScreenState::WIFI_MANUAL ||
      currentScreen == ScreenState::HA_SETUP || currentScreen == ScreenState::MENU_ORDER ||
      currentScreen == ScreenState::ABOUT || currentScreen == ScreenState::IR_LEARN ||
      (currentScreen == ScreenState::WIFI && wifiReturnScreen == ScreenState::SETTINGS) ||
      prevWasSettings) {
    selectedDevice = settingsIdx;
    if (currentScreen == ScreenState::MENU_ORDER) {
      const size_t reorderCount = reorderableDeviceCount(appConfig.devices);
      if (reorderCount == 0) {
        menuOrderSelected = 0;
        menuOrderGrabbed = false;
      } else if (menuOrderSelected >= reorderCount) {
        menuOrderSelected = reorderCount - 1;
        menuOrderGrabbed = false;
      }
    }
  } else if (currentScreen == ScreenState::REMOTE) {
    const int idx = findDeviceIndexByName(appConfig.devices, prevDeviceName);
    if (idx >= 0 && !appConfig.devices[static_cast<size_t>(idx)].hidden) {
      selectedDevice = static_cast<size_t>(idx);
      const bool nowIsBle = appConfig.devices[selectedDevice].mode == DeviceMode::BLE_KEYBOARD;
      if (prevWasBle != nowIsBle) {
        if (prevWasBle) {
          bleSetAdvertising(false);
        }
        openSelectedRemote(false);
      } else {
        const size_t cmdCount = appConfig.devices[selectedDevice].commands.size();
        const size_t totalPages =
            cmdCount == 0 ? 1 : (cmdCount + COMMANDS_PER_PAGE - 1) / COMMANDS_PER_PAGE;
        if (remotePage >= totalPages) {
          remotePage = 0;
        }
      }
    } else {
      if (prevWasBle) {
        bleSetAdvertising(false);
      }
      currentScreen = ScreenState::LAUNCHER;
      selectedDevice = ensureVisibleDeviceIndex(appConfig.devices, 0);
      remotePage = 0;
      snprintf(statusText, sizeof(statusText), "Ready");
    }
  } else {
    const int idx = findDeviceIndexByName(appConfig.devices, prevDeviceName);
    selectedDevice = (idx >= 0 && !appConfig.devices[static_cast<size_t>(idx)].hidden)
                         ? static_cast<size_t>(idx)
                         : ensureVisibleDeviceIndex(appConfig.devices, 0);
  }

  reloadFeedbackUntilMs = millis() + RELOAD_FEEDBACK_MS;
  pendingUiRefresh = true;
  return true;
}

void executeMacroStep(const MacroStep& step, size_t stepNum, size_t totalSteps, bool isHoldStart) {
  char prefix[20];
  snprintf(prefix, sizeof(prefix), "M %u/%u: ", static_cast<unsigned>(stepNum),
           static_cast<unsigned>(totalSteps));

  if (step.hasTextAction()) {
    if (!appPrefs.bleEnabled || !bleIsConnected()) {
      snprintf(statusText, sizeof(statusText), "%sBLE Off/Disc", prefix);
      playErrorTone();
      renderCurrentScreen();
      return;
    }
    bleTextTyper.start(step.text, step.clearBeforeType, step.submitAfterType, millis());
    bleTextOrigin = BleTextOrigin::MACRO;
    pendingMacroTextDelayMs = step.delayMs;
    snprintf(statusText, sizeof(statusText), "%sTyping...", prefix);
    playClickTone();
    renderCurrentScreen();
    return;
  }

  if (step.hasWebhookAction()) {
    pendingMacroWebhookDelayMs = step.delayMs;
    const std::string whLabel = step.label.empty() ? std::string("Webhook") : step.label;
    fireWebhookAction(step.webhook, whLabel, true, false);
    renderCurrentScreen();
    return;
  }

  const std::string targetDevice = step.device.empty() ? macroRunner.ownerDevice() : step.device;
  std::string keySpec;
  if (step.key != 0) {
    keySpec = formatApiKeyName(step.key);
  }
  RemoteSendRequest req;
  std::string err;
  const ApiSendResolveStatus status = resolveRemoteApiCommand(
      appConfig.devices, appPrefs.bleEnabled, bleIsConnected(), targetDevice, keySpec, step.label,
      &req, &err, false);

  if (status != ApiSendResolveStatus::OK) {
    snprintf(statusText, sizeof(statusText), "%s%.22s", prefix,
             err.empty() ? "Err" : err.c_str());
    playErrorTone();
    renderCurrentScreen();
    return;
  }

  if (req.transport == ApiCommandTransport::IR) {
    transmitCommand(req.irCommand, false, prefix);
  } else if (req.transport == ApiCommandTransport::BLE_NAV) {
    char label[24] = {};
    if (isHoldStart) {
      if (blePressNavKey(req.key, label, sizeof(label))) {
        snprintf(statusText, sizeof(statusText), "%sHold %.16s", prefix, label);
        playClickTone();
      } else {
        abortActiveMacro();
        snprintf(statusText, sizeof(statusText), "%sBLE Fail", prefix);
        playErrorTone();
      }
    } else if (bleSendNavKey(req.key, label, sizeof(label))) {
      setStatus(prefix, label);
      playClickTone();
    } else {
      snprintf(statusText, sizeof(statusText), "%sBLE Fail", prefix);
      playErrorTone();
    }
  }
  renderCurrentScreen();
}

void saveLearnedRemote() {
  irLearnEnd();
  std::string targetPath;
  if (!buildLearnedRemotePath(irLearnView.remoteName, &targetPath)) {
    irLearnView.errorText = "Invalid remote name";
    irLearnView.step = IrLearnStep::SAVE_FAILED;
    playErrorTone();
    renderCurrentScreen();
    return;
  }
  const std::string content = serializeFlipperIrFile(learnedSignals);
  ConfigStorageTarget storage = ConfigStorageTarget::NONE;
  std::string err;
  if (!writeConfigFile(targetPath, content, &storage, &err)) {
    irLearnView.errorText = err.empty() ? "Write failed" : err;
    irLearnView.step = IrLearnStep::SAVE_FAILED;
    playErrorTone();
    renderCurrentScreen();
    return;
  }

  irLearnView.savedPath = targetPath;
  irLearnView.storageName = configStorageName(storage);
  irLearnView.capturedCount = learnedSignals.size();
  reloadAppConfig();
  irLearnView.step = IrLearnStep::SAVED;
  playClickTone();
  renderCurrentScreen();
}

void executeApiSendRequest(const RemoteSendRequest& req) {
  if (req.transport == ApiCommandTransport::MACRO) {
    macroRunner.start(req.label, req.deviceName, req.irCommand.macroSteps, millis());
    setStatus("API Macro: ", req.label.c_str());
    playClickTone();
  } else if (req.transport == ApiCommandTransport::WEBHOOK) {
    fireWebhookAction(req.irCommand.webhook, req.label, false, true, req.irCommand.haEntityId);
  } else if (req.transport == ApiCommandTransport::BLE_TYPE_TEXT) {
    if (appPrefs.bleEnabled && bleIsConnected()) {
      bleTextTyper.start(req.text, req.clearBeforeType, req.submitAfterType, millis());
      bleTextOrigin = BleTextOrigin::API;
      snprintf(statusText, sizeof(statusText), "API: Typing...");
      playClickTone();
    } else {
      snprintf(statusText, sizeof(statusText), "API: BLE Off/Disc");
      playErrorTone();
    }
  } else if (req.transport == ApiCommandTransport::IR) {
    transmitCommand(req.irCommand, false, "API: ");
  } else if (appPrefs.bleEnabled && bleIsConnected()) {
    char label[24] = {};
    if (bleSendNavKey(req.key, label, sizeof(label))) {
      setStatus("API: ", label);
      playClickTone();
    } else {
      snprintf(statusText, sizeof(statusText), "API: Send Fail");
      playErrorTone();
    }
  } else {
    snprintf(statusText, sizeof(statusText), "API: BLE Off/Disc");
    playErrorTone();
  }
  renderCurrentScreen();
}

void handleKey(char key, bool fnHeld) {
  if (currentScreen == ScreenState::WIFI) {
    if (key == '`' || key == 0x1B) {
      currentScreen = wifiReturnScreen;
      renderCurrentScreen();
    } else if (key == 'a' || key == 'A') {
      wifiManager.startAPMode(true);
      lastWifiState = wifiManager.getState();
      renderCurrentScreen();
    } else if (key == 'r' || key == 'R') {
      wifiManager.reconnect();
      lastWifiState = wifiManager.getState();
      renderCurrentScreen();
    } else if (key == 'o' || key == 'O') {
      wifiManager.stopWifi();
      lastWifiState = wifiManager.getState();
      renderCurrentScreen();
    } else if (key == 'x' || key == 'X') {
      wifiManager.forgetCredentials();
      lastWifiState = wifiManager.getState();
      renderCurrentScreen();
    }
    return;
  }

  if (currentScreen == ScreenState::WIFI_MANUAL) {
    if (key == '`' || key == 0x1B) {
      if (wifiManual.step == WifiManualStep::CONNECTING) {
        wifiManager.cancelManualConnect();
        lastWifiState = wifiManager.getState();
      }
      currentScreen = ScreenState::SETTINGS;
      renderCurrentScreen();
      return;
    }

    if (wifiManual.step == WifiManualStep::WAIT_SSID) {
      if (key == '\b') {
        if (!wifiManual.inputBuffer.empty()) {
          wifiManual.inputBuffer.pop_back();
          wifiManual.cursorVisible = true;
          lastCursorBlinkMs = millis();
          renderCurrentScreen();
        }
      } else if (key == '\n') {
        if (!wifiManual.inputBuffer.empty()) {
          wifiManual.ssid = wifiManual.inputBuffer;
          wifiManual.inputBuffer =
              (wifiManual.ssid == manualSavedSsid) ? manualTypedPass : std::string();
          wifiManual.step = WifiManualStep::WAIT_PASSWORD;
          wifiManual.cursorVisible = true;
          lastCursorBlinkMs = millis();
          renderCurrentScreen();
        }
      } else if (key >= 0x20 && key <= 0x7E && wifiManual.inputBuffer.size() < WIFI_SSID_MAX_LEN) {
        wifiManual.inputBuffer.push_back(key);
        wifiManual.cursorVisible = true;
        lastCursorBlinkMs = millis();
        renderCurrentScreen();
      }
    } else if (wifiManual.step == WifiManualStep::WAIT_PASSWORD) {
      if (key == '\b') {
        if (!wifiManual.inputBuffer.empty()) {
          wifiManual.inputBuffer.pop_back();
          wifiManual.cursorVisible = true;
          lastCursorBlinkMs = millis();
          renderCurrentScreen();
        }
      } else if (key == '\n') {
        manualTypedPass = wifiManual.inputBuffer;
        wifiManual.step = WifiManualStep::CONNECTING;
        wifiManager.connectManual(wifiManual.ssid.c_str(), manualTypedPass.c_str());
        wifiManual.inputBuffer.clear();
        lastWifiState = wifiManager.getState();
        renderCurrentScreen();
      } else if (key >= 0x20 && key <= 0x7E && wifiManual.inputBuffer.size() < WIFI_PASS_MAX_LEN) {
        wifiManual.inputBuffer.push_back(key);
        wifiManual.cursorVisible = true;
        lastCursorBlinkMs = millis();
        renderCurrentScreen();
      }
    } else if (wifiManual.step == WifiManualStep::FAILED) {
      if (key == '\n') {
        wifiManual.inputBuffer = wifiManual.ssid;
        wifiManual.step = WifiManualStep::WAIT_SSID;
        wifiManual.cursorVisible = true;
        lastCursorBlinkMs = millis();
        renderCurrentScreen();
      }
    } else if (wifiManual.step == WifiManualStep::SUCCESS) {
      if (key == '\n') {
        currentScreen = ScreenState::SETTINGS;
        renderCurrentScreen();
      }
    }
    return;
  }

  if (currentScreen == ScreenState::HA_SETUP) {
    if (key == '`' || key == 0x1B) {
      currentScreen = ScreenState::SETTINGS;
      renderCurrentScreen();
      return;
    }

    if (haSetup.step == HaSetupStep::WAIT_URL) {
      if (key == '\b') {
        if (!haSetup.inputBuffer.empty()) {
          haSetup.inputBuffer.pop_back();
          haSetup.errorText.clear();
          haSetup.cursorVisible = true;
          lastCursorBlinkMs = millis();
          renderCurrentScreen();
        }
      } else if (key == '\n') {
        const std::string trimmed = webhook_detail::trimAscii(haSetup.inputBuffer);
        if (trimmed.empty()) {
          haSetup.url.clear();
          haSetup.errorText.clear();
          haSetup.inputBuffer.clear();
          haSetup.step = HaSetupStep::WAIT_TOKEN;
          haSetup.cursorVisible = true;
          lastCursorBlinkMs = millis();
          playClickTone();
          renderCurrentScreen();
        } else {
          std::string normUrl;
          std::string err;
          if (normalizeHaBaseUrl(trimmed, &normUrl, &err)) {
            haSetup.url = std::move(normUrl);
            haSetup.errorText.clear();
            haSetup.inputBuffer.clear();
            haSetup.step = HaSetupStep::WAIT_TOKEN;
            haSetup.cursorVisible = true;
            lastCursorBlinkMs = millis();
            playClickTone();
            renderCurrentScreen();
          } else {
            haSetup.errorText = err.empty() ? "Invalid HA URL" : err;
            playErrorTone();
            renderCurrentScreen();
          }
        }
      } else if (key >= 0x20 && key <= 0x7E && haSetup.inputBuffer.size() < MAX_HA_URL_LEN) {
        haSetup.inputBuffer.push_back(key);
        haSetup.errorText.clear();
        haSetup.cursorVisible = true;
        lastCursorBlinkMs = millis();
        renderCurrentScreen();
      }
    } else if (haSetup.step == HaSetupStep::WAIT_TOKEN) {
      if (key == '\b') {
        if (!haSetup.inputBuffer.empty()) {
          haSetup.inputBuffer.pop_back();
          haSetup.errorText.clear();
          haSetup.cursorVisible = true;
          lastCursorBlinkMs = millis();
          renderCurrentScreen();
        }
      } else if (key == '\n') {
        const bool updateToken = haSetup.clearExistingToken || !haSetup.inputBuffer.empty();
        std::string normToken;
        if (!haSetup.clearExistingToken && !haSetup.inputBuffer.empty()) {
          std::string err;
          if (!sanitizeHaToken(haSetup.inputBuffer, &normToken, &err)) {
            haSetup.errorText = err.empty() ? "Invalid HA token" : err;
            playErrorTone();
            renderCurrentScreen();
            return;
          }
        }
        appPrefs.haUrl = haSetup.url;
        saveHaUrl(haSetup.url);
        if (updateToken) {
          appPrefs.haToken = haSetup.clearExistingToken ? std::string() : normToken;
          saveHaToken(appPrefs.haToken);
        }
        haSetup.inputBuffer.clear();
        haSetup.errorText.clear();
        reloadAppConfig();
        haSetup.tokenSavedResult = !effectiveHaToken().empty();
        haSetup.step = HaSetupStep::SAVED;
        playClickTone();
        renderCurrentScreen();
      } else if (key >= 0x20 && key <= 0x7E && haSetup.inputBuffer.size() < MAX_HA_TOKEN_LEN) {
        haSetup.inputBuffer.push_back(key);
        haSetup.clearExistingToken = false;
        haSetup.errorText.clear();
        haSetup.cursorVisible = true;
        lastCursorBlinkMs = millis();
        renderCurrentScreen();
      }
    } else if (haSetup.step == HaSetupStep::SAVED) {
      if (key == '\n') {
        currentScreen = ScreenState::SETTINGS;
        renderCurrentScreen();
      }
    }
    return;
  }

  if (currentScreen == ScreenState::IR_LEARN) {
    if (irLearnView.step == IrLearnStep::ENTER_REMOTE_NAME) {
      if (key == '`' || key == 0x1B) {
        irLearnEnd();
        currentScreen = ScreenState::SETTINGS;
        renderCurrentScreen();
      } else if (key == '\b') {
        if (!irLearnView.inputBuffer.empty()) {
          irLearnView.inputBuffer.pop_back();
          irLearnView.cursorVisible = true;
          lastCursorBlinkMs = millis();
          renderCurrentScreen();
        }
      } else if (key == '\n') {
        std::string targetPath;
        if (buildLearnedRemotePath(irLearnView.inputBuffer, &targetPath)) {
          irLearnView.remoteName = irLearnView.inputBuffer;
          irLearnView.inputBuffer.clear();
          irLearnView.capturedCount = 0;
          learnedSignals.clear();
          irLearnBegin(irLearnView.rxPin);
          irLearnView.step = IrLearnStep::WAIT_SIGNAL;
          playClickTone();
          renderCurrentScreen();
        } else {
          playErrorTone();
        }
      } else if (key >= 0x20 && key <= 0x7E &&
                 irLearnView.inputBuffer.size() < IR_LEARN_MAX_REMOTE_NAME) {
        irLearnView.inputBuffer.push_back(key);
        irLearnView.cursorVisible = true;
        lastCursorBlinkMs = millis();
        renderCurrentScreen();
      }
    } else if (irLearnView.step == IrLearnStep::WAIT_SIGNAL) {
      if (key == '`' || key == 0x1B) {
        irLearnEnd();
        currentScreen = ScreenState::SETTINGS;
        renderCurrentScreen();
      } else if (key == 'p' || key == 'P') {
        irLearnView.rxPin =
            irLearnView.rxPin == GROVE_PIN_G1 ? GROVE_PIN_G2 : GROVE_PIN_G1;
        appPrefs.irRxPin = irLearnView.rxPin;
        saveIrRxPin(appPrefs.irRxPin);
        irLearnBegin(irLearnView.rxPin);
        playClickTone();
        renderCurrentScreen();
      } else if ((key == 's' || key == 'S') && !learnedSignals.empty()) {
        saveLearnedRemote();
      }
    } else if (irLearnView.step == IrLearnStep::NAME_BUTTON) {
      if (key == '`' || key == 0x1B) {
        irLearnBegin(irLearnView.rxPin);
        irLearnView.step = IrLearnStep::WAIT_SIGNAL;
        renderCurrentScreen();
      } else if (key == '\b') {
        if (!irLearnView.inputBuffer.empty()) {
          irLearnView.inputBuffer.pop_back();
          irLearnView.cursorVisible = true;
          lastCursorBlinkMs = millis();
          renderCurrentScreen();
        }
      } else if (key == '\n') {
        if (!irLearnView.inputBuffer.empty()) {
          pendingCapture.name = irLearnView.inputBuffer;
          pendingCapture.key = 0;
          learnedSignals.push_back(pendingCapture);
          irLearnView.capturedCount = learnedSignals.size();
          irLearnView.inputBuffer.clear();
          irLearnBegin(irLearnView.rxPin);
          irLearnView.step = IrLearnStep::WAIT_SIGNAL;
          playClickTone();
          renderCurrentScreen();
        }
      } else if (key >= 0x20 && key <= 0x7E &&
                 irLearnView.inputBuffer.size() < IR_LEARN_MAX_BUTTON_NAME) {
        irLearnView.inputBuffer.push_back(key);
        irLearnView.cursorVisible = true;
        lastCursorBlinkMs = millis();
        renderCurrentScreen();
      }
    } else if (irLearnView.step == IrLearnStep::SAVED) {
      if (key == '\n' || key == '`' || key == 0x1B) {
        currentScreen = ScreenState::SETTINGS;
        renderCurrentScreen();
      }
    } else if (irLearnView.step == IrLearnStep::SAVE_FAILED) {
      if (key == '\n') {
        saveLearnedRemote();
      } else if (key == '`' || key == 0x1B) {
        currentScreen = ScreenState::SETTINGS;
        renderCurrentScreen();
      }
    }
    return;
  }

  if (currentScreen == ScreenState::MENU_ORDER) {
    if (key == '`' || key == 0x1B) {
      menuOrderGrabbed = false;
      currentScreen = ScreenState::SETTINGS;
      renderCurrentScreen();
      return;
    }
    const size_t reorderCount = reorderableDeviceCount(appConfig.devices);
    if (key == 'r' || key == 'R') {
      std::string focusedName;
      if (menuOrderSelected < reorderCount && menuOrderSelected < appConfig.devices.size()) {
        focusedName = appConfig.devices[menuOrderSelected].name;
      }
      menuOrderGrabbed = false;
      appPrefs.menuOrder.clear();
      appPrefs.hiddenMenus.clear();
      saveMenuOrder(appPrefs.menuOrder);
      saveHiddenMenus(appPrefs.hiddenMenus);
      reloadAppConfig();
      const int idx = findDeviceIndexByName(appConfig.devices, focusedName);
      menuOrderSelected = idx >= 0 ? static_cast<size_t>(idx) : 0;
      playClickTone();
      renderCurrentScreen();
      return;
    }
    if (reorderCount == 0) {
      return;
    }
    if (menuOrderSelected >= reorderCount) {
      menuOrderSelected = reorderCount - 1;
    }
    if (key == 'h' || key == 'H' || key == ' ') {
      menuOrderGrabbed = false;
      if (toggleDeviceHidden(&appConfig.devices, menuOrderSelected)) {
        appPrefs.hiddenMenus = extractHiddenMenus(appConfig.devices);
        saveHiddenMenus(appPrefs.hiddenMenus);
        playClickTone();
        renderCurrentScreen();
      }
    } else if (key == '\n') {
      if (reorderCount > 1) {
        menuOrderGrabbed = !menuOrderGrabbed;
        playClickTone();
        renderCurrentScreen();
      }
    } else if (key == ',' || key == '/') {
      const int delta = (key == ',') ? -1 : 1;
      size_t newIdx = menuOrderSelected;
      if (moveReorderableDevice(&appConfig.devices, menuOrderSelected, delta, &newIdx)) {
        menuOrderSelected = newIdx;
        appPrefs.menuOrder = extractMenuOrder(appConfig.devices);
        saveMenuOrder(appPrefs.menuOrder);
        playClickTone();
        renderCurrentScreen();
      }
    } else if (key == ';' || key == '.') {
      const int delta = (key == ';') ? -1 : 1;
      if (menuOrderGrabbed) {
        size_t newIdx = menuOrderSelected;
        if (moveReorderableDevice(&appConfig.devices, menuOrderSelected, delta, &newIdx)) {
          menuOrderSelected = newIdx;
          appPrefs.menuOrder = extractMenuOrder(appConfig.devices);
          saveMenuOrder(appPrefs.menuOrder);
          playClickTone();
          renderCurrentScreen();
        }
      } else if (delta < 0 && menuOrderSelected > 0) {
        --menuOrderSelected;
        renderCurrentScreen();
      } else if (delta > 0 && menuOrderSelected + 1 < reorderCount) {
        ++menuOrderSelected;
        renderCurrentScreen();
      }
    }
    return;
  }

  if (currentScreen == ScreenState::ABOUT) {
    if (key == '`' || key == 0x1B || key == '\n' || key == '\b') {
      currentScreen = ScreenState::SETTINGS;
      renderCurrentScreen();
    }
    return;
  }

  if (currentScreen == ScreenState::SETTINGS) {
    if (key == '`' || key == 0x1B) {
      currentScreen = ScreenState::LAUNCHER;
      renderCurrentScreen();
    } else if (key == ';') {
      if (selectedSetting > 0) {
        --selectedSetting;
        renderCurrentScreen();
      }
    } else if (key == '.') {
      if (selectedSetting + 1 < SETTINGS_ITEM_COUNT) {
        ++selectedSetting;
        renderCurrentScreen();
      }
    } else if (key == '\n' || key == ' ' || key == ',' || key == '/') {
      const bool isConfirm = (key == '\n' || key == ' ');
      const int delta = (key == ',') ? -1 : 1;
      const SettingsItem item = static_cast<SettingsItem>(selectedSetting);
      bool handled = false;
      switch (item) {
        case SettingsItem::WIFI:
          if (isConfirm) {
            if (wifiManager.getState() == WifiState::IDLE) {
              if (wifiManager.getSnapshot().hasCredentials) {
                wifiManager.reconnect();
              } else {
                wifiManager.startAPMode(true);
              }
            } else {
              wifiManager.stopWifi();
            }
            lastWifiState = wifiManager.getState();
            handled = true;
          }
          break;
        case SettingsItem::WIFI_ALWAYS_ON:
          appPrefs.wifiTimeoutSec = toggleWifiAlwaysOn(appPrefs.wifiTimeoutSec);
          saveWifiTimeoutSec(appPrefs.wifiTimeoutSec);
          wifiManager.setIdleTimeoutSec(appPrefs.wifiTimeoutSec);
          if (isWifiAlwaysOn(appPrefs.wifiTimeoutSec) &&
              wifiManager.getState() == WifiState::IDLE &&
              wifiManager.getSnapshot().hasCredentials) {
            wifiManager.reconnect();
            lastWifiState = wifiManager.getState();
          }
          handled = true;
          break;
        case SettingsItem::WIFI_TIMEOUT:
          appPrefs.wifiTimeoutSec = cycleWifiTimeout(appPrefs.wifiTimeoutSec, delta);
          saveWifiTimeoutSec(appPrefs.wifiTimeoutSec);
          wifiManager.setIdleTimeoutSec(appPrefs.wifiTimeoutSec);
          if (isWifiAlwaysOn(appPrefs.wifiTimeoutSec) &&
              wifiManager.getState() == WifiState::IDLE &&
              wifiManager.getSnapshot().hasCredentials) {
            wifiManager.reconnect();
            lastWifiState = wifiManager.getState();
          }
          handled = true;
          break;
        case SettingsItem::MANUAL_WIFI:
          if (isConfirm) {
            openManualWifi();
            handled = true;
          }
          break;
        case SettingsItem::START_AP:
          if (isConfirm) {
            wifiManager.startAPMode(true);
            lastWifiState = wifiManager.getState();
            wifiReturnScreen = ScreenState::SETTINGS;
            currentScreen = ScreenState::WIFI;
            handled = true;
          }
          break;
        case SettingsItem::WIFI_STATUS:
          if (isConfirm) {
            wifiReturnScreen = ScreenState::SETTINGS;
            currentScreen = ScreenState::WIFI;
            handled = true;
          }
          break;
        case SettingsItem::FORGET_WIFI:
          if (isConfirm) {
            wifiManager.forgetCredentials();
            lastWifiState = wifiManager.getState();
            handled = true;
          }
          break;
        case SettingsItem::BLE_RADIO:
          appPrefs.bleEnabled = !appPrefs.bleEnabled;
          saveBleEnabled(appPrefs.bleEnabled);
          if (!appPrefs.bleEnabled) {
            if (voiceState != VoicePttState::IDLE) {
              abortVoicePtt(nullptr, false);
            }
            if (macroRunner.isHolding()) {
              bleReleaseHeldKey();
            }
            if (bleTextTyper.isActive()) {
              bleTextTyper.abort();
              bleTextOrigin = BleTextOrigin::NONE;
            }
            bleDisable();
            lastBleConnected = false;
          }
          handled = true;
          break;
        case SettingsItem::BRIGHTNESS:
          appPrefs.brightness = cycleBrightness(appPrefs.brightness, delta);
          saveBrightness(appPrefs.brightness);
          M5Cardputer.Display.setBrightness(appPrefs.brightness);
          handled = true;
          break;
        case SettingsItem::AUTO_DIM:
          appPrefs.dimTimeoutSec = cycleDimTimeout(appPrefs.dimTimeoutSec, delta);
          saveDimTimeoutSec(appPrefs.dimTimeoutSec);
          handled = true;
          break;
        case SettingsItem::SCREEN_OFF:
          appPrefs.offTimeoutSec = cycleOffTimeout(appPrefs.offTimeoutSec, delta);
          saveOffTimeoutSec(appPrefs.offTimeoutSec);
          handled = true;
          break;
        case SettingsItem::IMU_WAKE:
          if (imuAvailable) {
            appPrefs.imuWakeEnabled = !appPrefs.imuWakeEnabled;
            saveImuWakeEnabled(appPrefs.imuWakeEnabled);
            imuGesture.reset();
            handled = true;
          }
          break;
        case SettingsItem::FLIP_MUTE:
          if (imuAvailable) {
            appPrefs.flipMuteEnabled = !appPrefs.flipMuteEnabled;
            saveFlipMuteEnabled(appPrefs.flipMuteEnabled);
            imuGesture.reset();
            handled = true;
          }
          break;
        case SettingsItem::SOUND:
          appPrefs.soundEnabled = !appPrefs.soundEnabled;
          saveSoundEnabled(appPrefs.soundEnabled);
          if (appPrefs.soundEnabled) {
            playClickTone();
          }
          handled = true;
          break;
        case SettingsItem::IR_LEARN:
          if (isConfirm) {
            irLearnView = IrLearnView{};
            irLearnView.rxPin = appPrefs.irRxPin;
            learnedSignals.clear();
            lastCursorBlinkMs = millis();
            currentScreen = ScreenState::IR_LEARN;
            handled = true;
          }
          break;
        case SettingsItem::IR_RX_PIN:
          appPrefs.irRxPin = appPrefs.irRxPin == GROVE_PIN_G1 ? GROVE_PIN_G2 : GROVE_PIN_G1;
          saveIrRxPin(appPrefs.irRxPin);
          handled = true;
          break;
        case SettingsItem::VOICE_STT:
          appPrefs.voiceSttEnabled = !appPrefs.voiceSttEnabled;
          saveVoiceSttEnabled(appPrefs.voiceSttEnabled);
          if (!appPrefs.voiceSttEnabled && voiceState != VoicePttState::IDLE) {
            abortVoicePtt(nullptr, false);
          }
          handled = true;
          break;
        case SettingsItem::HOME_ASSISTANT:
          if (isConfirm) {
            openHaSetup();
            handled = true;
          }
          break;
        case SettingsItem::HA_STATE_POLL:
          appPrefs.haStatePollEnabled = !appPrefs.haStatePollEnabled;
          saveHaStatePollEnabled(appPrefs.haStatePollEnabled);
          if (!appPrefs.haStatePollEnabled) {
            haStateTracker.reset(millis());
          }
          handled = true;
          break;
        case SettingsItem::MENU_ORDER:
          if (isConfirm) {
            menuOrderSelected = 0;
            menuOrderGrabbed = false;
            currentScreen = ScreenState::MENU_ORDER;
            handled = true;
          }
          break;
        case SettingsItem::RELOAD_CONFIG:
          if (isConfirm) {
            reloadAppConfig();
            playClickTone();
            handled = true;
          }
          break;
        case SettingsItem::ABOUT:
          if (isConfirm) {
            currentScreen = ScreenState::ABOUT;
            handled = true;
          }
          break;
        case SettingsItem::COUNT:
          break;
      }
      if (handled) {
        renderCurrentScreen();
      }
    }
    return;
  }

  if (currentScreen == ScreenState::LAUNCHER && (key == 'w' || key == 'W')) {
    wifiReturnScreen = ScreenState::LAUNCHER;
    currentScreen = ScreenState::WIFI;
    renderCurrentScreen();
    return;
  }

  if (appConfig.devices.empty()) {
    return;
  }

  if (currentScreen == ScreenState::LAUNCHER) {
    if (key == ',' || key == '/') {
      const size_t next =
          stepVisibleDevice(appConfig.devices, selectedDevice, key == ',' ? -1 : 1);
      if (next != selectedDevice) {
        selectedDevice = next;
        renderCurrentScreen();
      }
    } else if (key == '\n') {
      selectedDevice = ensureVisibleDeviceIndex(appConfig.devices, selectedDevice);
      if (appConfig.devices[selectedDevice].mode == DeviceMode::SETTINGS) {
        selectedSetting = 0;
        currentScreen = ScreenState::SETTINGS;
        renderCurrentScreen();
        return;
      }
      openSelectedRemote(true);
      renderCurrentScreen();
    }
    return;
  }

  // Remote screen
  if (voiceState != VoicePttState::IDLE) {
    if (key == '`' || key == 0x1B) {
      abortVoicePtt("Voice aborted", true);
      renderCurrentScreen();
    }
    return;
  }
  if (macroRunner.isActive()) {
    if (key == '`' || key == 0x1B) {
      const std::string abortedLabel = macroRunner.label();
      abortActiveMacro();
      snprintf(statusText, sizeof(statusText), "Aborted: %.28s", abortedLabel.c_str());
      playErrorTone();
      renderCurrentScreen();
    }
    return;
  }
  if (bleTextTyper.isActive()) {
    if (key == '`' || key == 0x1B) {
      bleTextTyper.abort();
      bleTextOrigin = BleTextOrigin::NONE;
      snprintf(statusText, sizeof(statusText), "Typing aborted");
      playErrorTone();
      renderCurrentScreen();
    }
    return;
  }

  if (key == '`' || key == 0x1B) {
    keyRepeat.reset();
    releaseBleHold();
    if (appConfig.devices[selectedDevice].mode == DeviceMode::BLE_KEYBOARD) {
      bleSetAdvertising(false);
    }
    currentScreen = ScreenState::LAUNCHER;
    renderCurrentScreen();
    return;
  }

  const Device& device = appConfig.devices[selectedDevice];
  if (device.mode == DeviceMode::BLE_KEYBOARD && !bleTypeMode && appPrefs.voiceSttEnabled &&
      (key == 'v' || key == 'V')) {
    startVoicePtt(VoiceTrigger::KEY_V);
    return;
  }
  const bool isBleType = device.mode == DeviceMode::BLE_KEYBOARD && bleTypeMode;
  const bool sent = dispatchRemoteKey(key, fnHeld, false, false);
  if (sent && isRepeatableKey(key, fnHeld, isBleType)) {
    const uint32_t now = millis();
    keyRepeat.active = true;
    keyRepeat.key = key;
    keyRepeat.fnHeld = fnHeld;
    keyRepeat.pressedAtMs = now;
    keyRepeat.lastRepeatMs = now;
    keyRepeat.repeating = false;
    keyRepeat.necRepeatArmed = false;
  } else {
    keyRepeat.reset();
  }
}

bool writeSerialAll(const uint8_t* data, size_t len, uint32_t timeoutMs = 1500) {
  const uint32_t startMs = millis();
  size_t sent = 0;
  while (sent < len) {
    const size_t n = Serial.write(data + sent, len - sent);
    if (n > 0) {
      sent += n;
    } else {
      if (millis() - startMs >= timeoutMs) {
        return false;
      }
      yield();
    }
  }
  return true;
}

void streamScreenshotOverSerial() {
  lastActivityMs = millis();
  applyDisplayPower(DisplayPowerState::ACTIVE);
  screenDirty = false;
  renderCurrentScreen();

  const size_t payloadBytes =
      static_cast<size_t>(SCREEN_WIDTH) * static_cast<size_t>(SCREEN_HEIGHT) * 3u;
  Serial.printf("\n%s %d %d RGB888 %u\n", SCREENSHOT_BEGIN_PREFIX, SCREEN_WIDTH, SCREEN_HEIGHT,
                static_cast<unsigned>(payloadBytes));

  uint8_t rowBuf[SCREEN_WIDTH * 3];
  uint32_t crc = screenshotCrc32Init();
  for (int16_t y = 0; y < SCREEN_HEIGHT; ++y) {
    uiReadRowRGB(y, rowBuf);
    crc = screenshotCrc32Update(crc, rowBuf, sizeof(rowBuf));
    if (!writeSerialAll(rowBuf, sizeof(rowBuf))) {
      return;
    }
    if ((y & 7) == 7) {
      yield();
    }
  }

  crc = screenshotCrc32Finalize(crc);
  Serial.printf("%s %08lX\n", SCREENSHOT_END_PREFIX, static_cast<unsigned long>(crc));
  Serial.flush();
}

void applySerialScreenTarget(const SerialCommand& cmd) {
  lastActivityMs = millis();
  applyDisplayPower(DisplayPowerState::ACTIVE);
  keyRepeat.reset();
  releaseBleHold();
  abortActiveMacro();

  if (currentScreen == ScreenState::IR_LEARN && irLearnIsActive()) {
    irLearnEnd();
  }
  if (currentScreen == ScreenState::WIFI_MANUAL && wifiManual.step == WifiManualStep::CONNECTING) {
    wifiManager.cancelManualConnect();
    lastWifiState = wifiManager.getState();
  }

  switch (cmd.screen) {
    case SerialScreenTarget::LAUNCHER:
      selectedDevice = ensureVisibleDeviceIndex(appConfig.devices, 0);
      currentScreen = ScreenState::LAUNCHER;
      break;
    case SerialScreenTarget::REMOTE: {
      size_t idx = appConfig.devices.size();
      for (size_t i = 0; i < appConfig.devices.size(); ++i) {
        if (appConfig.devices[i].mode == DeviceMode::IR) {
          idx = i;
          break;
        }
      }
      if (idx >= appConfig.devices.size()) {
        Serial.printf("%s no_ir_device\n", SCREENSHOT_ERR_PREFIX);
        Serial.flush();
        return;
      }
      selectedDevice = idx;
      openSelectedRemote(false);
      break;
    }
    case SerialScreenTarget::BLE:
    case SerialScreenTarget::BLE_TYPE: {
      size_t idx = appConfig.devices.size();
      for (size_t i = 0; i < appConfig.devices.size(); ++i) {
        if (appConfig.devices[i].mode == DeviceMode::BLE_KEYBOARD) {
          idx = i;
          break;
        }
      }
      if (idx >= appConfig.devices.size()) {
        Serial.printf("%s no_ble_device\n", SCREENSHOT_ERR_PREFIX);
        Serial.flush();
        return;
      }
      selectedDevice = idx;
      openSelectedRemote(false);
      bleTypeMode = (cmd.screen == SerialScreenTarget::BLE_TYPE);
      break;
    }
    case SerialScreenTarget::SETTINGS:
      selectedSetting = 0;
      currentScreen = ScreenState::SETTINGS;
      break;
    case SerialScreenTarget::WIFI:
      wifiReturnScreen = ScreenState::LAUNCHER;
      currentScreen = ScreenState::WIFI;
      break;
    case SerialScreenTarget::WIFI_MANUAL:
      openManualWifi();
      break;
    case SerialScreenTarget::IR_LEARN:
      irLearnView = IrLearnView{};
      irLearnView.rxPin = appPrefs.irRxPin;
      learnedSignals.clear();
      lastCursorBlinkMs = millis();
      currentScreen = ScreenState::IR_LEARN;
      break;
    case SerialScreenTarget::DEVICE_INDEX:
      if (cmd.deviceIndex >= appConfig.devices.size()) {
        Serial.printf("%s invalid_device_index\n", SCREENSHOT_ERR_PREFIX);
        Serial.flush();
        return;
      }
      selectedDevice = cmd.deviceIndex;
      if (appConfig.devices[selectedDevice].mode == DeviceMode::SETTINGS) {
        currentScreen = ScreenState::SETTINGS;
      } else {
        openSelectedRemote(false);
      }
      break;
  }

  renderCurrentScreen();
  Serial.printf("%s SCREEN %s\n", SCREENSHOT_OK_PREFIX, cmd.arg.c_str());
  Serial.flush();
}

void pollSerialCommands() {
  while (Serial.available() > 0) {
    const int raw = Serial.read();
    if (raw < 0) {
      break;
    }
    const uint8_t b = static_cast<uint8_t>(raw);
    const SerialMuxResult res = serialMux.feed(b);
    if (res.forwardToImprov) {
      wifiManager.feedImprovByte(b);
    }
    if (res.hasCommand) {
      const SerialCommand cmd = parseSerialCommand(res.commandLine);
      switch (cmd.kind) {
        case SerialCommandKind::PING:
          Serial.printf("%s PONG\n", SCREENSHOT_OK_PREFIX);
          Serial.flush();
          break;
        case SerialCommandKind::SCREENSHOT:
          streamScreenshotOverSerial();
          break;
        case SerialCommandKind::SET_SCREEN:
          applySerialScreenTarget(cmd);
          break;
        case SerialCommandKind::INVALID:
          Serial.printf("%s unknown_command\n", SCREENSHOT_ERR_PREFIX);
          Serial.flush();
          break;
        case SerialCommandKind::NONE:
          break;
      }
    }
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  M5Cardputer.Display.setRotation(SCREEN_ROTATION);
  M5Cardputer.Speaker.setVolume(AUDIO_VOLUME);
  imuAvailable = M5.Imu.isEnabled();
  lastImuPollMs = millis();

  appPrefs = loadAppPrefs();
  M5Cardputer.Display.setBrightness(appPrefs.brightness);

  appConfig = loadDeviceConfig(storedHaCredentials());
  appendSettingsCard(appConfig);
  applyMenuOrder(&appConfig.devices, appPrefs.menuOrder);
  applyHiddenMenus(&appConfig.devices, appPrefs.hiddenMenus);
  irsend.begin();
  uiInit();
  WifiAppHooks wifiHooks;
  wifiHooks.getDevices = []() -> const std::vector<Device>* { return &appConfig.devices; };
  wifiHooks.getConfigSource = []() -> ConfigSource { return appConfig.source; };
  wifiHooks.isBleEnabled = []() -> bool { return appPrefs.bleEnabled; };
  wifiHooks.isBleConnected = []() -> bool { return bleIsConnected(); };
  wifiHooks.reloadConfig = []() -> bool { return reloadAppConfig(); };
  wifiHooks.getSttUrl = []() -> std::string { return effectiveSttUrl(); };
  wifiHooks.setSttUrl = [](const std::string& rawUrl, std::string* errOut) -> bool {
    const std::string trimmed = webhook_detail::trimAscii(rawUrl);
    if (trimmed.empty()) {
      appPrefs.sttUrl.clear();
      appConfig.sttUrl.clear();
      saveSttUrl("");
      pendingUiRefresh = true;
      return true;
    }
    if (trimmed.size() > MAX_STT_URL_LEN) {
      if (errOut != nullptr) {
        *errOut = "STT URL too long";
      }
      return false;
    }
    if (!parseHttpUrl(trimmed, nullptr, errOut)) {
      return false;
    }
    appPrefs.sttUrl = trimmed;
    appConfig.sttUrl.clear();
    saveSttUrl(trimmed);
    pendingUiRefresh = true;
    return true;
  };
  wifiHooks.isSttEnabled = []() -> bool { return appPrefs.voiceSttEnabled; };
  wifiHooks.getHaUrl = []() -> std::string { return effectiveHaUrl(); };
  wifiHooks.hasHaToken = []() -> bool { return !effectiveHaToken().empty(); };
  wifiHooks.getHaToken = []() -> std::string { return effectiveHaToken(); };
  wifiHooks.setHaConfig = [](const std::string& rawUrl, bool updateToken,
                             const std::string& rawToken, std::string* errOut) -> bool {
    const std::string trimmedUrl = webhook_detail::trimAscii(rawUrl);
    std::string normUrl;
    if (!trimmedUrl.empty()) {
      if (!normalizeHaBaseUrl(trimmedUrl, &normUrl, errOut)) {
        return false;
      }
    }

    std::string normToken;
    if (updateToken) {
      if (!sanitizeHaToken(rawToken, &normToken, errOut)) {
        return false;
      }
    }

    appPrefs.haUrl = normUrl;
    saveHaUrl(normUrl);
    if (updateToken) {
      appPrefs.haToken = normToken;
      saveHaToken(normToken);
    }
    reloadAppConfig();
    pendingUiRefresh = true;
    return true;
  };
  wifiHooks.setWifiTimeoutSec = [](uint16_t seconds) {
    const uint16_t sanitized = sanitizeWifiTimeout(seconds);
    appPrefs.wifiTimeoutSec = sanitized;
    saveWifiTimeoutSec(sanitized);
    wifiManager.setIdleTimeoutSec(sanitized);
    pendingUiRefresh = true;
  };
  wifiManager.setAppHooks(wifiHooks);
  wifiManager.setIdleTimeoutSec(appPrefs.wifiTimeoutSec);
  wifiManager.begin(configSourceLabel(appConfig.source));
  lastWifiState = wifiManager.getState();

  batteryPct = M5Cardputer.Power.getBatteryLevel();
  lastBatteryPollMs = millis();

  const StartupSelection startup =
      resolveStartupDevice(appConfig.devices, appPrefs.lastDevice, appConfig.defaultDevice);
  selectedDevice = startup.deviceIndex;
  if (startup.openRemote) {
    openSelectedRemote(false);
  }

  lastActivityMs = millis();
  renderCurrentScreen();
}

void loop() {
  M5Cardputer.update();
  pollSerialCommands();
  wifiManager.update();

  const WifiState currentWifiState = wifiManager.getState();
  uint32_t now = millis();
  if (pendingUiRefresh) {
    pendingUiRefresh = false;
    renderCurrentScreen();
  }
  if (reloadFeedbackUntilMs != 0 && static_cast<int32_t>(now - reloadFeedbackUntilMs) >= 0) {
    reloadFeedbackUntilMs = 0;
    if (currentScreen == ScreenState::SETTINGS) {
      renderCurrentScreen();
    }
  }
  RemoteSendRequest apiReq;
  if (now - lastApiSendMs >= API_SEND_MIN_GAP_MS && !macroRunner.isActive() &&
      !bleTextTyper.isActive() && voiceState == VoicePttState::IDLE &&
      wifiManager.popQueuedCommand(&apiReq)) {
    lastApiSendMs = now;
    executeApiSendRequest(apiReq);
  }
  LanHttpResult httpRes;
  if (lanHttpPopResult(&httpRes)) {
    if (httpRes.kind == LanHttpKind::WEBHOOK) {
      formatWebhookStatus(httpRes.httpCode, httpRes.label,
                          httpRes.error.empty() ? nullptr : httpRes.error.c_str(), statusText,
                          sizeof(statusText));
      lastBleStatusChangeMs = now;
      if (httpRes.ok) {
        playClickTone();
      } else {
        playErrorTone();
      }
      if (httpRes.ok && !httpRes.entityId.empty()) {
        haStateTracker.scheduleRefresh(httpRes.entityId, now, HA_POST_ACTION_REFRESH_MS);
      }
      if (httpRes.fromMacro && macroRunner.isActive()) {
        macroRunner.delayNextStepFrom(now, pendingMacroWebhookDelayMs);
        pendingMacroWebhookDelayMs = 0;
      }
      renderCurrentScreen();
    } else if (httpRes.kind == LanHttpKind::NOW_PLAYING) {
      std::string parsedNp;
      const std::string prevNp = nowPlayingText;
      if (httpRes.ok && parseNowPlayingJson(httpRes.body, &parsedNp)) {
        nowPlayingText = std::move(parsedNp);
      } else {
        nowPlayingText.clear();
      }
      if (nowPlayingText != prevNp && currentScreen == ScreenState::REMOTE &&
          !appConfig.devices.empty() &&
          appConfig.devices[selectedDevice].mode == DeviceMode::BLE_KEYBOARD &&
          voiceState == VoicePttState::IDLE) {
        renderCurrentScreen();
      }
    } else if (httpRes.kind == LanHttpKind::HA_STATE) {
      const HaEntityState state =
          httpRes.ok ? parseHaEntityStateJson(httpRes.body) : HaEntityState::UNKNOWN;
      if (haStateTracker.recordResult(httpRes.entityId, state, now) &&
          currentScreen == ScreenState::REMOTE && !appConfig.devices.empty() &&
          appConfig.devices[selectedDevice].mode != DeviceMode::BLE_KEYBOARD &&
          appConfig.devices[selectedDevice].mode != DeviceMode::SETTINGS &&
          voiceState == VoicePttState::IDLE) {
        renderCurrentScreen();
      }
    }
  }
  if (currentScreen == ScreenState::REMOTE && !appConfig.devices.empty() &&
      appConfig.devices[selectedDevice].mode == DeviceMode::BLE_KEYBOARD &&
      appPrefs.voiceSttEnabled && voiceState == VoicePttState::IDLE &&
      M5Cardputer.BtnA.wasPressed()) {
    lastActivityMs = now;
    if (displayPowerState != DisplayPowerState::ACTIVE) {
      applyDisplayPower(DisplayPowerState::ACTIVE);
    }
    startVoicePtt(VoiceTrigger::BTN_A);
  }
  if (voiceState == VoicePttState::RECORDING) {
    lastActivityMs = now;
    wifiManager.touchActivity();
    const bool stopRequested = !isVoiceTriggerHeld(voiceTrigger) ||
                               hasElapsedMs(now, voiceStartMs, VOICE_MAX_DURATION_MS);
    while (voiceQueuedCount > 0 && M5Cardputer.Mic.isRecording() < voiceQueuedCount) {
      const int16_t* doneBuf = voicePcmBuf[voiceReadIdx];
      voiceLevelPct = computePcmLevelPct(doneBuf, VOICE_CHUNK_SAMPLES);
      if (!lanSttStream.writePcmChunk(doneBuf, VOICE_CHUNK_SAMPLES)) {
        abortVoicePtt("Voice: Write Err", true);
        renderCurrentScreen();
        break;
      }
      voiceReadIdx ^= 1U;
      --voiceQueuedCount;
    }
    if (voiceState == VoicePttState::RECORDING) {
      if (stopRequested) {
        const uint32_t drainStart = millis();
        while (voiceQueuedCount > 0 && !hasElapsedMs(millis(), drainStart, 80)) {
          if (M5Cardputer.Mic.isRecording() < voiceQueuedCount) {
            const int16_t* doneBuf = voicePcmBuf[voiceReadIdx];
            lanSttStream.writePcmChunk(doneBuf, VOICE_CHUNK_SAMPLES);
            voiceReadIdx ^= 1U;
            --voiceQueuedCount;
          } else {
            delay(2);
          }
        }
        restoreSpeakerAfterMic();
        const uint32_t recordedMs = millis() - voiceStartMs;
        if (recordedMs < VOICE_MIN_DURATION_MS) {
          abortVoicePtt("Voice: Too short", true);
          renderCurrentScreen();
        } else if (!lanSttStream.finishUpload(millis())) {
          abortVoicePtt("Voice: Send Err", true);
          renderCurrentScreen();
        } else {
          voiceState = VoicePttState::TRANSCRIBING;
          voiceTrigger = VoiceTrigger::NONE;
          voiceLevelPct = 0;
          snprintf(statusText, sizeof(statusText), "Transcribing...");
          renderCurrentScreen();
        }
      } else {
        while (voiceQueuedCount < 2) {
          const size_t qIdx = (voiceReadIdx + voiceQueuedCount) & 1U;
          if (M5Cardputer.Mic.record(voicePcmBuf[qIdx], VOICE_CHUNK_SAMPLES, VOICE_SAMPLE_RATE_HZ,
                                     false)) {
            ++voiceQueuedCount;
          } else {
            break;
          }
        }
        if (hasElapsedMs(now, voiceLastUiMs, VOICE_UI_REFRESH_MS)) {
          voiceLastUiMs = now;
          const uint32_t elapsed = now - voiceStartMs;
          snprintf(statusText, sizeof(statusText), "REC %u.%us",
                   static_cast<unsigned>(elapsed / 1000U),
                   static_cast<unsigned>((elapsed % 1000U) / 100U));
          renderCurrentScreen();
        }
      }
    }
  } else if (voiceState == VoicePttState::TRANSCRIBING) {
    lastActivityMs = now;
    wifiManager.touchActivity();
    std::string transcript;
    std::string err;
    const SttPollStatus st = lanSttStream.pollResponse(now, &transcript, &err);
    if (st == SttPollStatus::DONE) {
      voiceState = VoicePttState::IDLE;
      voiceTrigger = VoiceTrigger::NONE;
      if (!appPrefs.bleEnabled || !bleIsConnected()) {
        snprintf(statusText, sizeof(statusText), "Voice: BLE Disc");
        lastBleStatusChangeMs = now;
        playErrorTone();
      } else {
        bleTextTyper.start(transcript, false, appConfig.sttSubmit, now);
        bleTextOrigin = BleTextOrigin::VOICE;
        snprintf(statusText, sizeof(statusText), "Voice: %.28s", transcript.c_str());
        lastBleStatusChangeMs = now;
        playClickTone();
      }
      renderCurrentScreen();
    } else if (st == SttPollStatus::ERROR) {
      char errBuf[40];
      snprintf(errBuf, sizeof(errBuf), "Voice: %.28s", err.empty() ? "Err" : err.c_str());
      abortVoicePtt(errBuf, true);
      renderCurrentScreen();
    }
  }
  if (bleTextTyper.isActive()) {
    lastActivityMs = now;
    if (!appPrefs.bleEnabled || !bleIsConnected()) {
      bleTextTyper.abort();
      bleTextOrigin = BleTextOrigin::NONE;
      snprintf(statusText, sizeof(statusText), "BLE Type: Disc");
      lastBleStatusChangeMs = now;
      playErrorTone();
      renderCurrentScreen();
    } else {
      char ch = 0;
      const BleTextTickAction action = bleTextTyper.tick(now, &ch);
      if (action == BleTextTickAction::CLEAR_FIELD) {
        bleClearTextField();
      } else if (action == BleTextTickAction::SEND_CHAR) {
        bleSendTypeKey(ch, false, nullptr, 0);
      } else if (action == BleTextTickAction::SUBMIT_ENTER) {
        bleSendTypeKey('\n', false, nullptr, 0);
      } else if (action == BleTextTickAction::COMPLETED) {
        if (bleTextOrigin == BleTextOrigin::MACRO) {
          bleTextOrigin = BleTextOrigin::NONE;
          macroRunner.delayNextStepFrom(now, pendingMacroTextDelayMs);
          pendingMacroTextDelayMs = 0;
        } else if (bleTextOrigin == BleTextOrigin::VOICE) {
          bleTextOrigin = BleTextOrigin::NONE;
          snprintf(statusText, sizeof(statusText), "Voice: Typed");
          lastBleStatusChangeMs = now;
          renderCurrentScreen();
        } else {
          bleTextOrigin = BleTextOrigin::NONE;
          snprintf(statusText, sizeof(statusText), "API: Typed");
          lastBleStatusChangeMs = now;
          renderCurrentScreen();
        }
      }
    }
  }
  const bool waitingMacroWebhook =
      lanHttpIsBusy() && lanHttpActiveKind() == LanHttpKind::WEBHOOK;
  if (macroRunner.isActive() && !bleTextTyper.isActive() && !waitingMacroWebhook) {
    lastActivityMs = now;
    MacroStep step;
    size_t stepNum = 0;
    size_t totalSteps = 0;
    const std::string runningLabel = macroRunner.label();
    const MacroTickResult tick = macroRunner.tick(now, &step, &stepNum, &totalSteps);
    if (tick == MacroTickResult::RUN_STEP) {
      executeMacroStep(step, stepNum, totalSteps, false);
    } else if (tick == MacroTickResult::HOLD_START) {
      executeMacroStep(step, stepNum, totalSteps, true);
    } else if (tick == MacroTickResult::HOLD_RELEASE) {
      bleReleaseHeldKey();
      snprintf(statusText, sizeof(statusText), "M %u/%u: Done Hold",
               static_cast<unsigned>(stepNum), static_cast<unsigned>(totalSteps));
      renderCurrentScreen();
    } else if (tick == MacroTickResult::COMPLETED) {
      setStatus("Done: ", runningLabel.c_str());
      renderCurrentScreen();
    }
  }
  if (currentScreen == ScreenState::IR_LEARN && irLearnView.step == IrLearnStep::WAIT_SIGNAL) {
    if (irLearnPoll(&pendingCapture)) {
      irLearnEnd();
      lastActivityMs = now;
      playClickTone();
      irLearnView.lastSummary = pendingCapture.summary;
      char defaultName[16];
      snprintf(defaultName, sizeof(defaultName), "Btn%u",
               static_cast<unsigned>(learnedSignals.size() + 1));
      irLearnView.inputBuffer = defaultName;
      irLearnView.cursorVisible = true;
      lastCursorBlinkMs = now;
      irLearnView.step = IrLearnStep::NAME_BUTTON;
      renderCurrentScreen();
    }
  }
  if (currentWifiState != lastWifiState) {
    lastWifiState = currentWifiState;
    if (currentScreen == ScreenState::WIFI_MANUAL &&
        wifiManual.step == WifiManualStep::CONNECTING) {
      if (currentWifiState == WifiState::CONNECTED) {
        wifiManual.step = WifiManualStep::SUCCESS;
        wifiManual.ip = wifiManager.getSnapshot().ip;
      } else if (currentWifiState == WifiState::DISCONNECTED) {
        wifiManual.step = WifiManualStep::FAILED;
      }
    }
    renderCurrentScreen();
  }

  if (displayPowerState != DisplayPowerState::OFF &&
      ((currentScreen == ScreenState::WIFI_MANUAL &&
        (wifiManual.step == WifiManualStep::WAIT_SSID ||
         wifiManual.step == WifiManualStep::WAIT_PASSWORD)) ||
       (currentScreen == ScreenState::HA_SETUP &&
        (haSetup.step == HaSetupStep::WAIT_URL ||
         haSetup.step == HaSetupStep::WAIT_TOKEN)) ||
       (currentScreen == ScreenState::IR_LEARN &&
        (irLearnView.step == IrLearnStep::ENTER_REMOTE_NAME ||
         irLearnView.step == IrLearnStep::NAME_BUTTON))) &&
      now - lastCursorBlinkMs >= CURSOR_BLINK_INTERVAL_MS) {
    lastCursorBlinkMs = now;
    if (currentScreen == ScreenState::WIFI_MANUAL) {
      wifiManual.cursorVisible = !wifiManual.cursorVisible;
    } else if (currentScreen == ScreenState::HA_SETUP) {
      haSetup.cursorVisible = !haSetup.cursorVisible;
    } else {
      irLearnView.cursorVisible = !irLearnView.cursorVisible;
    }
    renderCurrentScreen();
  }

  if (now - lastBatteryPollMs >= BATTERY_POLL_INTERVAL_MS) {
    lastBatteryPollMs = now;
    const int latestPct = M5Cardputer.Power.getBatteryLevel();
    const bool batteryChanged = latestPct != batteryPct;
    const bool refreshWifiRssi =
        currentScreen == ScreenState::WIFI && currentWifiState == WifiState::CONNECTED;
    if (batteryChanged) {
      batteryPct = latestPct;
      if (bleIsStarted()) {
        bleSetBatteryLevel(batteryPct);
      }
    }
    if (batteryChanged || refreshWifiRssi) {
      renderCurrentScreen();
    }
  }

  if (currentScreen == ScreenState::REMOTE && !appConfig.devices.empty() &&
      appConfig.devices[selectedDevice].mode == DeviceMode::BLE_KEYBOARD) {
    const bool connected = bleIsConnected();
    if (connected != lastBleConnected) {
      lastBleConnected = connected;
      if (connected) {
        bleSyncConnectedPeer();
        batteryPct = M5Cardputer.Power.getBatteryLevel();
        bleSetBatteryLevel(batteryPct);
        snprintf(statusText, sizeof(statusText), "BLE Connected");
      } else {
        keyRepeat.reset();
        releaseBleHold();
        if (macroRunner.isHolding()) {
          bleReleaseHeldKey();
        }
        if (bleTextTyper.isActive()) {
          bleTextTyper.abort();
          bleTextOrigin = BleTextOrigin::NONE;
        }
        if (voiceState != VoicePttState::IDLE) {
          abortVoicePtt("Voice: BLE Disc", true);
        }
        setPairPrompt();
      }
      renderCurrentScreen();
    }
    if (connected && !nowPlayingText.empty() && voiceState == VoicePttState::IDLE &&
        !bleTextTyper.isActive() && strcmp(statusText, "BLE Connected") != 0 &&
        hasElapsedMs(now, lastBleStatusChangeMs, BLE_TRANSIENT_STATUS_MS)) {
      snprintf(statusText, sizeof(statusText), "BLE Connected");
      renderCurrentScreen();
    }
    const std::string& npUrl = appConfig.devices[selectedDevice].nowPlayingUrl;
    if (displayPowerState == DisplayPowerState::ACTIVE &&
        currentWifiState == WifiState::CONNECTED && !npUrl.empty() &&
        voiceState == VoicePttState::IDLE && !lanHttpIsBusy() && !macroRunner.isActive() &&
        !bleTextTyper.isActive() &&
        hasElapsedMs(now, lastNowPlayingPollMs, NOW_PLAYING_POLL_INTERVAL_MS)) {
      lastNowPlayingPollMs = now;
      const std::string haUrl = effectiveHaUrl();
      const std::string haToken = effectiveHaToken();
      std::string authHeader;
      if (!haUrl.empty() && !haToken.empty() && isSameHttpOrigin(npUrl, haUrl)) {
        authHeader = formatHaAuthHeader(haToken);
      }
      lanHttpStartNowPlaying(npUrl, authHeader);
    }
  } else if (currentScreen == ScreenState::REMOTE && !appConfig.devices.empty() &&
             appConfig.devices[selectedDevice].mode != DeviceMode::BLE_KEYBOARD &&
             appConfig.devices[selectedDevice].mode != DeviceMode::SETTINGS) {
    const Device& activeDev = appConfig.devices[selectedDevice];
    if (appPrefs.haStatePollEnabled && activeDev.haStatePoll &&
        displayPowerState == DisplayPowerState::ACTIVE &&
        currentWifiState == WifiState::CONNECTED && voiceState == VoicePttState::IDLE &&
        !lanHttpIsBusy() && !macroRunner.isActive() && !bleTextTyper.isActive()) {
      const std::string haUrl = effectiveHaUrl();
      if (!haUrl.empty()) {
        std::string pollEntity;
        if (haStateTracker.nextEntityToPoll(activeDev, remotePage, COMMANDS_PER_PAGE, now,
                                            &pollEntity)) {
          std::string stateUrl;
          if (buildHaStateUrl(haUrl, pollEntity, &stateUrl)) {
            lanHttpStartHaState(stateUrl, formatHaAuthHeader(effectiveHaToken()), pollEntity);
          }
        }
      }
    }
  }

  if (M5Cardputer.Keyboard.isChange()) {
    lastActivityMs = now;
    if (!M5Cardputer.Keyboard.isPressed()) {
      keyEdgeTracker.reset();
      keyRepeat.reset();
      releaseBleHold();
    } else {
      const auto status = M5Cardputer.Keyboard.keysState();
      KeyEdgeSnapshot snap;
      snap.tab = status.tab;
      snap.del = status.del;
      snap.enter = status.enter;
      snap.hidKeys = status.hid_keys;
      snap.word = status.word;
      const KeyEdgeDelta delta = keyEdgeTracker.update(snap);
      if (currentScreen == ScreenState::WIFI || currentScreen == ScreenState::WIFI_MANUAL) {
        wifiManager.touchActivity();
      }
      if (displayPowerState == DisplayPowerState::OFF) {
        applyDisplayPower(DisplayPowerState::ACTIVE);
        delay((wifiManager.isActiveServer() || voiceState != VoicePttState::IDLE) ? 2 : 10);
        return;
      }
      if (displayPowerState == DisplayPowerState::DIMMED) {
        applyDisplayPower(DisplayPowerState::ACTIVE);
      }

      if (delta.hasAnyNewPress()) {
        keyRepeat.reset();
        releaseBleHold();
        if (imuAvailable) {
          float ax = 0.0f;
          float ay = 0.0f;
          float az = 0.0f;
          if (M5.Imu.getAccel(&ax, &ay, &az)) {
            imuGesture.noteFaceUpSample(az);
          }
        }

        if (currentScreen == ScreenState::WIFI_MANUAL) {
          if (delta.tabPressed && wifiManual.step == WifiManualStep::WAIT_PASSWORD) {
            wifiManual.maskPassword = !wifiManual.maskPassword;
            renderCurrentScreen();
            delay((wifiManager.isActiveServer() || voiceState != VoicePttState::IDLE) ? 2 : 10);
            return;
          }
          if (status.fn && delta.delPressed &&
              (wifiManual.step == WifiManualStep::WAIT_SSID ||
               wifiManual.step == WifiManualStep::WAIT_PASSWORD)) {
            wifiManual.inputBuffer.clear();
            wifiManual.cursorVisible = true;
            lastCursorBlinkMs = millis();
            renderCurrentScreen();
            delay((wifiManager.isActiveServer() || voiceState != VoicePttState::IDLE) ? 2 : 10);
            return;
          }
        }

        if (currentScreen == ScreenState::HA_SETUP) {
          if (delta.tabPressed && haSetup.step == HaSetupStep::WAIT_TOKEN) {
            haSetup.maskToken = !haSetup.maskToken;
            renderCurrentScreen();
            delay((wifiManager.isActiveServer() || voiceState != VoicePttState::IDLE) ? 2 : 10);
            return;
          }
          if (status.fn && delta.delPressed) {
            if (haSetup.step == HaSetupStep::WAIT_URL) {
              haSetup.inputBuffer.clear();
              haSetup.errorText.clear();
              haSetup.cursorVisible = true;
              lastCursorBlinkMs = millis();
              renderCurrentScreen();
              delay((wifiManager.isActiveServer() || voiceState != VoicePttState::IDLE) ? 2 : 10);
              return;
            }
            if (haSetup.step == HaSetupStep::WAIT_TOKEN) {
              if (!haSetup.inputBuffer.empty()) {
                haSetup.inputBuffer.clear();
              } else if (haSetup.hasExistingToken) {
                haSetup.clearExistingToken = !haSetup.clearExistingToken;
              }
              haSetup.errorText.clear();
              haSetup.cursorVisible = true;
              lastCursorBlinkMs = millis();
              renderCurrentScreen();
              delay((wifiManager.isActiveServer() || voiceState != VoicePttState::IDLE) ? 2 : 10);
              return;
            }
          }
        }

        if (currentScreen == ScreenState::IR_LEARN) {
          if (delta.tabPressed) {
            if (irLearnView.step == IrLearnStep::ENTER_REMOTE_NAME) {
              irLearnView.rxPin =
                  irLearnView.rxPin == GROVE_PIN_G1 ? GROVE_PIN_G2 : GROVE_PIN_G1;
              appPrefs.irRxPin = irLearnView.rxPin;
              saveIrRxPin(appPrefs.irRxPin);
              renderCurrentScreen();
              delay((wifiManager.isActiveServer() || voiceState != VoicePttState::IDLE) ? 2 : 10);
              return;
            }
            if (irLearnView.step == IrLearnStep::NAME_BUTTON) {
              IrCommand testCmd;
              if (capturedSignalToIrCommand(pendingCapture, &testCmd)) {
                transmitCommand(testCmd, false, "Test: ");
              } else {
                playErrorTone();
              }
              delay((wifiManager.isActiveServer() || voiceState != VoicePttState::IDLE) ? 2 : 10);
              return;
            }
          }
          if (status.fn && delta.delPressed &&
              (irLearnView.step == IrLearnStep::ENTER_REMOTE_NAME ||
               irLearnView.step == IrLearnStep::NAME_BUTTON)) {
            irLearnView.inputBuffer.clear();
            irLearnView.cursorVisible = true;
            lastCursorBlinkMs = millis();
            renderCurrentScreen();
            delay((wifiManager.isActiveServer() || voiceState != VoicePttState::IDLE) ? 2 : 10);
            return;
          }
        }

        if (currentScreen == ScreenState::REMOTE && !appConfig.devices.empty()) {
          const Device& activeDevice = appConfig.devices[selectedDevice];
          if (activeDevice.mode == DeviceMode::BLE_KEYBOARD) {
            if (delta.tabPressed) {
              if (!appPrefs.bleEnabled) {
                snprintf(statusText, sizeof(statusText), "BLE Off (Settings)");
                playErrorTone();
                renderCurrentScreen();
                delay(10);
                return;
              }
              releaseBleHold();
              bleTypeMode = !bleTypeMode;
              if (bleIsConnected()) {
                snprintf(statusText, sizeof(statusText), "%s",
                         bleTypeMode ? "Type mode" : "Nav mode");
              } else {
                setPairPrompt();
              }
              renderCurrentScreen();
              delay(10);
              return;
            }
            if (bleTypeMode && status.ctrl && delta.delPressed) {
              if (!appPrefs.bleEnabled) {
                snprintf(statusText, sizeof(statusText), "BLE Off (Settings)");
                playErrorTone();
                renderCurrentScreen();
                delay(10);
                return;
              }
              if (!bleIsConnected()) {
                setPairPrompt();
                playErrorTone();
                renderCurrentScreen();
                delay(10);
                return;
              }
              releaseBleHold();
              char label[24] = {};
              if (bleClearTextField(label, sizeof(label))) {
                setStatus("BLE: ", label);
                playClickTone();
              } else {
                playErrorTone();
              }
              renderCurrentScreen();
              delay(10);
              return;
            }
            if (status.opt && delta.delPressed) {
              if (!appPrefs.bleEnabled) {
                snprintf(statusText, sizeof(statusText), "BLE Off (Settings)");
                playErrorTone();
                renderCurrentScreen();
                delay(10);
                return;
              }
              releaseBleHold();
              bleClearSlotBond(activeDevice.bleSlot);
              lastBleConnected = false;
              if (activeDevice.bleSlot > 0) {
                snprintf(statusText, sizeof(statusText), "Slot %u unpair",
                         static_cast<unsigned>(activeDevice.bleSlot + 1));
              } else {
                snprintf(statusText, sizeof(statusText), "Bonds cleared");
              }
              renderCurrentScreen();
              delay(10);
              return;
            }
          } else if (delta.tabPressed && activeDevice.commands.size() > COMMANDS_PER_PAGE) {
            const size_t totalPages =
                (activeDevice.commands.size() + COMMANDS_PER_PAGE - 1) / COMMANDS_PER_PAGE;
            remotePage = (remotePage + 1) % totalPages;
            haStateTracker.onPageChanged(now);
            renderCurrentScreen();
            delay(10);
            return;
          }
        }

        // Note: M5Cardputer puts ' ' into status.word in addition to setting status.space,
        // so only dispatch printable keys (including space) via status.word to avoid double-fire.
        if (delta.enterPressed) {
          handleKey('\n', status.fn);
        }
        if (delta.delPressed) {
          handleKey('\b', status.fn);
        }
        for (char c : delta.newlyPressedWord) {
          handleKey(c, status.fn);
        }
      }
    }
  }

  now = millis();
  if (bleHold.active) {
    if (currentScreen != ScreenState::REMOTE || appConfig.devices.empty() || !bleIsConnected() ||
        !M5Cardputer.Keyboard.isPressed()) {
      releaseBleHold();
    } else {
      const auto status = M5Cardputer.Keyboard.keysState();
      if (!isKeyStillPressed(status, bleHold.key)) {
        releaseBleHold();
      } else {
        lastActivityMs = now;
        if (!bleHold.longPressShown && hasElapsedMs(now, bleHold.pressedAtMs, BLE_LONG_PRESS_MS)) {
          bleHold.longPressShown = true;
          setStatus("BLE Hold: ", bleHold.label);
          renderCurrentScreen();
        }
      }
    }
  }

  if (keyRepeat.active) {
    if (currentScreen != ScreenState::REMOTE || appConfig.devices.empty() ||
        !M5Cardputer.Keyboard.isPressed()) {
      keyRepeat.reset();
    } else {
      const auto status = M5Cardputer.Keyboard.keysState();
      const bool stillHeld = isKeyStillPressed(status, keyRepeat.key);
      const bool isBleType =
          appConfig.devices[selectedDevice].mode == DeviceMode::BLE_KEYBOARD && bleTypeMode;
      if (!stillHeld || (isBleType && status.fn != keyRepeat.fnHeld)) {
        keyRepeat.reset();
      } else {
        lastActivityMs = now;
        if (!keyRepeat.repeating) {
          if (hasElapsedMs(now, keyRepeat.pressedAtMs, KEY_REPEAT_DELAY_MS)) {
            keyRepeat.repeating = true;
            keyRepeat.lastRepeatMs = now;
            if (dispatchRemoteKey(keyRepeat.key, keyRepeat.fnHeld, true, false)) {
              keyRepeat.necRepeatArmed = true;
            } else {
              keyRepeat.reset();
            }
          }
        } else if (hasElapsedMs(now, keyRepeat.lastRepeatMs, KEY_REPEAT_INTERVAL_MS)) {
          keyRepeat.lastRepeatMs = now;
          if (!dispatchRemoteKey(keyRepeat.key, keyRepeat.fnHeld, true, keyRepeat.necRepeatArmed)) {
            keyRepeat.reset();
          }
        }
      }
    }
  }

  now = millis();
  if (imuAvailable && (appPrefs.imuWakeEnabled || appPrefs.flipMuteEnabled) &&
      hasElapsedMs(now, lastImuPollMs, IMU_POLL_INTERVAL_MS)) {
    lastImuPollMs = now;
    float ax = 0.0f;
    float ay = 0.0f;
    float az = 0.0f;
    if (M5.Imu.getAccel(&ax, &ay, &az)) {
      const ImuGestureEvent evt = imuGesture.update(
          ax, ay, az, now, displayPowerState != DisplayPowerState::ACTIVE,
          appPrefs.imuWakeEnabled, appPrefs.flipMuteEnabled);
      if (evt == ImuGestureEvent::PICKUP_WAKE) {
        lastActivityMs = now;
        applyDisplayPower(DisplayPowerState::ACTIVE);
        renderCurrentScreen();
      } else if (evt == ImuGestureEvent::FLIP_MUTE && currentScreen == ScreenState::REMOTE &&
                 !appConfig.devices.empty()) {
        const Device& dev = appConfig.devices[selectedDevice];
        bool muted = false;
        if (dev.mode == DeviceMode::BLE_KEYBOARD) {
          const IrCommand* tvMute = findHybridCommand(dev, 'm');
          if (tvMute != nullptr) {
            muted = transmitCommand(*tvMute, false, "IMU Mute: ");
          } else if (appPrefs.bleEnabled && bleIsConnected()) {
            char label[24] = {};
            muted = bleSendNavKey('m', label, sizeof(label));
            if (muted) {
              snprintf(statusText, sizeof(statusText), "IMU: Flip Mute");
              playClickTone();
            }
          }
        } else if (dev.mode == DeviceMode::IR) {
          const IrCommand* muteCmd = findCommandInList(dev.commands, 'm');
          if (muteCmd != nullptr && !muteCmd->isMacro()) {
            muted = transmitCommand(*muteCmd, false, "IMU Mute: ");
          }
        }
        if (muted) {
          lastActivityMs = now;
          renderCurrentScreen();
        }
      }
    }
  }

  now = millis();
  applyDisplayPower(evaluateDisplayPower(now, lastActivityMs, appPrefs.dimTimeoutSec,
                                         appPrefs.offTimeoutSec));

  delay((wifiManager.isActiveServer() || voiceState != VoicePttState::IDLE) ? 2 : 10);
}
