#include "config_loader.h"

#include <ArduinoJson.h>
#ifdef ARDUINO
#include <FS.h>
#include <LittleFS.h>
#include <SD.h>
#include <SPI.h>
#endif
#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "ble_profile_utils.h"
#include "config.h"
#include "devices.h"
#include "ha_utils.h"
#include "macro_runner.h"
#include "voice_stt_utils.h"
#include "web_api_utils.h"
#include "webhook_utils.h"

namespace {

constexpr size_t MAX_REMOTE_FILES = 32;
constexpr size_t MAX_IR_COMMANDS = 32;
constexpr size_t MAX_RAW_TIMINGS = 512;

struct PendingHybridRef {
  size_t deviceIndex = 0;
  std::string targetName;
};

struct HaDeviceDefaults {
  std::string domain;
  std::string service;
};

HaCredentials normalizeHaCredentials(const HaCredentials& raw) {
  HaCredentials out;
  if (!raw.url.empty()) {
    normalizeHaBaseUrl(raw.url, &out.url);
  }
  if (!raw.token.empty()) {
    sanitizeHaToken(raw.token, &out.token);
  }
  return out;
}

struct ColorToken {
  const char* name;
  uint16_t color;
};

constexpr ColorToken kAccentPalette[] = {
    {"blue", Catppuccin::Mocha::blue},
    {"teal", Catppuccin::Mocha::teal},
    {"mauve", Catppuccin::Mocha::mauve},
    {"green", Catppuccin::Mocha::green},
    {"peach", Catppuccin::Mocha::peach},
    {"pink", Catppuccin::Mocha::pink},
    {"red", Catppuccin::Mocha::red},
    {"yellow", Catppuccin::Mocha::yellow},
    {"lavender", Catppuccin::Mocha::lavender},
    {"sapphire", Catppuccin::Mocha::sapphire},
    {"sky", Catppuccin::Mocha::sky},
    {"flamingo", Catppuccin::Mocha::flamingo},
    {"rosewater", Catppuccin::Mocha::rosewater},
    {"maroon", Catppuccin::Mocha::maroon},
};

std::string trimCopy(const std::string& input) {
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

std::string toLowerCopy(const std::string& input) {
  std::string out = input;
  for (char& ch : out) {
    ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
  }
  return out;
}

std::string normalizeName(const std::string& input) {
  std::string out;
  out.reserve(input.size());
  for (char ch : input) {
    if (!isspace(static_cast<unsigned char>(ch)) && ch != '_' && ch != '-') {
      out.push_back(static_cast<char>(tolower(static_cast<unsigned char>(ch))));
    } else if (ch == '-') {
      out.push_back('-');
    }
  }
  return out;
}

#ifdef ARDUINO
bool endsWithIgnoreCase(const std::string& text, const char* suffix) {
  const size_t suffixLen = strlen(suffix);
  if (text.size() < suffixLen) {
    return false;
  }
  const size_t offset = text.size() - suffixLen;
  for (size_t i = 0; i < suffixLen; ++i) {
    if (tolower(static_cast<unsigned char>(text[offset + i])) !=
        tolower(static_cast<unsigned char>(suffix[i]))) {
      return false;
    }
  }
  return true;
}
#endif

std::string stemFromPath(const std::string& path) {
  const size_t slash = path.find_last_of('/');
  std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
  const size_t dot = name.find_last_of('.');
  if (dot != std::string::npos && dot > 0) {
    name = name.substr(0, dot);
  }
  for (char& ch : name) {
    if (ch == '_' || ch == '-') {
      ch = ' ';
    }
  }
  return name.empty() ? std::string("IR Remote") : name;
}

bool parseUint64(const char* text, uint64_t* out) {
  if (text == nullptr || out == nullptr || text[0] == '\0' || text[0] == '-') {
    return false;
  }
  char* endPtr = nullptr;
  const unsigned long long val = strtoull(text, &endPtr, 0);
  if (endPtr == text) {
    return false;
  }
  while (*endPtr != '\0' && isspace(static_cast<unsigned char>(*endPtr))) {
    ++endPtr;
  }
  if (*endPtr != '\0') {
    return false;
  }
  *out = static_cast<uint64_t>(val);
  return true;
}

bool parseUint64Variant(JsonVariantConst value, uint64_t* out) {
  if (value.is<uint64_t>()) {
    *out = value.as<uint64_t>();
    return true;
  }
  if (value.is<int64_t>()) {
    const int64_t signedVal = value.as<int64_t>();
    if (signedVal < 0) {
      return false;
    }
    *out = static_cast<uint64_t>(signedVal);
    return true;
  }
  if (value.is<const char*>()) {
    return parseUint64(value.as<const char*>(), out);
  }
  return false;
}

bool parseProtocol(const char* text, IrProtocol* out) {
  if (text == nullptr || out == nullptr) {
    return false;
  }
  const std::string lower = toLowerCopy(trimCopy(text));
  if (lower == "nec" || lower == "necext") {
    *out = IrProtocol::NEC;
    return true;
  }
  if (lower == "samsung" || lower == "samsung32") {
    *out = IrProtocol::SAMSUNG;
    return true;
  }
  if (lower == "sony" || lower == "sirc" || lower == "sirc15" || lower == "sirc20") {
    *out = IrProtocol::SONY;
    return true;
  }
  if (lower == "lg") {
    *out = IrProtocol::LG;
    return true;
  }
  if (lower == "rc5" || lower == "rc5x") {
    *out = IrProtocol::RC5;
    return true;
  }
  if (lower == "rc6") {
    *out = IrProtocol::RC6;
    return true;
  }
  if (lower == "panasonic" || lower == "kaseikyo") {
    *out = IrProtocol::PANASONIC;
    return true;
  }
  if (lower == "jvc") {
    *out = IrProtocol::JVC;
    return true;
  }
  if (lower == "denon") {
    *out = IrProtocol::DENON;
    return true;
  }
  if (lower == "sharp") {
    *out = IrProtocol::SHARP;
    return true;
  }
  if (lower == "raw") {
    *out = IrProtocol::RAW;
    return true;
  }
  return false;
}

uint16_t defaultBitsForProtocol(IrProtocol proto) {
  switch (proto) {
    case IrProtocol::SONY:
      return 12;
    case IrProtocol::RC5:
      return 12;
    case IrProtocol::RC6:
      return 20;
    case IrProtocol::LG:
      return 28;
    case IrProtocol::PANASONIC:
      return 48;
    case IrProtocol::JVC:
      return 16;
    case IrProtocol::DENON:
      return 15;
    case IrProtocol::SHARP:
      return 15;
    default:
      return 32;
  }
}

uint16_t parseAccentColor(const char* name, uint16_t fallback) {
  if (name == nullptr) {
    return fallback;
  }
  const std::string lower = toLowerCopy(trimCopy(name));
  for (const auto& entry : kAccentPalette) {
    if (lower == entry.name) {
      return entry.color;
    }
  }
  return fallback;
}

uint8_t revByte(uint8_t value) {
  uint8_t out = 0;
  for (int i = 0; i < 8; ++i) {
    out = static_cast<uint8_t>((out << 1) | (value & 1U));
    value >>= 1;
  }
  return out;
}

uint64_t revBits(uint64_t value, uint16_t nbits) {
  uint64_t out = 0;
  for (uint16_t i = 0; i < nbits; ++i) {
    out = (out << 1) | (value & 1ULL);
    value >>= 1;
  }
  return out;
}

bool parseFlipperBytes(const std::string& text, uint8_t bytes[4]) {
  const char* ptr = text.c_str();
  for (int i = 0; i < 4; ++i) {
    while (*ptr != '\0' && isspace(static_cast<unsigned char>(*ptr))) {
      ++ptr;
    }
    if (*ptr == '\0') {
      return false;
    }
    char* endPtr = nullptr;
    const unsigned long val = strtoul(ptr, &endPtr, 16);
    if (endPtr == ptr || val > 0xFFUL) {
      return false;
    }
    bytes[i] = static_cast<uint8_t>(val);
    ptr = endPtr;
  }
  return true;
}

bool convertFlipperParsed(const std::string& protocolName, const uint8_t addr[4],
                          const uint8_t cmd[4], IrCommand* out) {
  if (out == nullptr) {
    return false;
  }
  const std::string lower = toLowerCopy(trimCopy(protocolName));
  if (lower == "nec") {
    const uint8_t ra = revByte(addr[0]);
    const uint8_t rc = revByte(cmd[0]);
    out->protocol = IrProtocol::NEC;
    out->bits = 32;
    out->code = (static_cast<uint64_t>(ra) << 24) |
                (static_cast<uint64_t>(static_cast<uint8_t>(~ra)) << 16) |
                (static_cast<uint64_t>(rc) << 8) | static_cast<uint8_t>(~rc);
    return true;
  }
  if (lower == "necext") {
    const uint8_t ra0 = revByte(addr[0]);
    const uint8_t ra1 = revByte(addr[1]);
    const uint8_t rc0 = revByte(cmd[0]);
    const uint8_t rc1 = cmd[1] != 0 ? revByte(cmd[1]) : static_cast<uint8_t>(~rc0);
    out->protocol = IrProtocol::NEC;
    out->bits = 32;
    out->code = (static_cast<uint64_t>(ra0) << 24) | (static_cast<uint64_t>(ra1) << 16) |
                (static_cast<uint64_t>(rc0) << 8) | rc1;
    return true;
  }
  if (lower == "samsung32") {
    const uint8_t rc = revByte(addr[0]);
    const uint8_t rk = revByte(cmd[0]);
    out->protocol = IrProtocol::SAMSUNG;
    out->bits = 32;
    out->code = (static_cast<uint64_t>(rc) << 24) | (static_cast<uint64_t>(rc) << 16) |
                (static_cast<uint64_t>(rk) << 8) | static_cast<uint8_t>(~rk);
    return true;
  }
  if (lower == "sirc") {
    const uint64_t raw = ((static_cast<uint64_t>(addr[0]) & 0x1FULL) << 7) | (cmd[0] & 0x7FU);
    out->protocol = IrProtocol::SONY;
    out->bits = 12;
    out->code = revBits(raw, 12);
    return true;
  }
  if (lower == "sirc15") {
    const uint64_t raw = ((static_cast<uint64_t>(addr[0]) & 0xFFULL) << 7) | (cmd[0] & 0x7FU);
    out->protocol = IrProtocol::SONY;
    out->bits = 15;
    out->code = revBits(raw, 15);
    return true;
  }
  if (lower == "sirc20") {
    const uint16_t addr20 = static_cast<uint16_t>(addr[0] | (addr[1] << 8));
    const uint16_t ext = (addr20 >> 5) & 0xFFU;
    const uint64_t raw =
        (((static_cast<uint64_t>(ext) << 5) | (addr20 & 0x1FU)) << 7) | (cmd[0] & 0x7FU);
    out->protocol = IrProtocol::SONY;
    out->bits = 20;
    out->code = revBits(raw, 20);
    return true;
  }
  if (lower == "rc5") {
    out->protocol = IrProtocol::RC5;
    out->bits = 12;
    out->code = ((static_cast<uint64_t>(addr[0]) & 0x1FULL) << 6) | (cmd[0] & 0x3FU);
    return true;
  }
  if (lower == "rc5x") {
    const uint64_t s2 = (cmd[0] >> 6) & 1U;
    out->protocol = IrProtocol::RC5;
    out->bits = 13;
    out->code = (s2 << 12) | ((static_cast<uint64_t>(addr[0]) & 0x1FULL) << 6) | (cmd[0] & 0x3FU);
    return true;
  }
  if (lower == "rc6") {
    out->protocol = IrProtocol::RC6;
    out->bits = 20;
    out->code = ((static_cast<uint64_t>(addr[0]) & 0xFFULL) << 8) | cmd[0];
    return true;
  }
  if (lower == "kaseikyo" || lower == "panasonic") {
    const uint32_t address = static_cast<uint32_t>(addr[0]) |
                             (static_cast<uint32_t>(addr[1]) << 8) |
                             (static_cast<uint32_t>(addr[2]) << 16) |
                             (static_cast<uint32_t>(addr[3]) << 24);
    const uint16_t command = static_cast<uint16_t>(cmd[0] | (cmd[1] << 8));
    const uint8_t id = static_cast<uint8_t>((address >> 24) & 0x03U);
    const uint16_t vendorId = static_cast<uint16_t>((address >> 8) & 0xFFFFU);
    const uint8_t genre1 = static_cast<uint8_t>((address >> 4) & 0x0FU);
    const uint8_t genre2 = static_cast<uint8_t>(address & 0x0FU);
    uint8_t d[6];
    d[0] = static_cast<uint8_t>(vendorId & 0xFFU);
    d[1] = static_cast<uint8_t>(vendorId >> 8);
    uint8_t vp = static_cast<uint8_t>(d[0] ^ d[1]);
    vp = static_cast<uint8_t>((vp & 0x0FU) ^ (vp >> 4));
    d[2] = static_cast<uint8_t>((vp & 0x0FU) | (genre1 << 4));
    d[3] = static_cast<uint8_t>((genre2 & 0x0FU) | ((command & 0x0FU) << 4));
    d[4] = static_cast<uint8_t>((id << 6) | ((command >> 4) & 0x3FU));
    d[5] = static_cast<uint8_t>(d[2] ^ d[3] ^ d[4]);
    uint64_t code = 0;
    for (int i = 0; i < 6; ++i) {
      code = (code << 8) | revByte(d[i]);
    }
    out->protocol = IrProtocol::PANASONIC;
    out->bits = 48;
    out->code = code;
    return true;
  }
  if (lower == "lg") {
    const uint16_t cmd16 = static_cast<uint16_t>(cmd[0] | (cmd[1] << 8));
    const uint8_t checksum = static_cast<uint8_t>((((cmd16 >> 12) & 0x0FU) +
                                                   ((cmd16 >> 8) & 0x0FU) +
                                                   ((cmd16 >> 4) & 0x0FU) + (cmd16 & 0x0FU)) &
                                                  0x0FU);
    out->protocol = IrProtocol::LG;
    out->bits = 28;
    out->code = (static_cast<uint64_t>(addr[0]) << 20) |
                (static_cast<uint64_t>(cmd16) << 4) | checksum;
    return true;
  }
  if (lower == "jvc") {
    out->protocol = IrProtocol::JVC;
    out->bits = 16;
    out->code = (static_cast<uint64_t>(revByte(addr[0])) << 8) | revByte(cmd[0]);
    return true;
  }
  if (lower == "denon") {
    out->protocol = IrProtocol::DENON;
    out->bits = 15;
    out->code = (revBits(addr[0] & 0x1FU, 5) << 10) |
                (static_cast<uint64_t>(revByte(cmd[0])) << 2);
    return true;
  }
  if (lower == "sharp") {
    out->protocol = IrProtocol::SHARP;
    out->bits = 15;
    out->code = (revBits(addr[0] & 0x1FU, 5) << 10) |
                (static_cast<uint64_t>(revByte(cmd[0])) << 2) | 0x02ULL;
    return true;
  }
  return false;
}

char preferredAutoKey(const std::string& name) {
  const std::string raw = toLowerCopy(trimCopy(name));
  const std::string clean = normalizeName(name);
  if (clean == "power" || clean == "pwr" || clean == "onoff") {
    return 'p';
  }
  if (raw == "vol+" || clean == "volup" || clean == "volumeup" || clean == "volume+" ||
      clean == "vol+") {
    return '=';
  }
  if (raw == "vol-" || clean == "voldn" || clean == "voldown" || clean == "volumedown" ||
      clean == "volumedn" || clean == "volume-" || clean == "vol-") {
    return '-';
  }
  if (clean == "mute") {
    return 'm';
  }
  if (clean == "up" || clean == "navup") {
    return ';';
  }
  if (clean == "down" || clean == "dn" || clean == "navdown") {
    return '.';
  }
  if (clean == "left" || clean == "navleft") {
    return ',';
  }
  if (clean == "right" || clean == "navright") {
    return '/';
  }
  if (clean == "ok" || clean == "enter" || clean == "select") {
    return '\n';
  }
  if (clean == "play" || clean == "pause" || clean == "playpause") {
    return ' ';
  }
  if (clean == "menu" || clean == "back" || clean == "return" || clean == "exit") {
    return '\b';
  }
  if (clean == "home") {
    return 'h';
  }
  if (clean == "input" || clean == "source" || clean == "hdmi" || clean == "av") {
    return 'i';
  }
  if (raw == "ch+" || clean == "chup" || clean == "chnext" || clean == "channelup" ||
      clean == "ch+") {
    return ']';
  }
  if (raw == "ch-" || clean == "chdown" || clean == "chdn" || clean == "chprev" ||
      clean == "channeldown" || clean == "ch-") {
    return '[';
  }
  if (clean.size() == 1 && clean[0] >= '0' && clean[0] <= '9') {
    return clean[0];
  }
  return 0;
}

char assignKey(const std::string& name, bool used[128]) {
  static constexpr const char kFallbackKeys[] = "1234567890qwertyuoasdfgjklzxcvbn";
  const char preferred = preferredAutoKey(name);
  if (preferred > 0 && static_cast<unsigned char>(preferred) < 128 &&
      !used[static_cast<unsigned char>(preferred)]) {
    used[static_cast<unsigned char>(preferred)] = true;
    return preferred;
  }
  for (size_t i = 0; kFallbackKeys[i] != '\0'; ++i) {
    const unsigned char idx = static_cast<unsigned char>(kFallbackKeys[i]);
    if (!used[idx]) {
      used[idx] = true;
      return kFallbackKeys[i];
    }
  }
  return 0;
}

bool parseWebhookObject(JsonObjectConst obj, WebhookAction* out) {
  if (out == nullptr) {
    return false;
  }
  const char* urlStr = obj["url"].as<const char*>();
  if (urlStr == nullptr || urlStr[0] == '\0') {
    return false;
  }
  if (!parseHttpUrl(urlStr, nullptr)) {
    return false;
  }

  WebhookAction action;
  action.url = trimCopy(urlStr);

  const char* methodStr = obj["method"].as<const char*>();
  if (methodStr != nullptr && methodStr[0] != '\0') {
    if (!normalizeHttpMethod(methodStr, &action.method)) {
      return false;
    }
  } else {
    action.method = "POST";
  }

  const char* contentTypeStr = obj["content_type"].as<const char*>();
  if (contentTypeStr != nullptr && contentTypeStr[0] != '\0') {
    const std::string ct = trimCopy(contentTypeStr);
    if (!webhook_detail::hasControlChars(ct)) {
      action.contentType = ct;
    }
  }

  JsonVariantConst bodyVar = obj["body"];
  if (!bodyVar.isNull()) {
    std::string bodyStr;
    if (bodyVar.is<const char*>()) {
      bodyStr = bodyVar.as<const char*>();
    } else if (bodyVar.is<JsonObjectConst>() || bodyVar.is<JsonArrayConst>()) {
      serializeJson(bodyVar, bodyStr);
    }
    if (bodyStr.size() > MAX_WEBHOOK_BODY_LEN) {
      return false;
    }
    action.body = std::move(bodyStr);
  }

  JsonObjectConst headersObj = obj["headers"].as<JsonObjectConst>();
  if (!headersObj.isNull()) {
    for (JsonPairConst kv : headersObj) {
      if (action.headers.size() >= MAX_WEBHOOK_HEADERS) {
        break;
      }
      const char* valStr = kv.value().as<const char*>();
      if (valStr == nullptr) {
        continue;
      }
      const std::string name = trimCopy(kv.key().c_str());
      const std::string value = trimCopy(valStr);
      if (isValidHeaderToken(name, value)) {
        WebhookHeader hdr;
        hdr.name = name;
        hdr.value = value;
        action.headers.push_back(std::move(hdr));
      }
    }
  }

  *out = std::move(action);
  return true;
}

bool parseHaShorthandObject(JsonObjectConst obj, const HaCredentials& haCreds,
                            const HaDeviceDefaults& devDefaults, WebhookAction* outWebhook,
                            std::string* outEntityId) {
  if (outWebhook == nullptr) {
    return false;
  }
  const char* domainRaw = obj["domain"].as<const char*>();
  const char* serviceRaw = obj["service"].as<const char*>();
  const char* entityRaw = obj["entity_id"].as<const char*>();

  const bool hasDomain = domainRaw != nullptr && domainRaw[0] != '\0';
  const bool hasService = serviceRaw != nullptr && serviceRaw[0] != '\0';
  const bool hasEntity = entityRaw != nullptr && entityRaw[0] != '\0';
  if (!hasDomain && !hasService && !hasEntity) {
    return false;
  }

  std::string entityId;
  if (hasEntity) {
    if (!normalizeHaEntityId(entityRaw, &entityId)) {
      return false;
    }
  }

  std::string domain;
  if (hasDomain) {
    if (!isValidHaIdentifier(domainRaw, &domain)) {
      return false;
    }
  } else if (!devDefaults.domain.empty()) {
    domain = devDefaults.domain;
  } else if (!entityId.empty()) {
    domain = extractHaDomainFromEntityId(entityId);
  }

  std::string service;
  if (hasService) {
    if (!isValidHaIdentifier(serviceRaw, &service)) {
      return false;
    }
  } else if (!devDefaults.service.empty()) {
    service = devDefaults.service;
  }

  if (domain.empty() || service.empty()) {
    return false;
  }

  JsonObjectConst serviceData = obj["data"].as<JsonObjectConst>();
  if (serviceData.isNull()) {
    serviceData = obj["service_data"].as<JsonObjectConst>();
  }

  std::vector<WebhookHeader> extraHeaders;
  JsonObjectConst headersObj = obj["headers"].as<JsonObjectConst>();
  if (!headersObj.isNull()) {
    for (JsonPairConst kv : headersObj) {
      if (extraHeaders.size() >= MAX_WEBHOOK_HEADERS) {
        break;
      }
      const char* valStr = kv.value().as<const char*>();
      if (valStr == nullptr) {
        continue;
      }
      const std::string name = trimCopy(kv.key().c_str());
      const std::string value = trimCopy(valStr);
      if (isValidHeaderToken(name, value)) {
        WebhookHeader hdr;
        hdr.name = name;
        hdr.value = value;
        extraHeaders.push_back(std::move(hdr));
      }
    }
  }

  if (!buildHaServiceWebhook(haCreds.url, haCreds.token, domain, service, entityId, serviceData,
                             extraHeaders, outWebhook)) {
    return false;
  }
  if (outEntityId != nullptr) {
    *outEntityId = entityId;
  }
  return true;
}

bool parseCommandObject(JsonObjectConst obj, const HaCredentials& haCreds,
                        const HaDeviceDefaults& devHa, IrCommand* out) {
  if (out == nullptr) {
    return false;
  }
  const char* keyStr = obj["key"].as<const char*>();
  const char key = parseKeySpec(keyStr);
  if (key == 0) {
    return false;
  }

  const char* labelStr = obj["label"].as<const char*>();
  if (labelStr == nullptr || labelStr[0] == '\0') {
    return false;
  }

  IrCommand cmd;
  cmd.key = key;
  cmd.label = labelStr;

  JsonArrayConst stepsArr = obj["steps"].as<JsonArrayConst>();
  if (!stepsArr.isNull()) {
    for (JsonObjectConst stepObj : stepsArr) {
      if (cmd.macroSteps.size() >= MAX_MACRO_STEPS) {
        break;
      }
      MacroStep step;
      const char* devStr = stepObj["device"].as<const char*>();
      if (devStr != nullptr && devStr[0] != '\0') {
        step.device = devStr;
      }
      const char* stepKeyStr = stepObj["key"].as<const char*>();
      if (stepKeyStr != nullptr && stepKeyStr[0] != '\0') {
        step.key = parseKeySpec(stepKeyStr);
      }
      const char* stepLabelStr = stepObj["label"].as<const char*>();
      if (stepLabelStr != nullptr && stepLabelStr[0] != '\0') {
        step.label = stepLabelStr;
      }
      uint64_t delayVal = 0;
      if (parseUint64Variant(stepObj["delay_ms"], &delayVal)) {
        step.delayMs = static_cast<uint32_t>(delayVal > MAX_MACRO_DELAY_MS ? MAX_MACRO_DELAY_MS
                                                                           : delayVal);
      }
      uint64_t holdVal = 0;
      if (parseUint64Variant(stepObj["hold_ms"], &holdVal)) {
        step.holdMs =
            static_cast<uint32_t>(holdVal > MAX_MACRO_HOLD_MS ? MAX_MACRO_HOLD_MS : holdVal);
      }
      if (stepObj["clear"].is<bool>()) {
        step.clearBeforeType = stepObj["clear"].as<bool>();
      }
      if (stepObj["submit"].is<bool>()) {
        step.submitAfterType = stepObj["submit"].as<bool>();
      }
      const char* stepTextStr = stepObj["text"].as<const char*>();
      if (stepTextStr != nullptr && stepTextStr[0] != '\0') {
        const std::string textVal(stepTextStr);
        if (!validateBleTypeText(textVal)) {
          continue;
        }
        step.text = textVal;
      }
      JsonObjectConst webhookObj = stepObj["webhook"].as<JsonObjectConst>();
      if (!webhookObj.isNull()) {
        if (!parseWebhookObject(webhookObj, &step.webhook)) {
          continue;
        }
      } else if (!stepObj["url"].isNull()) {
        if (!parseWebhookObject(stepObj, &step.webhook)) {
          continue;
        }
      } else if (!stepObj["domain"].isNull() || !stepObj["service"].isNull() ||
                 !stepObj["entity_id"].isNull()) {
        if (!parseHaShorthandObject(stepObj, haCreds, HaDeviceDefaults{}, &step.webhook, nullptr)) {
          continue;
        }
      }
      if (step.hasAction() || step.delayMs > 0) {
        cmd.macroSteps.push_back(std::move(step));
      }
    }
    if (cmd.macroSteps.empty()) {
      return false;
    }
    *out = std::move(cmd);
    return true;
  }

  if (!obj["url"].isNull()) {
    if (!parseWebhookObject(obj, &cmd.webhook)) {
      return false;
    }
    const char* entityRaw = obj["entity_id"].as<const char*>();
    if (entityRaw != nullptr && entityRaw[0] != '\0') {
      normalizeHaEntityId(entityRaw, &cmd.haEntityId);
    }
    *out = std::move(cmd);
    return true;
  }

  if (!obj["domain"].isNull() || !obj["service"].isNull() || !obj["entity_id"].isNull()) {
    if (!parseHaShorthandObject(obj, haCreds, devHa, &cmd.webhook, &cmd.haEntityId)) {
      return false;
    }
    *out = std::move(cmd);
    return true;
  }

  const char* protoStr = obj["protocol"].as<const char*>();
  if (protoStr != nullptr && protoStr[0] != '\0') {
    if (!parseProtocol(protoStr, &cmd.protocol)) {
      return false;
    }
  }

  if (cmd.protocol == IrProtocol::RAW) {
    const uint32_t freq = obj["freq"] | 38000U;
    cmd.rawFreqHz = static_cast<uint16_t>(freq >= 10000U && freq <= 100000U ? freq : 38000U);
    JsonArrayConst rawArr = obj["raw"].as<JsonArrayConst>();
    if (!rawArr.isNull()) {
      for (JsonVariantConst item : rawArr) {
        if (cmd.rawData.size() >= MAX_RAW_TIMINGS) {
          break;
        }
        uint64_t val = 0;
        if (parseUint64Variant(item, &val) && val > 0 && val <= 65535ULL) {
          cmd.rawData.push_back(static_cast<uint16_t>(val));
        }
      }
    }
  } else {
    uint64_t codeVal = 0;
    if (parseUint64Variant(obj["code"], &codeVal)) {
      cmd.code = codeVal;
    }
    const uint32_t bits = obj["bits"] | defaultBitsForProtocol(cmd.protocol);
    cmd.bits = static_cast<uint16_t>(bits > 0 && bits <= 64 ? bits : 32);
  }

  *out = std::move(cmd);
  return true;
}

bool parseJsonDocument(const JsonDocument& doc, bool isMainConfig,
                       const HaCredentials& fallbackHa, LoadedConfig* config,
                       std::vector<PendingHybridRef>* pendingHybrids, bool* includeDefaultsOut) {
  if (isMainConfig) {
    const char* bleName = doc["ble_name"].as<const char*>();
    if (bleName != nullptr && bleName[0] != '\0') {
      config->bleDeviceName = bleName;
    }
    const char* defaultDev = doc["default_device"].as<const char*>();
    if (defaultDev != nullptr && defaultDev[0] != '\0') {
      config->defaultDevice = defaultDev;
    }
    const char* npUrl = doc["now_playing_url"].as<const char*>();
    if (npUrl != nullptr && npUrl[0] != '\0' && parseHttpUrl(npUrl, nullptr)) {
      config->nowPlayingUrl = trimCopy(npUrl);
    }
    const char* sttUrl = doc["stt_url"].as<const char*>();
    if (sttUrl != nullptr && sttUrl[0] != '\0') {
      const std::string trimmed = trimCopy(sttUrl);
      if (trimmed.size() <= MAX_STT_URL_LEN && parseHttpUrl(trimmed, nullptr)) {
        config->sttUrl = trimmed;
      }
    }
    const char* sttAuth = doc["stt_auth"].as<const char*>();
    if (sttAuth != nullptr && sttAuth[0] != '\0') {
      const std::string trimmed = trimCopy(sttAuth);
      if (!webhook_detail::hasControlChars(trimmed) &&
          trimmed.size() <= MAX_WEBHOOK_HEADER_VALUE) {
        config->sttAuth = trimmed;
      }
    }
    const char* sttModel = doc["stt_model"].as<const char*>();
    if (sttModel != nullptr && sttModel[0] != '\0') {
      const std::string trimmed = trimCopy(sttModel);
      if (!webhook_detail::hasControlChars(trimmed)) {
        config->sttModel = trimmed;
      }
    }
    if (doc["stt_submit"].is<bool>()) {
      config->sttSubmit = doc["stt_submit"].as<bool>();
    }
    const char* haUrlRaw = doc["ha_url"].as<const char*>();
    if (haUrlRaw != nullptr && haUrlRaw[0] != '\0') {
      std::string normUrl;
      if (normalizeHaBaseUrl(haUrlRaw, &normUrl)) {
        config->haUrl = std::move(normUrl);
      }
    }
    const char* haTokenRaw = doc["ha_token"].as<const char*>();
    if (haTokenRaw != nullptr && haTokenRaw[0] != '\0') {
      std::string normToken;
      if (sanitizeHaToken(haTokenRaw, &normToken)) {
        config->haToken = std::move(normToken);
      }
    }
    if (doc["ha_state_poll"].is<bool>()) {
      config->haStatePoll = doc["ha_state_poll"].as<bool>();
    }
  }

  HaCredentials effectiveHa;
  effectiveHa.url = !config->haUrl.empty() ? config->haUrl : fallbackHa.url;
  effectiveHa.token = !config->haToken.empty() ? config->haToken : fallbackHa.token;

  JsonArrayConst devArr = doc["devices"].as<JsonArrayConst>();
  const bool hasDevicesArray = !devArr.isNull() && devArr.size() > 0;
  if (isMainConfig && includeDefaultsOut != nullptr) {
    if (doc["include_defaults"].is<bool>()) {
      *includeDefaultsOut = doc["include_defaults"].as<bool>();
    } else {
      *includeDefaultsOut = !hasDevicesArray;
    }
  }

  if (devArr.isNull()) {
    return false;
  }

  bool loadedAny = false;
  for (JsonObjectConst devObj : devArr) {
    const char* nameStr = devObj["name"].as<const char*>();
    if (nameStr == nullptr || nameStr[0] == '\0') {
      continue;
    }

    Device device;
    device.name = nameStr;
    device.haStatePoll = config->haStatePoll;
    const char* modeStr = devObj["mode"].as<const char*>();
    const std::string modeLower = modeStr != nullptr ? toLowerCopy(modeStr) : std::string();
    const bool isMacroMode = modeLower == "macro";
    const bool isHaMode =
        modeLower == "ha" || modeLower == "home_assistant" || modeLower == "homeassistant";
    if (modeLower == "ble") {
      device.mode = DeviceMode::BLE_KEYBOARD;
      uint64_t slotVal = 0;
      if (parseUint64Variant(devObj["ble_slot"], &slotVal)) {
        device.bleSlot = sanitizeBleSlot(static_cast<int>(slotVal));
      }
      const char* bleNameStr = devObj["ble_name"].as<const char*>();
      if (bleNameStr != nullptr) {
        const std::string trimmed = trimCopy(bleNameStr);
        if (!trimmed.empty()) {
          device.bleName = trimmed;
        }
      }
      const char* devNpUrl = devObj["now_playing_url"].as<const char*>();
      if (devNpUrl != nullptr && devNpUrl[0] != '\0' && parseHttpUrl(devNpUrl, nullptr)) {
        device.nowPlayingUrl = trimCopy(devNpUrl);
      }
    } else if (modeLower == "webhook" || isHaMode) {
      device.mode = DeviceMode::WEBHOOK;
    } else {
      device.mode = DeviceMode::IR;
    }

    HaDeviceDefaults devHa;
    const char* devDomain = devObj["domain"].as<const char*>();
    if (devDomain != nullptr && devDomain[0] != '\0') {
      isValidHaIdentifier(devDomain, &devHa.domain);
    }
    const char* devService = devObj["service"].as<const char*>();
    if (devService != nullptr && devService[0] != '\0') {
      isValidHaIdentifier(devService, &devHa.service);
    }
    if (devObj["state_poll"].is<bool>()) {
      device.haStatePoll = devObj["state_poll"].as<bool>();
    } else if (devObj["ha_state_poll"].is<bool>()) {
      device.haStatePoll = devObj["ha_state_poll"].as<bool>();
    }

    uint16_t defaultAccent = Theme::ACCENT_TV;
    if (device.mode == DeviceMode::BLE_KEYBOARD) {
      defaultAccent = Theme::ACCENT_BLE;
    } else if (device.mode == DeviceMode::WEBHOOK) {
      defaultAccent = Theme::ACCENT_WIFI;
    } else if (isMacroMode) {
      defaultAccent = Theme::ACCENT_SETTINGS;
    }
    device.accentColor = parseAccentColor(devObj["accent"].as<const char*>(), defaultAccent);

    const char* subtitleStr = devObj["subtitle"].as<const char*>();
    if (subtitleStr != nullptr && subtitleStr[0] != '\0') {
      device.subtitle = subtitleStr;
    } else if (device.mode == DeviceMode::BLE_KEYBOARD) {
      device.subtitle = "BLE Keyboard";
    } else if (device.mode == DeviceMode::WEBHOOK) {
      device.subtitle = isHaMode ? "Home Assistant" : "Webhooks";
    } else if (isMacroMode) {
      device.subtitle = "Macros";
    } else {
      device.subtitle = "IR · JSON";
    }

    JsonArrayConst cmdArr = devObj["commands"].as<JsonArrayConst>();
    if (!cmdArr.isNull()) {
      for (JsonObjectConst cmdObj : cmdArr) {
        IrCommand cmd;
        if (parseCommandObject(cmdObj, effectiveHa, devHa, &cmd)) {
          device.commands.push_back(std::move(cmd));
        }
      }
    } else if (device.mode == DeviceMode::BLE_KEYBOARD) {
      device.commands = buildDefaultBleHints();
    }

    const size_t newIndex = config->devices.size();
    JsonVariantConst hybridVar = devObj["hybrid_ir"];
    if (hybridVar.is<const char*>()) {
      const char* target = hybridVar.as<const char*>();
      if (target != nullptr && target[0] != '\0' && pendingHybrids != nullptr) {
        PendingHybridRef ref;
        ref.deviceIndex = newIndex;
        ref.targetName = target;
        pendingHybrids->push_back(std::move(ref));
      }
    } else if (hybridVar.is<JsonArrayConst>()) {
      for (JsonObjectConst hObj : hybridVar.as<JsonArrayConst>()) {
        IrCommand cmd;
        if (parseCommandObject(hObj, effectiveHa, devHa, &cmd)) {
          device.hybridIrCommands.push_back(std::move(cmd));
        }
      }
    }

    config->devices.push_back(std::move(device));
    loadedAny = true;
  }

  return loadedAny;
}

#ifdef ARDUINO
bool loadJsonFile(fs::FS& fs, const char* path, bool isMainConfig,
                  const HaCredentials& fallbackHa, LoadedConfig* config,
                  std::vector<PendingHybridRef>* pendingHybrids, bool* includeDefaultsOut) {
  File file = fs.open(path, FILE_READ);
  if (!file || file.isDirectory()) {
    return false;
  }

  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, file);
  file.close();
  if (err) {
    return false;
  }

  return parseJsonDocument(doc, isMainConfig, fallbackHa, config, pendingHybrids,
                           includeDefaultsOut);
}

bool readLineFromFile(fs::File& file, std::string* lineOut) {
  lineOut->clear();
  bool gotAny = false;
  while (file.available()) {
    const int ch = file.read();
    if (ch < 0) {
      break;
    }
    gotAny = true;
    if (ch == '\n') {
      break;
    }
    if (ch != '\r' && lineOut->size() < 4096) {
      lineOut->push_back(static_cast<char>(ch));
    }
  }
  return gotAny;
}
#endif

struct FlipperEntry {
  std::string name;
  std::string type;
  std::string protocol;
  std::string address;
  std::string command;
  std::string frequency;
  std::string data;
  std::string explicitKey;

