#pragma once

#include <stdint.h>

#include <string>
#include <vector>

enum class IrProtocol {
  NEC,
  SAMSUNG,
  SONY,
  LG,
  RC5,
  RC6,
  PANASONIC,
  JVC,
  DENON,
  SHARP,
  RAW,
};

struct WebhookHeader {
  std::string name;
  std::string value;
};

struct WebhookAction {
  std::string url;
  std::string method = "POST";
  std::string body;
  std::string contentType;
  std::vector<WebhookHeader> headers;

  bool isValid() const { return !url.empty(); }
};

struct MacroStep {
  std::string device;
  char key = 0;
  std::string label;
  uint32_t delayMs = 0;
  uint32_t holdMs = 0;
  std::string text;
  bool clearBeforeType = false;
  bool submitAfterType = false;
  WebhookAction webhook;

  bool hasTextAction() const { return !text.empty() || clearBeforeType || submitAfterType; }
  bool hasWebhookAction() const { return webhook.isValid(); }
  bool hasAction() const {
    return key != 0 || !label.empty() || hasTextAction() || hasWebhookAction();
  }
};

struct IrCommand {
  char key = 0;
  std::string label;
  IrProtocol protocol = IrProtocol::NEC;
  uint64_t code = 0;
  uint16_t bits = 32;
  uint16_t rawFreqHz = 38000;
  std::vector<uint16_t> rawData;
  std::vector<MacroStep> macroSteps;
  WebhookAction webhook;
  std::string haEntityId;

  bool isMacro() const { return !macroSteps.empty(); }
  bool isWebhook() const { return webhook.isValid(); }
  bool hasSignal() const {
    if (!macroSteps.empty() || webhook.isValid()) {
      return true;
    }
    return protocol == IrProtocol::RAW ? !rawData.empty() : code != 0;
  }
};

enum class DeviceMode {
  IR,
  BLE_KEYBOARD,
  WEBHOOK,
  SETTINGS,
};

struct Device {
  std::string name;
  std::string subtitle;
  uint16_t accentColor = 0;
  DeviceMode mode = DeviceMode::IR;
  uint8_t bleSlot = 0;
  std::string bleName;
  std::string nowPlayingUrl;
  bool haStatePoll = true;
  bool hidden = false;
  std::vector<IrCommand> commands;
  std::vector<IrCommand> hybridIrCommands;
};
