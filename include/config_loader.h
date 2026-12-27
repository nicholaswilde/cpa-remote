#pragma once

#include <string>
#include <vector>

#include "ha_utils.h"
#include "ir_types.h"

enum class ConfigSource {
  BUILTIN,
  SD_CARD,
  LITTLEFS,
};

enum class ConfigStorageTarget {
  NONE,
  SD_CARD,
  LITTLEFS,
};

struct ConfigFileEntry {
  std::string path;
  size_t size = 0;
};

struct ConfigFileList {
  ConfigStorageTarget storage = ConfigStorageTarget::NONE;
  std::vector<ConfigFileEntry> files;
};

struct LoadedConfig {
  std::vector<Device> devices;
  std::string bleDeviceName;
  std::string defaultDevice;
  std::string nowPlayingUrl;
  std::string sttUrl;
  std::string sttAuth;
  std::string sttModel;
  bool sttSubmit = false;
  std::string haUrl;
  std::string haToken;
  bool haStatePoll = true;
  ConfigSource source = ConfigSource::BUILTIN;
};

struct StartupSelection {
  size_t deviceIndex = 0;
  bool openRemote = false;
};

LoadedConfig loadDeviceConfig(const HaCredentials& fallbackHa = HaCredentials{});
const char* configSourceLabel(ConfigSource source);
const char* configSourceName(ConfigSource source);
const char* configStorageName(ConfigStorageTarget target);
const char* irProtocolName(IrProtocol protocol);
char parseKeySpec(const char* text);

ConfigFileList listConfigFiles();
bool readConfigFile(const std::string& path, std::string* contentOut,
                    ConfigStorageTarget* storageOut = nullptr);
bool writeConfigFile(const std::string& path, const std::string& content,
                     ConfigStorageTarget* storageOut = nullptr,
                     std::string* errorOut = nullptr);
bool deleteConfigFile(const std::string& path, ConfigStorageTarget* storageOut = nullptr,
                      std::string* errorOut = nullptr);

bool parseConfigJsonText(const char* jsonText, LoadedConfig* outConfig,
                         const HaCredentials& fallbackHa = HaCredentials{});
bool parseFlipperIrText(const char* irText, const char* path, Device* outDevice);
int findDeviceIndexByName(const std::vector<Device>& devices, const std::string& name);
StartupSelection resolveStartupDevice(const std::vector<Device>& devices,
                                      const std::string& nvsLastDevice,
                                      const std::string& jsonDefaultDevice);
