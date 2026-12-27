#pragma once

#include <ArduinoJson.h>
#include <ctype.h>
#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "config_loader.h"
#include "ir_types.h"
#include "wifi_manager.h"

constexpr size_t MAX_CONFIG_FILE_BYTES = 65536;
constexpr size_t REMOTE_API_QUEUE_CAPACITY = 8;
constexpr size_t MAX_BLE_TYPE_TEXT_LEN = 256;
constexpr uint32_t BLE_TYPE_CHAR_INTERVAL_MS = 18;
constexpr uint32_t BLE_TYPE_CLEAR_SETTLE_MS = 60;

namespace web_api_detail {

inline std::string trimAscii(const std::string& input) {
  size_t start = 0;
  while (start < input.size() && isspace(static_cast<unsigned char>(input[start]))) {
    ++start;
  }
  size_t end = input.size();
  while (end > start && isspace(static_cast<unsigned char>(input[end - 1]))) {
    --end;
  }
  return input.substr(start, end - start);
}

inline std::string toLowerAscii(const std::string& input) {
  std::string out = input;
  for (char& ch : out) {
    ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
  }
  return out;
}

inline std::string normalizeLabel(const std::string& input) {
  std::string out;
  out.reserve(input.size());
  for (char ch : input) {
    if (!isspace(static_cast<unsigned char>(ch)) && ch != '_') {
      out.push_back(static_cast<char>(tolower(static_cast<unsigned char>(ch))));
    }
  }
  return out;
}

inline bool endsWithCi(const std::string& text, const char* suffix) {
  std::string lowerText = toLowerAscii(text);
  std::string lowerSuffix = toLowerAscii(suffix);
  if (lowerText.size() < lowerSuffix.size()) {
    return false;
  }
  return lowerText.compare(lowerText.size() - lowerSuffix.size(), lowerSuffix.size(),
                           lowerSuffix) == 0;
}

inline bool equalsCi(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); ++i) {
    if (tolower(static_cast<unsigned char>(a[i])) !=
        tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

inline bool labelMatches(const std::string& candidate, const std::string& query) {
  const std::string candTrim = trimAscii(candidate);
  const std::string queryTrim = trimAscii(query);
  if (equalsCi(candTrim, queryTrim)) {
    return true;
  }
  return normalizeLabel(candTrim) == normalizeLabel(queryTrim);
}

inline const IrCommand* findByKey(const std::vector<IrCommand>& list, char key) {
  for (const auto& cmd : list) {
    if (cmd.key == key) {
      return &cmd;
    }
  }
  return nullptr;
}

inline const IrCommand* findByLabel(const std::vector<IrCommand>& list, const std::string& label) {
  for (const auto& cmd : list) {
    if (labelMatches(cmd.label, label)) {
      return &cmd;
    }
  }
  return nullptr;
}

inline bool canonicalBleNavKey(char key, char* canonicalKeyOut, const char** canonicalLabelOut) {
  char mapped = key;
  const char* label = nullptr;
  switch (key) {
    case ';':
      label = "UP";
      break;
    case '.':
      label = "DOWN";
      break;
    case ',':
      label = "LEFT";
      break;
    case '/':
      label = "RIGHT";
      break;
    case '\n':
      label = "OK";
      break;
    case ' ':
      label = "PLAY/PAUSE";
      break;
    case '\b':
      label = "MENU";
      break;
    case 'h':
    case 'H':
      mapped = 'h';
      label = "HOME";
      break;
    case 'r':
    case 'R':
      mapped = 'r';
      label = "RECENTS";
      break;
    case 'x':
    case 'X':
      mapped = 'x';
      label = "STOP";
      break;
    case 'b':
    case 'B':
      mapped = 'b';
      label = "SCRUB-";
      break;
    case 'f':
    case 'F':
      mapped = 'f';
      label = "SCRUB+";
      break;
    case ']':
      label = "NEXT";
      break;
    case '[':
      label = "PREV";
      break;
    case 's':
    case 'S':
      mapped = 's';
      label = "SEARCH";
      break;
    case '=':
    case '+':
      mapped = '=';
      label = "VOL+";
      break;
    case '-':
    case '_':
      mapped = '-';
      label = "VOL-";
      break;
    case 'm':
    case 'M':
      mapped = 'm';
      label = "MUTE";
      break;
    default:
      return false;
  }
  if (canonicalKeyOut != nullptr) {
    *canonicalKeyOut = mapped;
  }
  if (canonicalLabelOut != nullptr) {
    *canonicalLabelOut = label;
  }
  return true;
}

inline bool resolveBleNavAlias(const std::string& labelSpec, char* keyOut,
                               const char** labelOut) {
  const std::string norm = normalizeLabel(labelSpec);
  if (norm == "up") {
    *keyOut = ';';
    *labelOut = "UP";
    return true;
  }
  if (norm == "down" || norm == "dn") {
    *keyOut = '.';
    *labelOut = "DOWN";
    return true;
  }
  if (norm == "left") {
    *keyOut = ',';
    *labelOut = "LEFT";
    return true;
  }
  if (norm == "right") {
    *keyOut = '/';
    *labelOut = "RIGHT";
    return true;
  }
  if (norm == "ok" || norm == "enter" || norm == "select") {
    *keyOut = '\n';
    *labelOut = "OK";
    return true;
  }
  if (norm == "play" || norm == "pause" || norm == "play/pause" || norm == "playpause") {
    *keyOut = ' ';
    *labelOut = "PLAY/PAUSE";
    return true;
  }
  if (norm == "menu" || norm == "back" || norm == "esc") {
    *keyOut = '\b';
    *labelOut = "MENU";
    return true;
  }
  if (norm == "home") {
    *keyOut = 'h';
    *labelOut = "HOME";
    return true;
  }
  if (norm == "recents" || norm == "appswitcher" || norm == "switcher") {
    *keyOut = 'r';
    *labelOut = "RECENTS";
    return true;
  }
  if (norm == "stop") {
    *keyOut = 'x';
    *labelOut = "STOP";
    return true;
  }
  if (norm == "scrub-" || norm == "rewind" || norm == "rew" || norm == "skipback") {
    *keyOut = 'b';
    *labelOut = "SCRUB-";
    return true;
  }
  if (norm == "scrub+" || norm == "fastforward" || norm == "ffwd" || norm == "fwd" ||
      norm == "skipfwd") {
    *keyOut = 'f';
    *labelOut = "SCRUB+";
    return true;
  }
  if (norm == "next" || norm == "nexttrack") {
    *keyOut = ']';
    *labelOut = "NEXT";
    return true;
  }
  if (norm == "prev" || norm == "prevtrack" || norm == "previoustrack") {
    *keyOut = '[';
    *labelOut = "PREV";
    return true;
  }
  if (norm == "search") {
    *keyOut = 's';
    *labelOut = "SEARCH";
    return true;
  }
  if (norm == "vol+" || norm == "volup" || norm == "volumeup" || norm == "volume+") {
    *keyOut = '=';
    *labelOut = "VOL+";
    return true;
  }
  if (norm == "vol-" || norm == "voldn" || norm == "voldown" || norm == "volumedown" ||
      norm == "volumedn" || norm == "volume-") {
    *keyOut = '-';
    *labelOut = "VOL-";
    return true;
  }
  if (norm == "mute") {
    *keyOut = 'm';
    *labelOut = "MUTE";
    return true;
  }
  return false;
}

inline void setError(std::string* errorOut, const char* message) {
  if (errorOut != nullptr) {
    *errorOut = message;
  }
}

}  // namespace web_api_detail

inline bool normalizeManagedConfigPath(const std::string& rawPath, std::string* outPath) {
  if (outPath == nullptr) {
    return false;
  }
  std::string path = web_api_detail::trimAscii(rawPath);
  if (path.empty() || path.size() > 64) {
    return false;
  }
  for (char ch : path) {
    const unsigned char uc = static_cast<unsigned char>(ch);
    if (uc < 0x20 || uc > 0x7E || ch == '\\') {
      return false;
    }
  }
  if (path.find("..") != std::string::npos) {
    return false;
  }
  if (path[0] != '/') {
    path.insert(path.begin(), '/');
  }

  if (web_api_detail::equalsCi(path, "/cpa-remote.json")) {
    *outPath = "/cpa-remote.json";
    return true;
  }

  static constexpr const char* kPrefix = "/remotes/";
  static constexpr size_t kPrefixLen = 9;
  if (path.size() <= kPrefixLen ||
      !web_api_detail::equalsCi(path.substr(0, kPrefixLen), kPrefix)) {
    return false;
  }

  const std::string base = path.substr(kPrefixLen);
  if (base.empty() || base[0] == '.' || base.find('/') != std::string::npos) {
    return false;
  }
  for (char ch : base) {
    const unsigned char uc = static_cast<unsigned char>(ch);
    if (!isalnum(uc) && ch != '.' && ch != '_' && ch != '-') {
      return false;
    }
  }

  size_t extLen = 0;
  if (web_api_detail::endsWithCi(base, ".ir")) {
    extLen = 3;
  } else if (web_api_detail::endsWithCi(base, ".json")) {
    extLen = 5;
  } else {
    return false;
  }
  if (base.size() <= extLen) {
    return false;
  }

  *outPath = std::string(kPrefix) + base;
  return true;
}

inline bool buildUploadTargetPath(const std::string& rawFilename, std::string* outPath) {
  if (outPath == nullptr) {
    return false;
  }
  std::string name = web_api_detail::trimAscii(rawFilename);
  if (name.find("..") != std::string::npos) {
    return false;
  }
  const size_t slash = name.find_last_of("/\\");
  if (slash != std::string::npos) {
    name = name.substr(slash + 1);
  }
  if (name.empty()) {
    return false;
  }
  if (web_api_detail::equalsCi(name, "cpa-remote.json")) {
    *outPath = "/cpa-remote.json";
    return true;
  }
  return normalizeManagedConfigPath("/remotes/" + name, outPath);
}

inline bool validateConfigFileContent(const std::string& normalizedPath, const std::string& content,
                                      std::string* errorOut = nullptr) {
  if (content.empty()) {
    web_api_detail::setError(errorOut, "File content is empty");
    return false;
  }
  if (content.size() > MAX_CONFIG_FILE_BYTES) {
    web_api_detail::setError(errorOut, "File exceeds 64 KB limit");
    return false;
  }

  if (web_api_detail::endsWithCi(normalizedPath, ".json")) {
    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, content);
    if (err) {
      if (errorOut != nullptr) {
        *errorOut = std::string("Invalid JSON: ") + err.c_str();
      }
      return false;
    }
    if (!doc.is<JsonObject>()) {
      web_api_detail::setError(errorOut, "JSON root must be an object");
      return false;
    }
    return true;
  }

  if (web_api_detail::endsWithCi(normalizedPath, ".ir")) {
    int headerStep = 0;
    size_t pos = 0;
    while (pos < content.size() && headerStep < 2) {
      size_t end = content.find('\n', pos);
      if (end == std::string::npos) {
        end = content.size();
      }
      std::string line = content.substr(pos, end - pos);
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      line = web_api_detail::trimAscii(line);
      pos = end < content.size() ? end + 1 : content.size();
      if (line.empty() || line[0] == '#') {
        continue;
      }
      if (headerStep == 0) {
        if (line != "Filetype: IR signals file" && line != "Filetype: IR library file") {
          web_api_detail::setError(errorOut, "Invalid Flipper .ir Filetype header");
          return false;
        }
        headerStep = 1;
      } else {
        if (line != "Version: 1") {
          web_api_detail::setError(errorOut, "Invalid Flipper .ir Version header");
          return false;
        }
        headerStep = 2;
      }
    }
    if (headerStep != 2) {
      web_api_detail::setError(errorOut, "Missing Flipper .ir header");
      return false;
    }
    return true;
  }

  web_api_detail::setError(errorOut, "Unsupported config file extension");
  return false;
}

