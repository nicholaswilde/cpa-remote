#include "lan_http.h"

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <string.h>

#include <utility>

#include "key_edge_tracker.h"
#include "voice_stt_utils.h"
#include "webhook_utils.h"

namespace {

constexpr uint32_t LAN_HTTP_CONNECT_TIMEOUT_MS = 1500;
constexpr uint32_t LAN_HTTP_RESPONSE_TIMEOUT_MS = 3000;
constexpr uint32_t LAN_HTTP_TASK_STACK_BYTES = 5120;
constexpr UBaseType_t LAN_HTTP_TASK_PRIORITY = 1;
constexpr BaseType_t LAN_HTTP_TASK_CORE = 0;

struct AsyncHttpJob {
  LanHttpKind kind = LanHttpKind::NONE;
  ParsedHttpUrl parsed;
  std::string method;
  std::string body;
  std::string contentType;
  std::vector<WebhookHeader> headers;
  std::string label;
  std::string entityId;
  bool fromMacro = false;
  bool fromApi = false;
};

portMUX_TYPE gHttpMux = portMUX_INITIALIZER_UNLOCKED;
bool gHttpBusy = false;
LanHttpKind gHttpActiveKind = LanHttpKind::NONE;
bool gHttpResultReady = false;
LanHttpResult gHttpResult;

void finishHttpJob(LanHttpResult&& res) {
  portENTER_CRITICAL(&gHttpMux);
  gHttpResult = std::move(res);
  gHttpResultReady = true;
  gHttpBusy = false;
  gHttpActiveKind = LanHttpKind::NONE;
  portEXIT_CRITICAL(&gHttpMux);
}

void lanHttpTask(void* param) {
  AsyncHttpJob* job = static_cast<AsyncHttpJob*>(param);
  LanHttpResult res;
  res.kind = job->kind;
  res.label = job->label;
  res.entityId = job->entityId;
  res.fromMacro = job->fromMacro;
  res.fromApi = job->fromApi;

  if (WiFi.status() != WL_CONNECTED) {
    res.error = "Wi-Fi Off";
    finishHttpJob(std::move(res));
    delete job;
    vTaskDelete(nullptr);
    return;
  }

  WiFiClient client;
  client.setTimeout(2);
  if (!client.connect(job->parsed.host.c_str(), job->parsed.port, LAN_HTTP_CONNECT_TIMEOUT_MS)) {
    res.error = "Conn Err";
    finishHttpJob(std::move(res));
    delete job;
    vTaskDelete(nullptr);
    return;
  }

  const std::string request = buildHttp11Request(job->parsed, job->method, job->body,
                                                 job->contentType, job->headers);
  const size_t sent = client.write(reinterpret_cast<const uint8_t*>(request.data()),
                                   request.size());
  if (sent != request.size()) {
    client.stop();
    res.error = "Write Err";
    finishHttpJob(std::move(res));
    delete job;
    vTaskDelete(nullptr);
    return;
  }

  std::string rawResp;
  rawResp.reserve(512);
  const uint32_t startMs = millis();
  uint8_t buf[256];
  while (!hasElapsedMs(millis(), startMs, LAN_HTTP_RESPONSE_TIMEOUT_MS)) {
    const int avail = client.available();
    if (avail > 0) {
      const size_t remaining =
          rawResp.size() < MAX_HTTP_RESPONSE_BYTES ? MAX_HTTP_RESPONSE_BYTES - rawResp.size() : 0;
      if (remaining == 0) {
        break;
      }
      const size_t toRead = static_cast<size_t>(avail) < sizeof(buf)
                                ? static_cast<size_t>(avail)
                                : sizeof(buf);
      const size_t capped = toRead < remaining ? toRead : remaining;
      const int n = client.read(buf, capped);
      if (n > 0) {
        rawResp.append(reinterpret_cast<const char*>(buf), static_cast<size_t>(n));
      }
      continue;
    }
    if (!client.connected()) {
      break;
    }
    vTaskDelay(1);
  }
  client.stop();

  if (rawResp.empty()) {
    res.error = "Timeout";
  } else {
    ParsedHttpResponse parsed;
    if (!parseHttpResponse(rawResp, &parsed)) {
      res.error = "Bad Resp";
    } else {
      res.httpCode = parsed.statusCode;
      res.body = std::move(parsed.body);
      res.ok = (parsed.statusCode >= 200 && parsed.statusCode < 300);
    }
  }

  finishHttpJob(std::move(res));
  delete job;
  vTaskDelete(nullptr);
}

bool spawnHttpJob(AsyncHttpJob* job, std::string* errorOut) {
  if (job == nullptr) {
    return false;
  }
  portENTER_CRITICAL(&gHttpMux);
  if (gHttpBusy) {
    portEXIT_CRITICAL(&gHttpMux);
    delete job;
    if (errorOut != nullptr) {
      *errorOut = "Busy";
    }
    return false;
  }
  gHttpBusy = true;
  gHttpActiveKind = job->kind;
  gHttpResultReady = false;
  portEXIT_CRITICAL(&gHttpMux);

  const BaseType_t created = xTaskCreatePinnedToCore(
      lanHttpTask, "lan_http", LAN_HTTP_TASK_STACK_BYTES, job, LAN_HTTP_TASK_PRIORITY, nullptr,
      LAN_HTTP_TASK_CORE);
  if (created != pdPASS) {
    portENTER_CRITICAL(&gHttpMux);
    gHttpBusy = false;
    gHttpActiveKind = LanHttpKind::NONE;
    portEXIT_CRITICAL(&gHttpMux);
    delete job;
    if (errorOut != nullptr) {
      *errorOut = "Low RAM";
    }
    return false;
  }
  return true;
}

}  // namespace