  void clear() {
    name.clear();
    type.clear();
    protocol.clear();
    address.clear();
    command.clear();
    frequency.clear();
    data.clear();
    explicitKey.clear();
  }
};

void parseRawDataList(const std::string& text, std::vector<uint16_t>* out) {
  const char* ptr = text.c_str();
  while (*ptr != '\0' && out->size() < MAX_RAW_TIMINGS) {
    while (*ptr != '\0' && isspace(static_cast<unsigned char>(*ptr))) {
      ++ptr;
    }
    if (*ptr == '\0') {
      break;
    }
    char* endPtr = nullptr;
    const unsigned long val = strtoul(ptr, &endPtr, 10);
    if (endPtr == ptr) {
      break;
    }
    if (val > 0 && val <= 65535UL) {
      out->push_back(static_cast<uint16_t>(val));
    }
    ptr = endPtr;
  }
}

class FlipperIrParser {
 public:
  bool feedLine(const std::string& line) {
    const std::string trimmed = trimCopy(line);
    if (trimmed.empty() || trimmed[0] == '#') {
      return true;
    }

    if (headerStep_ == 0) {
      if (trimmed != "Filetype: IR signals file" && trimmed != "Filetype: IR library file") {
        failed_ = true;
        return false;
      }
      headerStep_ = 1;
      return true;
    }

    if (headerStep_ == 1) {
      if (trimmed != "Version: 1") {
        failed_ = true;
        return false;
      }
      headerStep_ = 2;
      return true;
    }

    const size_t colon = trimmed.find(':');
    if (colon == std::string::npos) {
      return true;
    }
    const std::string field = toLowerCopy(trimCopy(trimmed.substr(0, colon)));
    const std::string value = trimCopy(trimmed.substr(colon + 1));
    if (field == "name") {
      flushEntry();
      entry_.name = value;
    } else if (field == "type") {
      entry_.type = value;
    } else if (field == "protocol") {
      entry_.protocol = value;
    } else if (field == "address") {
      entry_.address = value;
    } else if (field == "command") {
      entry_.command = value;
    } else if (field == "frequency") {
      entry_.frequency = value;
    } else if (field == "data") {
      entry_.data = value;
    } else if (field == "key") {
      entry_.explicitKey = value;
    }
    return true;
  }