inline std::string formatApiKeyName(char key) {
  switch (key) {
    case '\n':
      return "enter";
    case ' ':
      return "space";
    case '\b':
      return "del";
    default:
      if (key >= 0x21 && key <= 0x7E) {
        return std::string(1, key);
      }
      return std::string();
  }
}

inline void populateDevicesJson(JsonDocument& doc, const std::vector<Device>& devices,
                                ConfigSource source, bool bleEnabled, bool bleConnected) {
  doc["config_source"] = configSourceName(source);
  doc["ble_enabled"] = bleEnabled;
  doc["ble_connected"] = bleConnected;

  JsonArray devs = doc["devices"].to<JsonArray>();
  size_t outIndex = 0;
  for (const auto& device : devices) {
    if (device.mode == DeviceMode::SETTINGS) {
      continue;
    }
    JsonObject devObj = devs.add<JsonObject>();
    devObj["index"] = outIndex++;
    devObj["name"] = device.name;
    devObj["subtitle"] = device.subtitle;
    if (device.mode == DeviceMode::BLE_KEYBOARD) {
      devObj["mode"] = "ble";
    } else if (device.mode == DeviceMode::WEBHOOK) {
      devObj["mode"] = "webhook";
    } else {
      devObj["mode"] = "ir";
    }
    if (device.mode == DeviceMode::BLE_KEYBOARD) {
      devObj["ble_enabled"] = bleEnabled;
      devObj["ble_connected"] = bleConnected;
      devObj["ble_slot"] = device.bleSlot;
      if (!device.bleName.empty()) {
        devObj["ble_name"] = device.bleName;
      }
    }

    JsonArray cmds = devObj["commands"].to<JsonArray>();
    if (device.mode == DeviceMode::BLE_KEYBOARD) {
      for (const auto& cmd : device.commands) {
        JsonObject cmdObj = cmds.add<JsonObject>();
        cmdObj["key"] = formatApiKeyName(cmd.key);
        cmdObj["label"] = cmd.label;
        cmdObj["transport"] = "ble";
      }
      for (const auto& cmd : device.hybridIrCommands) {
        JsonObject cmdObj = cmds.add<JsonObject>();
        cmdObj["key"] = formatApiKeyName(cmd.key);
        cmdObj["label"] = cmd.label;
        cmdObj["transport"] = "ir";
        cmdObj["protocol"] = irProtocolName(cmd.protocol);
        cmdObj["has_signal"] = cmd.hasSignal();
      }
      static constexpr char kExtraBleKeys[] = {']', '[', 's', '=', '-', 'm', 'r', 'x', 'b', 'f'};
      static constexpr const char* kExtraBleLabels[] = {
          "NEXT", "PREV", "SEARCH", "VOL+", "VOL-", "MUTE", "RECENTS", "STOP", "SCRUB-", "SCRUB+"};
      for (size_t i = 0; i < sizeof(kExtraBleKeys); ++i) {
        const char k = kExtraBleKeys[i];
        if (web_api_detail::findByKey(device.commands, k) == nullptr &&
            web_api_detail::findByKey(device.hybridIrCommands, k) == nullptr) {
          JsonObject cmdObj = cmds.add<JsonObject>();
          cmdObj["key"] = formatApiKeyName(k);
          cmdObj["label"] = kExtraBleLabels[i];
          cmdObj["transport"] = "ble";
        }
      }
    } else {
      for (const auto& cmd : device.commands) {
        JsonObject cmdObj = cmds.add<JsonObject>();
        cmdObj["key"] = formatApiKeyName(cmd.key);
        cmdObj["label"] = cmd.label;
        if (cmd.isMacro()) {
          cmdObj["transport"] = "macro";
          cmdObj["steps"] = cmd.macroSteps.size();
          cmdObj["has_signal"] = true;
        } else if (cmd.isWebhook()) {
          cmdObj["transport"] = "webhook";
          cmdObj["method"] = cmd.webhook.method;
          if (!cmd.haEntityId.empty()) {
            cmdObj["entity_id"] = cmd.haEntityId;
          }
          cmdObj["has_signal"] = true;
        } else {
          cmdObj["transport"] = "ir";
          cmdObj["protocol"] = irProtocolName(cmd.protocol);
          cmdObj["has_signal"] = cmd.hasSignal();
        }
      }
    }
  }
}

