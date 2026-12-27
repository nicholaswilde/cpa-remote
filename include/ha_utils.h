#pragma once

#include <ArduinoJson.h>
#include <ctype.h>
#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "ir_types.h"
#include "webhook_utils.h"

constexpr size_t MAX_HA_URL_LEN = 192;
constexpr size_t MAX_HA_TOKEN_LEN = 384;
constexpr size_t MAX_HA_IDENT_LEN = 64;
constexpr uint32_t HA_STATE_INITIAL_DELAY_MS = 400;
constexpr uint32_t HA_STATE_STEP_GAP_MS = 250;
constexpr uint32_t HA_STATE_POLL_INTERVAL_MS = 15000;
constexpr uint32_t HA_POST_ACTION_REFRESH_MS = 500;

enum class HaEntityState : uint8_t {
  UNKNOWN = 0,
  ON,
  OFF,
  UNAVAILABLE,
};

struct HaCredentials {
  std::string url;
  std::string token;
};

inline bool normalizeHaBaseUrl(const std::string& rawUrl, std::string* outUrl,
                               std::string* errorOut = nullptr) {
  std::string trimmed = webhook_detail::trimAscii(rawUrl);
  if (trimmed.empty()) {
    webhook_detail::setError(errorOut, "Empty HA URL");
    return false;
  }
  if (trimmed.size() > MAX_HA_URL_LEN) {
    webhook_detail::setError(errorOut, "HA URL too long");
    return false;
  }
  if (!parseHttpUrl(trimmed, nullptr, errorOut)) {
    return false;
  }
  while (!trimmed.empty() && trimmed.back() == '/') {
    trimmed.pop_back();
  }
  if (outUrl != nullptr) {
    *outUrl = std::move(trimmed);
  }
  return true;
}

inline bool sanitizeHaToken(const std::string& rawToken, std::string* outToken,
                            std::string* errorOut = nullptr) {
  std::string trimmed = webhook_detail::trimAscii(rawToken);
  if (trimmed.empty()) {
    if (outToken != nullptr) {
      outToken->clear();
    }
    return true;
  }
  if (webhook_detail::hasControlChars(trimmed)) {
    webhook_detail::setError(errorOut, "Invalid HA token chars");
    return false;
  }
  if (webhook_detail::startsWithCi(trimmed, "bearer ")) {
    trimmed = webhook_detail::trimAscii(trimmed.substr(7));
    if (trimmed.empty()) {
      if (outToken != nullptr) {
        outToken->clear();
      }
      return true;
    }
  }
  if (trimmed.size() > MAX_HA_TOKEN_LEN) {
    webhook_detail::setError(errorOut, "HA token too long");
    return false;
  }
  if (outToken != nullptr) {
    *outToken = std::move(trimmed);
  }
  return true;
}

inline std::string formatHaAuthHeader(const std::string& token) {
  const std::string trimmed = webhook_detail::trimAscii(token);
  if (trimmed.empty()) {
    return std::string();
  }
  if (webhook_detail::startsWithCi(trimmed, "bearer ")) {
    const std::string rest = webhook_detail::trimAscii(trimmed.substr(7));
    return rest.empty() ? std::string() : (std::string("Bearer ") + rest);
  }
  return std::string("Bearer ") + trimmed;
}

inline bool isValidHaIdentifier(const std::string& raw, std::string* outLower = nullptr) {
  const std::string lower = webhook_detail::toLowerAscii(webhook_detail::trimAscii(raw));
  if (lower.empty() || lower.size() > MAX_HA_IDENT_LEN) {
    return false;
  }
  for (unsigned char c : lower) {
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
      return false;
    }
  }
  if (outLower != nullptr) {
    *outLower = lower;
  }
  return true;
}