  bool finish(const char* path, Device* outDevice) {
    if (failed_ || headerStep_ != 2 || outDevice == nullptr) {
      return false;
    }
    flushEntry();
    if (commands_.empty()) {
      return false;
    }

    // Reserve explicit key: overrides first, then auto-assign remaining commands.
    bool used[128] = {};
    for (const auto& cmd : commands_) {
      if (cmd.key > 0 && static_cast<unsigned char>(cmd.key) < 128) {
        used[static_cast<unsigned char>(cmd.key)] = true;
      }
    }
    for (auto& cmd : commands_) {
      if (cmd.key == 0) {
        cmd.key = assignKey(cmd.label, used);
      }
    }

    outDevice->name = stemFromPath(path != nullptr ? path : "");
    outDevice->subtitle = "IR · .ir file";
    outDevice->accentColor = Theme::ACCENT_TV;
    outDevice->mode = DeviceMode::IR;
    outDevice->commands = std::move(commands_);
    return true;
  }

 private:
  void flushEntry() {
    if (entry_.name.empty() || commands_.size() >= MAX_IR_COMMANDS) {
      entry_.clear();
      return;
    }
    IrCommand cmd;
    cmd.label = entry_.name.substr(0, 14);
    cmd.key = parseKeySpec(entry_.explicitKey.c_str());
    bool ok = false;

    const std::string typeLower = toLowerCopy(entry_.type);
    if (typeLower == "parsed") {
      uint8_t addr[4] = {};
      uint8_t code[4] = {};
      if (parseFlipperBytes(entry_.address, addr) && parseFlipperBytes(entry_.command, code)) {
        ok = convertFlipperParsed(entry_.protocol, addr, code, &cmd);
      }
    } else if (typeLower == "raw") {
      cmd.protocol = IrProtocol::RAW;
      uint64_t freq = 38000;
      if (parseUint64(entry_.frequency.c_str(), &freq) && freq >= 10000 && freq <= 100000) {
        cmd.rawFreqHz = static_cast<uint16_t>(freq);
      }
      parseRawDataList(entry_.data, &cmd.rawData);
      ok = !cmd.rawData.empty();
    }

    if (ok) {
      commands_.push_back(std::move(cmd));
    }
    entry_.clear();
  }