enum class ApiSendResolveStatus {
  OK,
  BAD_REQUEST,
  DEVICE_NOT_FOUND,
  COMMAND_NOT_FOUND,
  BLE_DISABLED,
  BLE_DISCONNECTED,
};

inline int apiResolveHttpStatus(ApiSendResolveStatus status) {
  switch (status) {
    case ApiSendResolveStatus::OK:
      return 200;
    case ApiSendResolveStatus::BAD_REQUEST:
      return 400;
    case ApiSendResolveStatus::DEVICE_NOT_FOUND:
    case ApiSendResolveStatus::COMMAND_NOT_FOUND:
      return 404;
    case ApiSendResolveStatus::BLE_DISABLED:
    case ApiSendResolveStatus::BLE_DISCONNECTED:
      return 503;
  }
  return 400;
}

inline ApiSendResolveStatus resolveRemoteApiCommand(const std::vector<Device>& devices,
                                                    bool bleEnabled, bool bleConnected,
                                                    const std::string& deviceName,
                                                    const std::string& keySpec,
                                                    const std::string& labelSpec,
                                                    RemoteSendRequest* outRequest,
                                                    std::string* errorOut = nullptr,
                                                    bool allowMacros = true) {
  const std::string devTrim = web_api_detail::trimAscii(deviceName);
  const std::string keyTrim = web_api_detail::trimAscii(keySpec);
  const std::string labelTrim = web_api_detail::trimAscii(labelSpec);

  if (devTrim.empty()) {
    web_api_detail::setError(errorOut, "Missing 'device' field");
    return ApiSendResolveStatus::BAD_REQUEST;
  }
  if (keyTrim.empty() && labelTrim.empty()) {
    web_api_detail::setError(errorOut, "Provide 'key' or 'label'");
    return ApiSendResolveStatus::BAD_REQUEST;
  }

  const int deviceIdx = findDeviceIndexByName(devices, devTrim);
  if (deviceIdx < 0) {
    web_api_detail::setError(errorOut, "Device not found");
    return ApiSendResolveStatus::DEVICE_NOT_FOUND;
  }

  char targetKey = 0;
  if (!keyTrim.empty()) {
    targetKey = parseKeySpec(keyTrim.c_str());
    if (targetKey == 0) {
      web_api_detail::setError(errorOut, "Invalid 'key' value");
      return ApiSendResolveStatus::BAD_REQUEST;
    }
  }

  const Device& device = devices[static_cast<size_t>(deviceIdx)];

  if (device.mode == DeviceMode::IR || device.mode == DeviceMode::WEBHOOK) {
    const IrCommand* cmd = targetKey != 0 ? web_api_detail::findByKey(device.commands, targetKey)
                                          : web_api_detail::findByLabel(device.commands, labelTrim);
    if (cmd == nullptr) {
      web_api_detail::setError(errorOut, "Command not found");
      return ApiSendResolveStatus::COMMAND_NOT_FOUND;
    }
    if (cmd->isMacro()) {
      if (!allowMacros) {
        web_api_detail::setError(errorOut, "Nested macro not allowed");
        return ApiSendResolveStatus::BAD_REQUEST;
      }
      if (outRequest != nullptr) {
        outRequest->transport = ApiCommandTransport::MACRO;
        outRequest->deviceName = device.name;
        outRequest->label = cmd->label;
        outRequest->key = cmd->key;
        outRequest->irCommand = *cmd;
      }
      return ApiSendResolveStatus::OK;
    }
    if (cmd->isWebhook()) {
      if (outRequest != nullptr) {
        outRequest->transport = ApiCommandTransport::WEBHOOK;
        outRequest->deviceName = device.name;
        outRequest->label = cmd->label;
        outRequest->key = cmd->key;
        outRequest->irCommand = *cmd;
      }
      return ApiSendResolveStatus::OK;
    }
    if (!cmd->hasSignal()) {
      web_api_detail::setError(errorOut, "Command has no IR signal");
      return ApiSendResolveStatus::BAD_REQUEST;
    }
    if (outRequest != nullptr) {
      outRequest->transport = ApiCommandTransport::IR;
      outRequest->deviceName = device.name;
      outRequest->label = cmd->label;
      outRequest->key = cmd->key;
      outRequest->irCommand = *cmd;
    }
    return ApiSendResolveStatus::OK;
  }

  if (device.mode == DeviceMode::BLE_KEYBOARD) {
    const IrCommand* hybridCmd = nullptr;
    if (targetKey != 0) {
      char normKey = targetKey;
      if (targetKey == '+') {
        normKey = '=';
      } else if (targetKey == '_') {
        normKey = '-';
      } else if (isupper(static_cast<unsigned char>(targetKey))) {
        normKey = static_cast<char>(tolower(static_cast<unsigned char>(targetKey)));
      }
      hybridCmd = web_api_detail::findByKey(device.hybridIrCommands, normKey);
    } else {
      hybridCmd = web_api_detail::findByLabel(device.hybridIrCommands, labelTrim);
    }

    if (hybridCmd != nullptr) {
      if (!hybridCmd->hasSignal()) {
        web_api_detail::setError(errorOut, "Command has no IR signal");
        return ApiSendResolveStatus::BAD_REQUEST;
      }
      if (outRequest != nullptr) {
        outRequest->transport = ApiCommandTransport::IR;
        outRequest->deviceName = device.name;
        outRequest->label = hybridCmd->label;
        outRequest->key = hybridCmd->key;
        outRequest->irCommand = *hybridCmd;
      }
      return ApiSendResolveStatus::OK;
    }

    char bleKey = 0;
    const char* fallbackLabel = "";
    std::string resolvedLabel;
    bool matchedBle = false;

    if (targetKey != 0) {
      if (web_api_detail::canonicalBleNavKey(targetKey, &bleKey, &fallbackLabel)) {
        matchedBle = true;
        const IrCommand* hint = web_api_detail::findByKey(device.commands, bleKey);
        resolvedLabel = hint != nullptr ? hint->label : std::string(fallbackLabel);
      }
    } else {
      const IrCommand* hint = web_api_detail::findByLabel(device.commands, labelTrim);
      if (hint != nullptr &&
          web_api_detail::canonicalBleNavKey(hint->key, &bleKey, &fallbackLabel)) {
        matchedBle = true;
        resolvedLabel = hint->label;
      } else if (web_api_detail::resolveBleNavAlias(labelTrim, &bleKey, &fallbackLabel)) {
        matchedBle = true;
        resolvedLabel = fallbackLabel;
      }
    }

    if (!matchedBle) {
      web_api_detail::setError(errorOut, "Command not found");
      return ApiSendResolveStatus::COMMAND_NOT_FOUND;
    }
    if (!bleEnabled) {
      web_api_detail::setError(errorOut, "BLE radio is disabled");
      return ApiSendResolveStatus::BLE_DISABLED;
    }
    if (!bleConnected) {
      web_api_detail::setError(errorOut, "BLE not connected");
      return ApiSendResolveStatus::BLE_DISCONNECTED;
    }
    if (outRequest != nullptr) {
      outRequest->transport = ApiCommandTransport::BLE_NAV;
      outRequest->deviceName = device.name;
      outRequest->label = resolvedLabel;
      outRequest->key = bleKey;
      outRequest->irCommand = IrCommand{};
    }
    return ApiSendResolveStatus::OK;
  }

  web_api_detail::setError(errorOut, "Device not found");
  return ApiSendResolveStatus::DEVICE_NOT_FOUND;
}