inline bool normalizeHaEntityId(const std::string& raw, std::string* outEntityId = nullptr) {
  const std::string lower = webhook_detail::toLowerAscii(webhook_detail::trimAscii(raw));
  const size_t dot = lower.find('.');
  if (dot == std::string::npos || lower.find('.', dot + 1) != std::string::npos) {
    return false;
  }
  const std::string domain = lower.substr(0, dot);
  const std::string objectId = lower.substr(dot + 1);
  if (!isValidHaIdentifier(domain) || !isValidHaIdentifier(objectId)) {
    return false;
  }
  if (outEntityId != nullptr) {
    *outEntityId = lower;
  }
  return true;
}

inline std::string extractHaDomainFromEntityId(const std::string& entityId) {
  std::string norm;
  if (!normalizeHaEntityId(entityId, &norm)) {
    return std::string();
  }
  const size_t dot = norm.find('.');
  return dot == std::string::npos ? std::string() : norm.substr(0, dot);
}

inline bool isSameHttpOrigin(const std::string& urlA, const std::string& urlB) {
  ParsedHttpUrl a;
  ParsedHttpUrl b;
  if (!parseHttpUrl(urlA, &a) || !parseHttpUrl(urlB, &b)) {
    return false;
  }
  return a.port == b.port && webhook_detail::equalsCi(a.host, b.host);
}

inline bool buildHaStateUrl(const std::string& baseUrl, const std::string& entityId,
                            std::string* outUrl) {
  if (outUrl == nullptr) {
    return false;
  }
  std::string normBase;
  std::string normEntity;
  if (!normalizeHaBaseUrl(baseUrl, &normBase) || !normalizeHaEntityId(entityId, &normEntity)) {
    return false;
  }
  const std::string url = normBase + "/api/states/" + normEntity;
  if (!parseHttpUrl(url, nullptr)) {
    return false;
  }
  *outUrl = url;
  return true;
}

inline bool buildHaServiceWebhook(const std::string& baseUrl, const std::string& token,
                                  const std::string& domain, const std::string& service,
                                  const std::string& entityId, JsonObjectConst serviceData,
                                  const std::vector<WebhookHeader>& extraHeaders,
                                  WebhookAction* outAction) {
  if (outAction == nullptr) {
    return false;
  }
  std::string normBase;
  std::string normDomain;
  std::string normService;
  if (!normalizeHaBaseUrl(baseUrl, &normBase) || !isValidHaIdentifier(domain, &normDomain) ||
      !isValidHaIdentifier(service, &normService)) {
    return false;
  }

  std::string normEntity;
  if (!webhook_detail::trimAscii(entityId).empty()) {
    if (!normalizeHaEntityId(entityId, &normEntity)) {
      return false;
    }
  }

  const std::string url = normBase + "/api/services/" + normDomain + "/" + normService;
  if (!parseHttpUrl(url, nullptr)) {
    return false;
  }

  JsonDocument bodyDoc;
  JsonObject bodyObj = bodyDoc.to<JsonObject>();
  if (!serviceData.isNull()) {
    for (JsonPairConst kv : serviceData) {
      bodyObj[kv.key().c_str()] = kv.value();
    }
  }
  if (!normEntity.empty() && bodyObj["entity_id"].isNull()) {
    bodyObj["entity_id"] = normEntity;
  }

  std::string bodyStr;
  serializeJson(bodyObj, bodyStr);
  if (bodyStr.size() > MAX_WEBHOOK_BODY_LEN) {
    return false;
  }

  WebhookAction action;
  action.url = url;
  action.method = "POST";
  action.contentType = "application/json";
  action.body = std::move(bodyStr);

  bool hasAuth = false;
  const std::string authVal = formatHaAuthHeader(token);
  if (!authVal.empty() && isValidHeaderToken("Authorization", authVal)) {
    WebhookHeader hdr;
    hdr.name = "Authorization";
    hdr.value = authVal;
    action.headers.push_back(std::move(hdr));
    hasAuth = true;
  }

  for (const auto& hdr : extraHeaders) {
    if (action.headers.size() >= MAX_WEBHOOK_HEADERS) {
      break;
    }
    if (hasAuth && webhook_detail::equalsCi(hdr.name, "Authorization")) {
      continue;
    }
    if (isValidHeaderToken(hdr.name, hdr.value)) {
      action.headers.push_back(hdr);
    }
  }

  *outAction = std::move(action);
  return true;
}