  int headerStep_ = 0;
  bool failed_ = false;
  FlipperEntry entry_;
  std::vector<IrCommand> commands_;
};

#ifdef ARDUINO
bool loadFlipperIrFile(fs::FS& fs, const char* path, Device* outDevice) {
  if (outDevice == nullptr) {
    return false;
  }
  File file = fs.open(path, FILE_READ);
  if (!file || file.isDirectory()) {
    return false;
  }

  FlipperIrParser parser;
  std::string line;
  bool ok = true;
  while (readLineFromFile(file, &line)) {
    if (!parser.feedLine(line)) {
      ok = false;
      break;
    }
  }
  file.close();
  return ok && parser.finish(path, outDevice);
}

bool dirHasRemoteFiles(fs::FS& fs, const char* dirPath) {
  File dir = fs.open(dirPath);
  if (!dir || !dir.isDirectory()) {
    return false;
  }
  File item = dir.openNextFile();
  while (item) {
    if (!item.isDirectory()) {
      const std::string name = item.name();
      if (!name.empty() && name[0] != '.' &&
          (endsWithIgnoreCase(name, ".ir") || endsWithIgnoreCase(name, ".json"))) {
        item.close();
        dir.close();
        return true;
      }
    }
    item.close();
    item = dir.openNextFile();
  }
  dir.close();
  return false;
}

void scanRemotesDir(fs::FS& fs, const HaCredentials& fallbackHa, LoadedConfig* config,
                    std::vector<PendingHybridRef>* pendingHybrids) {
  File dir = fs.open(REMOTES_DIR_PATH);
  if (!dir || !dir.isDirectory()) {
    return;
  }

  std::vector<std::string> paths;
  File item = dir.openNextFile();
  while (item && paths.size() < MAX_REMOTE_FILES) {
    if (!item.isDirectory()) {
      std::string name = item.name();
      const size_t slash = name.find_last_of('/');
      const std::string base = slash == std::string::npos ? name : name.substr(slash + 1);
      if (!base.empty() && base[0] != '.' &&
          (endsWithIgnoreCase(base, ".ir") || endsWithIgnoreCase(base, ".json"))) {
        paths.push_back(std::string(REMOTES_DIR_PATH) + "/" + base);
      }
    }
    item.close();
    item = dir.openNextFile();
  }
  dir.close();

  std::sort(paths.begin(), paths.end());
  for (const auto& path : paths) {
    if (endsWithIgnoreCase(path, ".json")) {
      loadJsonFile(fs, path.c_str(), false, fallbackHa, config, pendingHybrids, nullptr);
    } else if (endsWithIgnoreCase(path, ".ir")) {
      Device dev;
      if (loadFlipperIrFile(fs, path.c_str(), &dev)) {
        config->devices.push_back(std::move(dev));
      }
    }
  }
}
#endif

void mergeDefaultDevices(LoadedConfig* config) {
  std::vector<Device> defaults = buildDefaultDevices();
  for (auto& def : defaults) {
    bool exists = false;
    for (const auto& existing : config->devices) {
      if (toLowerCopy(existing.name) == toLowerCopy(def.name)) {
        exists = true;
        break;
      }
    }
    if (!exists) {
      config->devices.push_back(std::move(def));
    }
  }
}

void applyDefaultNowPlayingUrl(LoadedConfig* config) {
  if (config == nullptr || config->nowPlayingUrl.empty()) {
    return;
  }
  for (auto& device : config->devices) {
    if (device.mode == DeviceMode::BLE_KEYBOARD && device.nowPlayingUrl.empty()) {
      device.nowPlayingUrl = config->nowPlayingUrl;
    }
  }
}

void resolveHybridLinks(LoadedConfig* config, const std::vector<PendingHybridRef>& pendingHybrids) {
  for (const auto& ref : pendingHybrids) {
    if (ref.deviceIndex >= config->devices.size()) {
      continue;
    }
    const std::string targetLower = toLowerCopy(trimCopy(ref.targetName));
    for (const auto& candidate : config->devices) {
      if (candidate.mode == DeviceMode::IR && toLowerCopy(candidate.name) == targetLower) {
        config->devices[ref.deviceIndex].hybridIrCommands = candidate.commands;
        break;
      }
    }
  }
}

#ifdef ARDUINO
bool loadFromFs(fs::FS& fs, ConfigSource source, const HaCredentials& fallbackHa,
                LoadedConfig* outConfig) {
  const bool hasMainJson = fs.exists(CONFIG_JSON_PATH);
  const bool hasRemotes = dirHasRemoteFiles(fs, REMOTES_DIR_PATH);
  if (!hasMainJson && !hasRemotes) {
    return false;
  }

  LoadedConfig config;
  config.source = source;
  config.bleDeviceName = BLE_DEVICE_NAME;
  std::vector<PendingHybridRef> pendingHybrids;
  bool includeDefaults = !hasMainJson;

  if (hasMainJson) {
    loadJsonFile(fs, CONFIG_JSON_PATH, true, fallbackHa, &config, &pendingHybrids,
                 &includeDefaults);
  }
  if (hasRemotes) {
    scanRemotesDir(fs, fallbackHa, &config, &pendingHybrids);
  }

  if (includeDefaults) {
    mergeDefaultDevices(&config);
  }

  applyDefaultNowPlayingUrl(&config);
  resolveHybridLinks(&config, pendingHybrids);

  if (config.devices.empty()) {
    return false;
  }

  *outConfig = std::move(config);
  return true;
}
#endif

IrCommand makeCmd(char key, const char* label, IrProtocol protocol, uint64_t code, uint16_t bits) {
  IrCommand cmd;
  cmd.key = key;
  cmd.label = label;
  cmd.protocol = protocol;
  cmd.code = code;
  cmd.bits = bits;
  return cmd;
}

}  // namespace