class RemoteSendQueue {
 public:
  bool push(const RemoteSendRequest& req) {
    if (count_ >= REMOTE_API_QUEUE_CAPACITY) {
      return false;
    }
    items_[tail_] = req;
    tail_ = (tail_ + 1) % REMOTE_API_QUEUE_CAPACITY;
    ++count_;
    return true;
  }

  bool pop(RemoteSendRequest* out) {
    if (count_ == 0) {
      return false;
    }
    if (out != nullptr) {
      *out = items_[head_];
    }
    items_[head_] = RemoteSendRequest{};
    head_ = (head_ + 1) % REMOTE_API_QUEUE_CAPACITY;
    --count_;
    return true;
  }

  void clear() {
    for (size_t i = 0; i < REMOTE_API_QUEUE_CAPACITY; ++i) {
      items_[i] = RemoteSendRequest{};
    }
    head_ = 0;
    tail_ = 0;
    count_ = 0;
  }

  size_t size() const { return count_; }
  bool empty() const { return count_ == 0; }
  bool full() const { return count_ >= REMOTE_API_QUEUE_CAPACITY; }

 private:
  RemoteSendRequest items_[REMOTE_API_QUEUE_CAPACITY];
  size_t head_ = 0;
  size_t tail_ = 0;
  size_t count_ = 0;
};