bool lanHttpStartWebhook(const WebhookAction& action, const std::string& label, bool fromMacro,
                         bool fromApi, std::string* errorOut, const std::string& entityId) {
  if (WiFi.status() != WL_CONNECTED) {
    if (errorOut != nullptr) {
      *errorOut = "Wi-Fi Off";
    }
    return false;
  }

  ParsedHttpUrl parsed;
  if (!parseHttpUrl(action.url, &parsed, errorOut)) {
    return false;
  }

  std::string method = "POST";
  if (!normalizeHttpMethod(action.method, &method)) {
    if (errorOut != nullptr) {
      *errorOut = "Bad Method";
    }
    return false;
  }

  AsyncHttpJob* job = new (std::nothrow) AsyncHttpJob();
  if (job == nullptr) {
    if (errorOut != nullptr) {
      *errorOut = "Low RAM";
    }
    return false;
  }
  job->kind = LanHttpKind::WEBHOOK;
  job->parsed = std::move(parsed);
  job->method = std::move(method);
  job->body = action.body;
  job->contentType = action.contentType;
  job->headers = action.headers;
  job->label = label;
  job->entityId = entityId;
  job->fromMacro = fromMacro;
  job->fromApi = fromApi;

  return spawnHttpJob(job, errorOut);
}

bool lanHttpStartNowPlaying(const std::string& url, const std::string& authHeader) {
  if (WiFi.status() != WL_CONNECTED || url.empty()) {
    return false;
  }

  ParsedHttpUrl parsed;
  if (!parseHttpUrl(url, &parsed)) {
    return false;
  }

  AsyncHttpJob* job = new (std::nothrow) AsyncHttpJob();
  if (job == nullptr) {
    return false;
  }
  job->kind = LanHttpKind::NOW_PLAYING;
  job->parsed = std::move(parsed);
  job->method = "GET";
  job->label = "Now Playing";
  if (!authHeader.empty() && isValidHeaderToken("Authorization", authHeader)) {
    WebhookHeader hdr;
    hdr.name = "Authorization";
    hdr.value = authHeader;
    job->headers.push_back(std::move(hdr));
  }

  return spawnHttpJob(job, nullptr);
}

