#pragma once

#include <stddef.h>
#include <stdint.h>

#include <string>

#include "ir_types.h"

// Keep WiFi/WiFiClient headers isolated inside src/lan_http.cpp to avoid
// collisions with M5Cardputer / NimBLE headers in src/main.cpp.

enum class LanHttpKind {
  NONE,
  WEBHOOK,
  NOW_PLAYING,
  HA_STATE,
};

struct LanHttpResult {
  LanHttpKind kind = LanHttpKind::NONE;
  bool ok = false;
  int httpCode = -1;
  std::string label;
  std::string entityId;
  std::string body;
  std::string error;
  bool fromMacro = false;
  bool fromApi = false;
};

bool lanHttpStartWebhook(const WebhookAction& action, const std::string& label, bool fromMacro,
                         bool fromApi, std::string* errorOut = nullptr,
                         const std::string& entityId = std::string());
bool lanHttpStartNowPlaying(const std::string& url, const std::string& authHeader = std::string());
bool lanHttpStartHaState(const std::string& url, const std::string& authHeader,
                         const std::string& entityId);
bool lanHttpIsBusy();
LanHttpKind lanHttpActiveKind();
bool lanHttpPopResult(LanHttpResult* out);

enum class SttPollStatus {
  PENDING,
  DONE,
  ERROR,
};

class LanSttStream {
 public:
  LanSttStream();
  ~LanSttStream();

  LanSttStream(const LanSttStream&) = delete;
  LanSttStream& operator=(const LanSttStream&) = delete;

  bool begin(const std::string& url, const std::string& authHeader, const std::string& model,
             std::string* errorOut = nullptr);
  bool writePcmChunk(const int16_t* pcm, size_t samples);
  bool finishUpload(uint32_t nowMs);
  SttPollStatus pollResponse(uint32_t nowMs, std::string* transcriptOut, std::string* errorOut);
  void abort();
  bool isActive() const;

 private:
  struct Impl;
  Impl* impl_;
};