inline bool validateBleTypeText(const std::string& text, std::string* errorOut = nullptr) {
  if (text.size() > MAX_BLE_TYPE_TEXT_LEN) {
    web_api_detail::setError(errorOut, "Text exceeds 256 character limit");
    return false;
  }
  for (char ch : text) {
    const unsigned char uc = static_cast<unsigned char>(ch);
    if (uc < 0x20 || uc > 0x7E) {
      web_api_detail::setError(errorOut, "Text must be printable ASCII");
      return false;
    }
  }
  return true;
}

inline ApiSendResolveStatus resolveBleTypeApiRequest(bool bleEnabled, bool bleConnected,
                                                     const std::string& text, bool clearBeforeType,
                                                     bool submitAfterType,
                                                     RemoteSendRequest* outRequest,
                                                     std::string* errorOut = nullptr) {
  if (text.empty() && !clearBeforeType && !submitAfterType) {
    web_api_detail::setError(errorOut, "Provide 'text', 'clear', or 'submit'");
    return ApiSendResolveStatus::BAD_REQUEST;
  }
  if (!validateBleTypeText(text, errorOut)) {
    return ApiSendResolveStatus::BAD_REQUEST;
  }
  if (!bleEnabled) {
    web_api_detail::setError(errorOut, "BLE radio is disabled");
    return ApiSendResolveStatus::BLE_DISABLED;
  }
  if (!bleConnected) {
    web_api_detail::setError(errorOut, "BLE not connected");
    return ApiSendResolveStatus::BLE_DISCONNECTED;
  }
  if (outRequest != nullptr) {
    *outRequest = RemoteSendRequest{};
    outRequest->transport = ApiCommandTransport::BLE_TYPE_TEXT;
    outRequest->label = "TYPE";
    outRequest->text = text;
    outRequest->clearBeforeType = clearBeforeType;
    outRequest->submitAfterType = submitAfterType;
  }
  return ApiSendResolveStatus::OK;
}