bool lanHttpStartHaState(const std::string& url, const std::string& authHeader,
                         const std::string& entityId) {
  if (WiFi.status() != WL_CONNECTED || url.empty() || entityId.empty()) {
    return false;
  }

  ParsedHttpUrl parsed;
  if (!parseHttpUrl(url, &parsed)) {
    return false;
  }

  AsyncHttpJob* job = new (std::nothrow) AsyncHttpJob();
  if (job == nullptr) {
    return false;
  }
  job->kind = LanHttpKind::HA_STATE;
  job->parsed = std::move(parsed);
  job->method = "GET";
  job->label = entityId;
  job->entityId = entityId;
  if (!authHeader.empty() && isValidHeaderToken("Authorization", authHeader)) {
    WebhookHeader hdr;
    hdr.name = "Authorization";
    hdr.value = authHeader;
    job->headers.push_back(std::move(hdr));
  }

  return spawnHttpJob(job, nullptr);
}

bool lanHttpIsBusy() {
  portENTER_CRITICAL(&gHttpMux);
  const bool busy = gHttpBusy;
  portEXIT_CRITICAL(&gHttpMux);
  return busy;
}

LanHttpKind lanHttpActiveKind() {
  portENTER_CRITICAL(&gHttpMux);
  const LanHttpKind kind = gHttpActiveKind;
  portEXIT_CRITICAL(&gHttpMux);
  return kind;
}

bool lanHttpPopResult(LanHttpResult* out) {
  if (out == nullptr) {
    return false;
  }
  portENTER_CRITICAL(&gHttpMux);
  if (!gHttpResultReady) {
    portEXIT_CRITICAL(&gHttpMux);
    return false;
  }
  *out = std::move(gHttpResult);
  gHttpResult = LanHttpResult{};
  gHttpResultReady = false;
  portEXIT_CRITICAL(&gHttpMux);
  return true;
}

struct LanSttStream::Impl {
  WiFiClient client;
  bool active = false;
  bool waitingResponse = false;
  uint32_t responseStartMs = 0;
  std::string rawResponse;

  bool writeAll(const uint8_t* data, size_t len) {
    size_t written = 0;
    uint32_t stallStart = millis();
    while (written < len) {
      if (!client.connected()) {
        return false;
      }
      const size_t n = client.write(data + written, len - written);
      if (n > 0) {
        written += n;
        stallStart = millis();
      } else if (hasElapsedMs(millis(), stallStart, 1000)) {
        return false;
      } else {
        delay(1);
      }
    }
    return true;
  }

  bool writeChunk(const uint8_t* data, size_t len) {
    if (len == 0) {
      return true;
    }
    char hdr[16];
    const size_t hdrLen = formatHttpChunkHeader(len, hdr, sizeof(hdr));
    if (hdrLen == 0) {
      return false;
    }
    if (!writeAll(reinterpret_cast<const uint8_t*>(hdr), hdrLen)) {
      return false;
    }
    if (!writeAll(data, len)) {
      return false;
    }
    static constexpr const uint8_t kCrlf[2] = {'\r', '\n'};
    return writeAll(kCrlf, sizeof(kCrlf));
  }
};

LanSttStream::LanSttStream() : impl_(new Impl()) {}

LanSttStream::~LanSttStream() {
  abort();
  delete impl_;
}

bool LanSttStream::begin(const std::string& url, const std::string& authHeader,
                         const std::string& model, std::string* errorOut) {
  abort();
  if (WiFi.status() != WL_CONNECTED) {
    if (errorOut != nullptr) {
      *errorOut = "Wi-Fi Off";
    }
    return false;
  }

  ParsedHttpUrl parsed;
  if (!parseHttpUrl(url, &parsed, errorOut)) {
    return false;
  }

  impl_->client.setTimeout(2);
  if (!impl_->client.connect(parsed.host.c_str(), parsed.port, LAN_HTTP_CONNECT_TIMEOUT_MS)) {
    if (errorOut != nullptr) {
      *errorOut = "Conn Err";
    }
    return false;
  }
  impl_->client.setNoDelay(true);

  const std::string headers = buildSttRequestHeaders(parsed, authHeader);
  if (!impl_->writeAll(reinterpret_cast<const uint8_t*>(headers.data()), headers.size())) {
    abort();
    if (errorOut != nullptr) {
      *errorOut = "Write Err";
    }
    return false;
  }

  const std::string prefix = buildSttMultipartPrefix(model);
  if (!impl_->writeChunk(reinterpret_cast<const uint8_t*>(prefix.data()), prefix.size())) {
    abort();
    if (errorOut != nullptr) {
      *errorOut = "Write Err";
    }
    return false;
  }

  impl_->rawResponse.clear();
  impl_->rawResponse.reserve(512);
  impl_->active = true;
  impl_->waitingResponse = false;
  return true;
}