std::vector<IrCommand> buildDefaultLgTvCommands() {
  return {
      makeCmd('p', "POWER", IrProtocol::NEC, 0x20DF10EF, 32),
      makeCmd('=', "VOL+", IrProtocol::NEC, 0x20DF40BF, 32),
      makeCmd('-', "VOL-", IrProtocol::NEC, 0x20DFC03F, 32),
      makeCmd('m', "MUTE", IrProtocol::NEC, 0x20DF906F, 32),
      makeCmd('i', "INPUT", IrProtocol::NEC, 0x20DFD02F, 32),
  };
}

std::vector<IrCommand> buildDefaultBleHints() {
  return {
      makeCmd(';', "UP", IrProtocol::NEC, 1, 0),
      makeCmd('.', "DOWN", IrProtocol::NEC, 1, 0),
      makeCmd(',', "LEFT", IrProtocol::NEC, 1, 0),
      makeCmd('/', "RIGHT", IrProtocol::NEC, 1, 0),
      makeCmd('\n', "OK", IrProtocol::NEC, 1, 0),
      makeCmd(' ', "PLAY", IrProtocol::NEC, 1, 0),
      makeCmd('\b', "MENU", IrProtocol::NEC, 1, 0),
      makeCmd('h', "HOME", IrProtocol::NEC, 1, 0),
  };
}

