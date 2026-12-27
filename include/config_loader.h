#pragma once

#include <string>
#include <vector>

#include "ir_types.h"

enum class ConfigSource {
  BUILTIN,
  SD_CARD,
  LITTLEFS,
};

struct LoadedConfig {
  std::vector<Device> devices;
  std::string bleDeviceName;
  std::string defaultDevice;
  ConfigSource source = ConfigSource::BUILTIN;
};

struct StartupSelection {
  size_t deviceIndex = 0;
  bool openRemote = false;
};

LoadedConfig loadDeviceConfig();
const char* configSourceLabel(ConfigSource source);

bool parseConfigJsonText(const char* jsonText, LoadedConfig* outConfig);
bool parseFlipperIrText(const char* irText, const char* path, Device* outDevice);
int findDeviceIndexByName(const std::vector<Device>& devices, const std::string& name);
StartupSelection resolveStartupDevice(const std::vector<Device>& devices,
                                      const std::string& nvsLastDevice,
                                      const std::string& jsonDefaultDevice);