bool LanSttStream::writePcmChunk(const int16_t* pcm, size_t samples) {
  if (!impl_->active || impl_->waitingResponse || pcm == nullptr || samples == 0) {
    return false;
  }
  return impl_->writeChunk(reinterpret_cast<const uint8_t*>(pcm), samples * sizeof(int16_t));
}

bool LanSttStream::finishUpload(uint32_t nowMs) {
  if (!impl_->active || impl_->waitingResponse) {
    return false;
  }
  const std::string suffix = buildSttMultipartSuffix();
  if (!impl_->writeChunk(reinterpret_cast<const uint8_t*>(suffix.data()), suffix.size())) {
    abort();
    return false;
  }
  static constexpr const uint8_t kEndChunk[] = "0\r\n\r\n";
  if (!impl_->writeAll(kEndChunk, sizeof(kEndChunk) - 1)) {
    abort();
    return false;
  }
  impl_->client.flush();
  impl_->waitingResponse = true;
  impl_->responseStartMs = nowMs;
  return true;
}

SttPollStatus LanSttStream::pollResponse(uint32_t nowMs, std::string* transcriptOut,
                                         std::string* errorOut) {
  if (!impl_->active || !impl_->waitingResponse) {
    if (errorOut != nullptr) {
      *errorOut = "Not Active";
    }
    return SttPollStatus::ERROR;
  }

  uint8_t buf[256];
  int avail = impl_->client.available();
  while (avail > 0) {
    const size_t remaining = impl_->rawResponse.size() < MAX_STT_RESPONSE_BYTES
                                 ? MAX_STT_RESPONSE_BYTES - impl_->rawResponse.size()
                                 : 0;
    if (remaining == 0) {
      break;
    }
    const size_t toRead = static_cast<size_t>(avail) < sizeof(buf)
                              ? static_cast<size_t>(avail)
                              : sizeof(buf);
    const size_t capped = toRead < remaining ? toRead : remaining;
    const int n = impl_->client.read(buf, capped);
    if (n <= 0) {
      break;
    }
    impl_->rawResponse.append(reinterpret_cast<const char*>(buf), static_cast<size_t>(n));
    avail = impl_->client.available();
  }

  const bool bufferFull = impl_->rawResponse.size() >= MAX_STT_RESPONSE_BYTES;
  const bool eof = !impl_->client.connected() && impl_->client.available() <= 0;
  if (eof || bufferFull) {
    std::string raw = std::move(impl_->rawResponse);
    abort();
    if (raw.empty()) {
      if (errorOut != nullptr) {
        *errorOut = "Empty Resp";
      }
      return SttPollStatus::ERROR;
    }
    ParsedHttpResponse parsed;
    if (!parseHttpResponse(raw, &parsed)) {
      if (errorOut != nullptr) {
        *errorOut = "Bad Resp";
      }
      return SttPollStatus::ERROR;
    }
    if (!parseSttResponseBody(parsed.statusCode, parsed.body, transcriptOut, errorOut)) {
      return SttPollStatus::ERROR;
    }
    return SttPollStatus::DONE;
  }

  if (hasElapsedMs(nowMs, impl_->responseStartMs, VOICE_STT_RESPONSE_TIMEOUT_MS)) {
    abort();
    if (errorOut != nullptr) {
      *errorOut = "Timeout";
    }
    return SttPollStatus::ERROR;
  }

  return SttPollStatus::PENDING;
}

void LanSttStream::abort() {
  if (impl_ == nullptr) {
    return;
  }
  if (impl_->client.connected()) {
    impl_->client.stop();
  } else {
    impl_->client.stop();
  }
  impl_->active = false;
  impl_->waitingResponse = false;
  impl_->rawResponse.clear();
}

bool LanSttStream::isActive() const {
  return impl_ != nullptr && impl_->active;
}