inline HaEntityState mapHaStateString(const std::string& rawState) {
  const std::string state = webhook_detail::toLowerAscii(webhook_detail::trimAscii(rawState));
  if (state == "on" || state == "playing" || state == "open" || state == "opening" ||
      state == "unlocked" || state == "home" || state == "heat" || state == "cool" ||
      state == "auto" || state == "heating" || state == "cooling") {
    return HaEntityState::ON;
  }
  if (state == "off" || state == "idle" || state == "standby" || state == "paused" ||
      state == "closed" || state == "closing" || state == "locked" || state == "not_home") {
    return HaEntityState::OFF;
  }
  if (state == "unavailable") {
    return HaEntityState::UNAVAILABLE;
  }
  return HaEntityState::UNKNOWN;
}

inline HaEntityState parseHaEntityStateJson(const std::string& jsonBody) {
  if (jsonBody.empty()) {
    return HaEntityState::UNKNOWN;
  }

  JsonDocument filter;
  filter["state"] = true;
  JsonDocument doc;
  const DeserializationError err =
      deserializeJson(doc, jsonBody, DeserializationOption::Filter(filter));
  if (!err && doc["state"].is<const char*>()) {
    return mapHaStateString(doc["state"].as<const char*>());
  }

  // Fallback for large HA entity payloads truncated at MAX_HTTP_RESPONSE_BYTES.
  static constexpr const char kKey[] = "\"state\"";
  size_t searchPos = 0;
  while (true) {
    const size_t keyPos = jsonBody.find(kKey, searchPos);
    if (keyPos == std::string::npos) {
      break;
    }
    size_t pos = keyPos + sizeof(kKey) - 1;
    while (pos < jsonBody.size() && isspace(static_cast<unsigned char>(jsonBody[pos]))) {
      ++pos;
    }
    if (pos < jsonBody.size() && jsonBody[pos] == ':') {
      ++pos;
      while (pos < jsonBody.size() && isspace(static_cast<unsigned char>(jsonBody[pos]))) {
        ++pos;
      }
      if (pos < jsonBody.size() && jsonBody[pos] == '"') {
        ++pos;
        const size_t valStart = pos;
        std::string val;
        while (pos < jsonBody.size() && jsonBody[pos] != '"' && jsonBody[pos] != '\\' &&
               (pos - valStart) < 32) {
          val.push_back(jsonBody[pos]);
          ++pos;
        }
        if (pos < jsonBody.size() && jsonBody[pos] == '"') {
          return mapHaStateString(val);
        }
      }
    }
    searchPos = keyPos + sizeof(kKey) - 1;
  }

  return HaEntityState::UNKNOWN;
}

class HaStateTracker {
 public:
  void reset(uint32_t nowMs) {
    entries_.clear();
    hasDispatched_ = false;
    lastDispatchMs_ = 0;
    pageReadyAtMs_ = nowMs + HA_STATE_INITIAL_DELAY_MS;
  }

  void onPageChanged(uint32_t nowMs) { pageReadyAtMs_ = nowMs + HA_STATE_INITIAL_DELAY_MS; }

  static bool hasTrackableEntities(const Device& device) {
    for (const auto& cmd : device.commands) {
      if (!cmd.haEntityId.empty()) {
        return true;
      }
    }
    return false;
  }