std::vector<Device> buildDefaultDevices() {
  Device appleTv;
  appleTv.name = "Apple TV";
  appleTv.subtitle = "IR · NEC 0xC5";
  appleTv.accentColor = Theme::ACCENT_APPLE_TV;
  appleTv.mode = DeviceMode::IR;
  appleTv.commands = {
      makeCmd(';', "UP", IrProtocol::NEC, 0x77E150C5, 32),
      makeCmd('.', "DOWN", IrProtocol::NEC, 0x77E130C5, 32),
      makeCmd(',', "LEFT", IrProtocol::NEC, 0x77E190C5, 32),
      makeCmd('/', "RIGHT", IrProtocol::NEC, 0x77E160C5, 32),
      makeCmd('\n', "OK", IrProtocol::NEC, 0x77E13AC5, 32),
      makeCmd(' ', "PLAY/PAUSE", IrProtocol::NEC, 0x77E1FAC5, 32),
      makeCmd('\b', "MENU", IrProtocol::NEC, 0x77E1C0C5, 32),
  };

  Device lgTv;
  lgTv.name = "LG TV";
  lgTv.subtitle = "IR · NEC";
  lgTv.accentColor = Theme::ACCENT_TV;
  lgTv.mode = DeviceMode::IR;
  lgTv.commands = buildDefaultLgTvCommands();

  Device bleRemote;
  bleRemote.name = "BLE Remote";
  bleRemote.subtitle = "BLE + LG IR";
  bleRemote.accentColor = Theme::ACCENT_BLE;
  bleRemote.mode = DeviceMode::BLE_KEYBOARD;
  bleRemote.commands = buildDefaultBleHints();
  for (const auto& cmd : lgTv.commands) {
    if (cmd.key == '=' || cmd.key == '-' || cmd.key == 'm' || cmd.key == 'p') {
      bleRemote.hybridIrCommands.push_back(cmd);
    }
  }

  return {std::move(appleTv), std::move(bleRemote), std::move(lgTv)};
}