enum class BleTextTickAction {
  IDLE,
  WAITING,
  CLEAR_FIELD,
  SEND_CHAR,
  SUBMIT_ENTER,
  COMPLETED,
};

class BleTextTyper {
 public:
  void start(const std::string& text, bool clearFirst, bool submitAfter, uint32_t nowMs) {
    abort();
    if (text.empty() && !clearFirst && !submitAfter) {
      return;
    }
    text_ = text.size() > MAX_BLE_TYPE_TEXT_LEN ? text.substr(0, MAX_BLE_TYPE_TEXT_LEN) : text;
    pendingClear_ = clearFirst;
    pendingSubmit_ = submitAfter;
    index_ = 0;
    nextActionAtMs_ = nowMs;
    active_ = true;
  }

  void abort() {
    active_ = false;
    pendingClear_ = false;
    pendingSubmit_ = false;
    text_.clear();
    index_ = 0;
    nextActionAtMs_ = 0;
  }

  bool isActive() const { return active_; }
  size_t sentCount() const { return index_; }
  size_t totalCount() const { return text_.size(); }

  BleTextTickAction tick(uint32_t nowMs, char* charOut) {
    if (!active_) {
      return BleTextTickAction::IDLE;
    }
    if (static_cast<int32_t>(nowMs - nextActionAtMs_) < 0) {
      return BleTextTickAction::WAITING;
    }
    if (pendingClear_) {
      pendingClear_ = false;
      nextActionAtMs_ = nowMs + BLE_TYPE_CLEAR_SETTLE_MS;
      return BleTextTickAction::CLEAR_FIELD;
    }
    if (index_ < text_.size()) {
      if (charOut != nullptr) {
        *charOut = text_[index_];
      }
      ++index_;
      nextActionAtMs_ = nowMs + BLE_TYPE_CHAR_INTERVAL_MS;
      return BleTextTickAction::SEND_CHAR;
    }
    if (pendingSubmit_) {
      pendingSubmit_ = false;
      nextActionAtMs_ = nowMs + BLE_TYPE_CHAR_INTERVAL_MS;
      return BleTextTickAction::SUBMIT_ENTER;
    }
    active_ = false;
    return BleTextTickAction::COMPLETED;
  }

 private:
  bool active_ = false;
  bool pendingClear_ = false;
  bool pendingSubmit_ = false;
  std::string text_;
  size_t index_ = 0;
  uint32_t nextActionAtMs_ = 0;
};