  bool nextEntityToPoll(const Device& device, size_t page, size_t commandsPerPage, uint32_t nowMs,
                        std::string* outEntityId) {
    if (outEntityId == nullptr || commandsPerPage == 0 || device.commands.empty()) {
      return false;
    }
    if (static_cast<int32_t>(nowMs - pageReadyAtMs_) < 0) {
      return false;
    }
    if (hasDispatched_ && static_cast<int32_t>(nowMs - (lastDispatchMs_ + HA_STATE_STEP_GAP_MS)) < 0) {
      return false;
    }

    const size_t start = page * commandsPerPage;
    if (start >= device.commands.size()) {
      return false;
    }
    const size_t end = (start + commandsPerPage) < device.commands.size()
                           ? (start + commandsPerPage)
                           : device.commands.size();

    for (size_t i = start; i < end; ++i) {
      const std::string& entityId = device.commands[i].haEntityId;
      if (entityId.empty()) {
        continue;
      }
      bool seen = false;
      for (size_t j = start; j < i; ++j) {
        if (device.commands[j].haEntityId == entityId) {
          seen = true;
          break;
        }
      }
      if (seen) {
        continue;
      }

      Entry* entry = findEntry(entityId);
      if (entry == nullptr) {
        Entry fresh;
        fresh.entityId = entityId;
        fresh.hasPolled = true;
        fresh.nextPollAtMs = nowMs + HA_STATE_POLL_INTERVAL_MS;
        entries_.push_back(fresh);
        lastDispatchMs_ = nowMs;
        hasDispatched_ = true;
        *outEntityId = entityId;
        return true;
      }
      if (!entry->hasPolled || static_cast<int32_t>(nowMs - entry->nextPollAtMs) >= 0) {
        entry->nextPollAtMs = nowMs + HA_STATE_POLL_INTERVAL_MS;
        lastDispatchMs_ = nowMs;
        hasDispatched_ = true;
        *outEntityId = entityId;
        return true;
      }
    }

    return false;
  }

  bool recordResult(const std::string& entityId, HaEntityState state, uint32_t nowMs) {
    if (entityId.empty()) {
      return false;
    }
    Entry& entry = upsertEntry(entityId);
    const bool changed = (entry.state != state);
    entry.state = state;
    entry.hasPolled = true;
    entry.nextPollAtMs = nowMs + HA_STATE_POLL_INTERVAL_MS;
    return changed;
  }

  void scheduleRefresh(const std::string& entityId, uint32_t nowMs,
                       uint32_t delayMs = HA_POST_ACTION_REFRESH_MS) {
    if (entityId.empty()) {
      return;
    }
    Entry& entry = upsertEntry(entityId);
    entry.hasPolled = true;
    entry.nextPollAtMs = nowMs + delayMs;
    if (static_cast<int32_t>(nowMs - pageReadyAtMs_) < 0) {
      pageReadyAtMs_ = nowMs;
    }
  }

  HaEntityState stateFor(const std::string& entityId) const {
    if (entityId.empty()) {
      return HaEntityState::UNKNOWN;
    }
    for (const auto& entry : entries_) {
      if (entry.entityId == entityId) {
        return entry.state;
      }
    }
    return HaEntityState::UNKNOWN;
  }

  void buildCommandStates(const Device& device, std::vector<HaEntityState>* out) const {
    if (out == nullptr) {
      return;
    }
    out->clear();
    out->reserve(device.commands.size());
    for (const auto& cmd : device.commands) {
      out->push_back(stateFor(cmd.haEntityId));
    }
  }

 private:
  struct Entry {
    std::string entityId;
    HaEntityState state = HaEntityState::UNKNOWN;
    uint32_t nextPollAtMs = 0;
    bool hasPolled = false;
  };

  Entry* findEntry(const std::string& entityId) {
    for (auto& entry : entries_) {
      if (entry.entityId == entityId) {
        return &entry;
      }
    }
    return nullptr;
  }

  Entry& upsertEntry(const std::string& entityId) {
    Entry* existing = findEntry(entityId);
    if (existing != nullptr) {
      return *existing;
    }
    Entry fresh;
    fresh.entityId = entityId;
    entries_.push_back(fresh);
    return entries_.back();
  }

  std::vector<Entry> entries_;
  uint32_t lastDispatchMs_ = 0;
  bool hasDispatched_ = false;
  uint32_t pageReadyAtMs_ = 0;
};