bool parseConfigJsonText(const char* jsonText, LoadedConfig* outConfig,
                         const HaCredentials& fallbackHa) {
  if (jsonText == nullptr || outConfig == nullptr) {
    return false;
  }

  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, jsonText);
  if (err) {
    return false;
  }

  LoadedConfig config;
  config.source = ConfigSource::BUILTIN;
  config.bleDeviceName = BLE_DEVICE_NAME;
  const HaCredentials normFallback = normalizeHaCredentials(fallbackHa);
  std::vector<PendingHybridRef> pendingHybrids;
  bool includeDefaults = false;

  parseJsonDocument(doc, true, normFallback, &config, &pendingHybrids, &includeDefaults);
  if (includeDefaults) {
    mergeDefaultDevices(&config);
  }
  applyDefaultNowPlayingUrl(&config);
  resolveHybridLinks(&config, pendingHybrids);

  if (config.devices.empty()) {
    return false;
  }

  *outConfig = std::move(config);
  return true;
}

bool parseFlipperIrText(const char* irText, const char* path, Device* outDevice) {
  if (irText == nullptr || outDevice == nullptr) {
    return false;
  }

  FlipperIrParser parser;
  const char* ptr = irText;
  while (*ptr != '\0') {
    const char* lineStart = ptr;
    while (*ptr != '\0' && *ptr != '\n') {
      ++ptr;
    }
    size_t len = static_cast<size_t>(ptr - lineStart);
    if (len > 0 && lineStart[len - 1] == '\r') {
      --len;
    }
    std::string line(lineStart, len < 4096 ? len : 4096);
    if (!parser.feedLine(line)) {
      return false;
    }
    if (*ptr == '\n') {
      ++ptr;
    }
  }

  return parser.finish(path, outDevice);
}

