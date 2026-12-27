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
  RAW,
};

struct IrCommand {
  char key = 0;
  std::string label;
  IrProtocol protocol = IrProtocol::NEC;
  uint64_t code = 0;
  uint16_t bits = 32;
  uint16_t rawFreqHz = 38000;
  std::vector<uint16_t> rawData;

  bool hasSignal() const {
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
  std::vector<IrCommand> commands;
  std::vector<IrCommand> hybridIrCommands;
};
