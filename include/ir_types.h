#pragma once

#include <stddef.h>
#include <stdint.h>

enum class IrProtocol {
  NEC,
  SAMSUNG,
  SONY,
  LG,
  RAW,
};

struct IrCommand {
  char key;
  const char* label;
  IrProtocol protocol;
  uint32_t code;
  uint16_t bits;
};

enum class DeviceMode {
  IR,
  BLE_KEYBOARD,
};

struct Device {
  const char* name;
  const char* subtitle;
  uint16_t accentColor;
  const IrCommand* commands;
  size_t commandCount;
  DeviceMode mode;
};