int findDeviceIndexByName(const std::vector<Device>& devices, const std::string& name) {
  const std::string needle = toLowerCopy(trimCopy(name));
  if (needle.empty()) {
    return -1;
  }
  for (size_t i = 0; i < devices.size(); ++i) {
    if (devices[i].mode == DeviceMode::SETTINGS) {
      continue;
    }
    if (toLowerCopy(trimCopy(devices[i].name)) == needle) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

StartupSelection resolveStartupDevice(const std::vector<Device>& devices,
                                      const std::string& nvsLastDevice,
                                      const std::string& jsonDefaultDevice) {
  StartupSelection sel;
  int idx = findDeviceIndexByName(devices, nvsLastDevice);
  if (idx >= 0 && !devices[static_cast<size_t>(idx)].hidden) {
    sel.deviceIndex = static_cast<size_t>(idx);
    sel.openRemote = true;
    return sel;
  }
  idx = findDeviceIndexByName(devices, jsonDefaultDevice);
  if (idx >= 0 && !devices[static_cast<size_t>(idx)].hidden) {
    sel.deviceIndex = static_cast<size_t>(idx);
    sel.openRemote = true;
    return sel;
  }
  for (size_t i = 0; i < devices.size(); ++i) {
    if (devices[i].mode == DeviceMode::SETTINGS || !devices[i].hidden) {
      sel.deviceIndex = i;
      break;
    }
  }
  return sel;
}

#ifdef ARDUINO
bool sdSpiInitialized = false;
bool sdMounted = false;
bool littleFsMounted = false;

bool ensureSdMounted(bool forceRemount = false) {
  if (forceRemount && sdMounted) {
    SD.end();
    sdMounted = false;
  }
  if (sdMounted) {
    File root = SD.open("/");
    if (root && root.isDirectory()) {
      root.close();
      return true;
    }
    if (root) {
      root.close();
    }
    SD.end();
    sdMounted = false;
  }
  if (!sdSpiInitialized) {
    SPI.begin(SD_SPI_SCK_PIN, SD_SPI_MISO_PIN, SD_SPI_MOSI_PIN, SD_SPI_CS_PIN);
    sdSpiInitialized = true;
  }
  if (SD.begin(SD_SPI_CS_PIN, SPI, 25000000) && SD.cardType() != CARD_NONE) {
    sdMounted = true;
    return true;
  }
  SD.end();
  return false;
}

bool ensureLittleFsMounted(bool formatOnFail) {
  if (littleFsMounted) {
    return true;
  }
  if (LittleFS.begin(formatOnFail)) {
    littleFsMounted = true;
    return true;
  }
  return false;
}

fs::FS* resolveStorageFs(bool formatLittleFsOnFail, ConfigStorageTarget* targetOut) {
  if (ensureSdMounted(false)) {
    if (targetOut != nullptr) {
      *targetOut = ConfigStorageTarget::SD_CARD;
    }
    return &SD;
  }
  if (ensureLittleFsMounted(formatLittleFsOnFail)) {
    if (targetOut != nullptr) {
      *targetOut = ConfigStorageTarget::LITTLEFS;
    }
    return &LittleFS;
  }
  if (targetOut != nullptr) {
    *targetOut = ConfigStorageTarget::NONE;
  }
  return nullptr;
}
#endif

LoadedConfig loadDeviceConfig(const HaCredentials& fallbackHa) {
  LoadedConfig loaded;

#ifdef ARDUINO
  const HaCredentials normFallback = normalizeHaCredentials(fallbackHa);
  if (ensureSdMounted(true)) {
    if (loadFromFs(SD, ConfigSource::SD_CARD, normFallback, &loaded)) {
      return loaded;
    }
  }

  if (ensureLittleFsMounted(false)) {
    if (loadFromFs(LittleFS, ConfigSource::LITTLEFS, normFallback, &loaded)) {
      return loaded;
    }
  }
#else
  (void)fallbackHa;
#endif

  loaded.devices = buildDefaultDevices();
  loaded.bleDeviceName = BLE_DEVICE_NAME;
  loaded.source = ConfigSource::BUILTIN;
  return loaded;
}

const char* configSourceLabel(ConfigSource source) {
  switch (source) {
    case ConfigSource::SD_CARD:
      return "SD";
    case ConfigSource::LITTLEFS:
      return "FS";
    case ConfigSource::BUILTIN:
    default:
      return "";
  }
}

const char* configSourceName(ConfigSource source) {
  switch (source) {
    case ConfigSource::SD_CARD:
      return "sd";
    case ConfigSource::LITTLEFS:
      return "littlefs";
    case ConfigSource::BUILTIN:
    default:
      return "builtin";
  }
}

const char* configStorageName(ConfigStorageTarget target) {
  switch (target) {
    case ConfigStorageTarget::SD_CARD:
      return "sd";
    case ConfigStorageTarget::LITTLEFS:
      return "littlefs";
    case ConfigStorageTarget::NONE:
    default:
      return "none";
  }
}

const char* irProtocolName(IrProtocol protocol) {
  switch (protocol) {
    case IrProtocol::NEC:
      return "NEC";
    case IrProtocol::SAMSUNG:
      return "SAMSUNG";
    case IrProtocol::SONY:
      return "SONY";
    case IrProtocol::LG:
      return "LG";
    case IrProtocol::RC5:
      return "RC5";
    case IrProtocol::RC6:
      return "RC6";
    case IrProtocol::PANASONIC:
      return "PANASONIC";
    case IrProtocol::JVC:
      return "JVC";
    case IrProtocol::DENON:
      return "DENON";
    case IrProtocol::SHARP:
      return "SHARP";
    case IrProtocol::RAW:
      return "RAW";
  }
  return "NEC";
}

char parseKeySpec(const char* text) {
  if (text == nullptr) {
    return 0;
  }
  const std::string trimmed = trimCopy(text);
  if (trimmed.empty()) {
    return 0;
  }
  if (trimmed.size() == 1) {
    const char ch = trimmed[0];
    if (ch >= 0x20 && ch <= 0x7E && ch != '`') {
      return ch;
    }
    return 0;
  }

  const std::string lower = toLowerCopy(trimmed);
  if (lower == "enter" || lower == "ok" || lower == "return" || lower == "ent") {
    return '\n';
  }
  if (lower == "space" || lower == "spc") {
    return ' ';
  }
  if (lower == "del" || lower == "backspace" || lower == "bs") {
    return '\b';
  }
  return 0;
}

ConfigFileList listConfigFiles() {
  ConfigFileList result;
#ifdef ARDUINO
  fs::FS* fs = resolveStorageFs(false, &result.storage);
  if (fs == nullptr) {
    return result;
  }

  if (fs->exists(CONFIG_JSON_PATH)) {
    File mainFile = fs->open(CONFIG_JSON_PATH, FILE_READ);
    if (mainFile && !mainFile.isDirectory()) {
      ConfigFileEntry entry;
      entry.path = CONFIG_JSON_PATH;
      entry.size = mainFile.size();
      result.files.push_back(std::move(entry));
    }
    if (mainFile) {
      mainFile.close();
    }
  }

  File dir = fs->open(REMOTES_DIR_PATH);
  if (dir && dir.isDirectory()) {
    std::vector<ConfigFileEntry> remotes;
    File item = dir.openNextFile();
    while (item && remotes.size() < MAX_REMOTE_FILES) {
      if (!item.isDirectory()) {
        const std::string name = item.name();
        const size_t slash = name.find_last_of('/');
        const std::string base = slash == std::string::npos ? name : name.substr(slash + 1);
        if (!base.empty() && base[0] != '.' &&
            (endsWithIgnoreCase(base, ".ir") || endsWithIgnoreCase(base, ".json"))) {
          ConfigFileEntry entry;
          entry.path = std::string(REMOTES_DIR_PATH) + "/" + base;
          entry.size = item.size();
          remotes.push_back(std::move(entry));
        }
      }
      item.close();
      item = dir.openNextFile();
    }
    dir.close();

    std::sort(remotes.begin(), remotes.end(),
              [](const ConfigFileEntry& a, const ConfigFileEntry& b) { return a.path < b.path; });
    for (auto& entry : remotes) {
      result.files.push_back(std::move(entry));
    }
  } else if (dir) {
    dir.close();
  }
#endif
  return result;
}

bool readConfigFile(const std::string& path, std::string* contentOut,
                    ConfigStorageTarget* storageOut) {
  if (contentOut == nullptr) {
    return false;
  }
#ifdef ARDUINO
  std::string normPath;
  if (!normalizeManagedConfigPath(path, &normPath)) {
    return false;
  }
  ConfigStorageTarget target = ConfigStorageTarget::NONE;
  fs::FS* fs = resolveStorageFs(false, &target);
  if (storageOut != nullptr) {
    *storageOut = target;
  }
  if (fs == nullptr || !fs->exists(normPath.c_str())) {
    return false;
  }
  File file = fs->open(normPath.c_str(), FILE_READ);
  if (!file || file.isDirectory()) {
    if (file) {
      file.close();
    }
    return false;
  }
  const size_t fileSize = file.size();
  if (fileSize > MAX_CONFIG_FILE_BYTES) {
    file.close();
    return false;
  }
  contentOut->clear();
  contentOut->reserve(fileSize);
  uint8_t buf[256];
  while (file.available()) {
    const size_t n = file.read(buf, sizeof(buf));
    if (n == 0) {
      break;
    }
    contentOut->append(reinterpret_cast<const char*>(buf), n);
    if (contentOut->size() > MAX_CONFIG_FILE_BYTES) {
      file.close();
      contentOut->clear();
      return false;
    }
  }
  file.close();
  return true;
#else
  (void)path;
  if (storageOut != nullptr) {
    *storageOut = ConfigStorageTarget::NONE;
  }
  return false;
#endif
}

bool writeConfigFile(const std::string& path, const std::string& content,
                     ConfigStorageTarget* storageOut, std::string* errorOut) {
  std::string normPath;
  if (!normalizeManagedConfigPath(path, &normPath)) {
    if (errorOut != nullptr) {
      *errorOut = "Invalid config path";
    }
    return false;
  }
  if (content.size() > MAX_CONFIG_FILE_BYTES) {
    if (errorOut != nullptr) {
      *errorOut = "File exceeds 64 KB limit";
    }
    return false;
  }
#ifdef ARDUINO
  ConfigStorageTarget target = ConfigStorageTarget::NONE;
  fs::FS* fs = resolveStorageFs(true, &target);
  if (storageOut != nullptr) {
    *storageOut = target;
  }
  if (fs == nullptr) {
    if (errorOut != nullptr) {
      *errorOut = "No writable storage available";
    }
    return false;
  }
  if (normPath.rfind("/remotes/", 0) == 0 && !fs->exists(REMOTES_DIR_PATH)) {
    if (!fs->mkdir(REMOTES_DIR_PATH)) {
      if (errorOut != nullptr) {
        *errorOut = "Failed to create /remotes directory";
      }
      return false;
    }
  }
  File file = fs->open(normPath.c_str(), FILE_WRITE);
  if (!file) {
    if (errorOut != nullptr) {
      *errorOut = "Failed to open file for writing";
    }
    return false;
  }
  const size_t written =
      content.empty() ? 0
                      : file.write(reinterpret_cast<const uint8_t*>(content.data()), content.size());
  file.close();
  if (written != content.size()) {
    if (errorOut != nullptr) {
      *errorOut = "Short write to storage";
    }
    return false;
  }
  return true;
#else
  (void)content;
  if (storageOut != nullptr) {
    *storageOut = ConfigStorageTarget::NONE;
  }
  if (errorOut != nullptr) {
    *errorOut = "Storage unavailable in native build";
  }
  return false;
#endif
}

bool deleteConfigFile(const std::string& path, ConfigStorageTarget* storageOut,
                      std::string* errorOut) {
  std::string normPath;
  if (!normalizeManagedConfigPath(path, &normPath)) {
    if (errorOut != nullptr) {
      *errorOut = "Invalid config path";
    }
    return false;
  }
#ifdef ARDUINO
  ConfigStorageTarget target = ConfigStorageTarget::NONE;
  fs::FS* fs = resolveStorageFs(false, &target);
  if (storageOut != nullptr) {
    *storageOut = target;
  }
  if (fs == nullptr) {
    if (errorOut != nullptr) {
      *errorOut = "No storage available";
    }
    return false;
  }
  if (!fs->exists(normPath.c_str())) {
    if (errorOut != nullptr) {
      *errorOut = "File not found";
    }
    return false;
  }
  if (!fs->remove(normPath.c_str())) {
    if (errorOut != nullptr) {
      *errorOut = "Failed to delete file";
    }
    return false;
  }
  return true;
#else
  if (storageOut != nullptr) {
    *storageOut = ConfigStorageTarget::NONE;
  }
  if (errorOut != nullptr) {
    *errorOut = "Storage unavailable in native build";
  }
  return false;
#endif
}
