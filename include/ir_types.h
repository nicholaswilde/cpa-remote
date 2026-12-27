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

struct MacroStep {
  std::string device;
  char key = 0;
  std::string label;
  uint32_t delayMs = 0;
  uint32_t holdMs = 0;
  std::string text;
  bool clearBeforeType = false;
  bool submitAfterType = false;

  bool hasTextAction() const { return !text.empty() || clearBeforeType || submitAfterType; }
  bool hasAction() const { return key != 0 || !label.empty() || hasTextAction(); }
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

  bool isMacro() const { return !macroSteps.empty(); }
  bool hasSignal() const {
    if (!macroSteps.empty()) {
      return true;
    }
    return protocol == IrProtocol::RAW ? !rawData.empty() : code != 0;
  }
};

enum class DeviceMode {
  IR,
  BLE_KEYBOARD,
  SETTINGS,
};

struct Device {
  std::string name;
  std::string subtitle;
  uint16_t accentColor = 0;
  DeviceMode mode = DeviceMode::IR;
  uint8_t bleSlot = 0;
  std::string bleName;
  std::vector<IrCommand> commands;
  std::vector<IrCommand> hybridIrCommands;
};
