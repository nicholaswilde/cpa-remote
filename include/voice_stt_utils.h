#pragma once

#include <ArduinoJson.h>
#include <ctype.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <string>

#include "web_api_utils.h"
#include "webhook_utils.h"

constexpr uint32_t VOICE_SAMPLE_RATE_HZ = 16000;
constexpr size_t VOICE_CHUNK_SAMPLES = 512;
constexpr uint32_t VOICE_MIN_DURATION_MS = 250;
constexpr uint32_t VOICE_MAX_DURATION_MS = 10000;
constexpr uint32_t VOICE_STT_RESPONSE_TIMEOUT_MS = 10000;
constexpr size_t MAX_STT_URL_LEN = 192;
constexpr size_t MAX_STT_RESPONSE_BYTES = 2048;
constexpr const char* VOICE_DEFAULT_MODEL = "whisper-1";
constexpr const char* VOICE_MULTIPART_BOUNDARY = "----cpaRemoteAudio7e2b";

namespace voice_stt_detail {

inline void writeLe16(uint8_t* dst, uint16_t val) {
  dst[0] = static_cast<uint8_t>(val & 0xFFU);
  dst[1] = static_cast<uint8_t>((val >> 8) & 0xFFU);
}

inline void writeLe32(uint8_t* dst, uint32_t val) {
  dst[0] = static_cast<uint8_t>(val & 0xFFU);
  dst[1] = static_cast<uint8_t>((val >> 8) & 0xFFU);
  dst[2] = static_cast<uint8_t>((val >> 16) & 0xFFU);
  dst[3] = static_cast<uint8_t>((val >> 24) & 0xFFU);
}

inline bool isBlankWhisperToken(const std::string& lowerTrimmed) {
  static constexpr const char* kTokens[] = {
      "[blank_audio]", "(silence)", "[silence]", "(inaudible)",
      "[music]",       "[noise]",   "(blank audio)", "(music)",
  };
  for (const char* tok : kTokens) {
    if (lowerTrimmed == tok) {
      return true;
    }
  }
  return false;
}

}  // namespace voice_stt_detail

inline void buildStreamingWavHeader(uint8_t out[44], uint32_t sampleRate = VOICE_SAMPLE_RATE_HZ,
                                    uint16_t channels = 1, uint16_t bitsPerSample = 16) {
  if (out == nullptr) {
    return;
  }
  const uint16_t blockAlign = static_cast<uint16_t>(channels * (bitsPerSample / 8U));
  const uint32_t byteRate = sampleRate * blockAlign;

  // RIFF header with streaming unknown length (0xFFFFFFFF)
  out[0] = 'R';
  out[1] = 'I';
  out[2] = 'F';
  out[3] = 'F';
  voice_stt_detail::writeLe32(out + 4, 0xFFFFFFFFU);
  out[8] = 'W';
  out[9] = 'A';
  out[10] = 'V';
  out[11] = 'E';

  // fmt subchunk (PCM = 1)
  out[12] = 'f';
  out[13] = 'm';
  out[14] = 't';
  out[15] = ' ';
  voice_stt_detail::writeLe32(out + 16, 16U);
  voice_stt_detail::writeLe16(out + 20, 1U);
  voice_stt_detail::writeLe16(out + 22, channels);
  voice_stt_detail::writeLe32(out + 24, sampleRate);
  voice_stt_detail::writeLe32(out + 28, byteRate);
  voice_stt_detail::writeLe16(out + 32, blockAlign);
  voice_stt_detail::writeLe16(out + 34, bitsPerSample);

  // data subchunk with streaming unknown length (0xFFFFFFFF)
  out[36] = 'd';
  out[37] = 'a';
  out[38] = 't';
  out[39] = 'a';
  voice_stt_detail::writeLe32(out + 40, 0xFFFFFFFFU);
}

inline std::string buildSttRequestHeaders(const ParsedHttpUrl& parsed,
                                          const std::string& authHeader) {
  std::string req;
  req.reserve(256);
  req += "POST ";
  req += parsed.path.empty() ? "/" : parsed.path;
  req += " HTTP/1.1\r\nHost: ";
  req += parsed.host;
  if (parsed.port != 80) {
    char portBuf[8];
    snprintf(portBuf, sizeof(portBuf), ":%u", static_cast<unsigned>(parsed.port));
    req += portBuf;
  }
  req += "\r\nUser-Agent: cpa-remote\r\nConnection: close\r\n";
  req += "Transfer-Encoding: chunked\r\n";
  req += "Content-Type: multipart/form-data; boundary=";
  req += VOICE_MULTIPART_BOUNDARY;
  req += "\r\n";

  if (!authHeader.empty() && isValidHeaderToken("Authorization", authHeader)) {
    req += "Authorization: ";
    req += authHeader;
    req += "\r\n";
  }

  req += "\r\n";
  return req;
}

inline std::string buildSttMultipartPrefix(const std::string& model) {
  const std::string trimmedModel = webhook_detail::trimAscii(model);
  const std::string effectiveModel =
      (!trimmedModel.empty() && !webhook_detail::hasControlChars(trimmedModel))
          ? trimmedModel
          : std::string(VOICE_DEFAULT_MODEL);

  std::string prefix;
  prefix.reserve(320);

  // model field
  prefix += "--";
  prefix += VOICE_MULTIPART_BOUNDARY;
  prefix += "\r\nContent-Disposition: form-data; name=\"model\"\r\n\r\n";
  prefix += effectiveModel;
  prefix += "\r\n";

  // response_format field
  prefix += "--";
  prefix += VOICE_MULTIPART_BOUNDARY;
  prefix += "\r\nContent-Disposition: form-data; name=\"response_format\"\r\n\r\njson\r\n";

  // audio file part + 44-byte streaming WAV header
  prefix += "--";
  prefix += VOICE_MULTIPART_BOUNDARY;
  prefix +=
      "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"voice.wav\"\r\n"
      "Content-Type: audio/wav\r\n\r\n";

  uint8_t wavHeader[44];
  buildStreamingWavHeader(wavHeader, VOICE_SAMPLE_RATE_HZ, 1, 16);
  prefix.append(reinterpret_cast<const char*>(wavHeader), sizeof(wavHeader));
  return prefix;
}

inline std::string buildSttMultipartSuffix() {
  return std::string("\r\n--") + VOICE_MULTIPART_BOUNDARY + "--\r\n";
}

inline size_t formatHttpChunkHeader(size_t chunkBytes, char* buf, size_t bufLen) {
  if (buf == nullptr || bufLen == 0) {
    return 0;
  }
  const int n = snprintf(buf, bufLen, "%x\r\n", static_cast<unsigned>(chunkBytes));
  if (n < 0) {
    buf[0] = '\0';
    return 0;
  }
  return static_cast<size_t>(n) >= bufLen ? bufLen - 1 : static_cast<size_t>(n);
}

inline uint8_t computePcmLevelPct(const int16_t* samples, size_t count) {
  if (samples == nullptr || count == 0) {
    return 0;
  }
  uint32_t peak = 0;
  uint64_t sum = 0;
  for (size_t i = 0; i < count; ++i) {
    int32_t v = samples[i];
    if (v < 0) {
      v = -v;
    }
    const uint32_t mag = static_cast<uint32_t>(v);
    if (mag > peak) {
      peak = mag;
    }
    sum += mag;
  }
  const uint32_t mean = static_cast<uint32_t>(sum / count);
  // Blend mean and peak so normal speech fills the bar clearly without pinning at silence noise.
  const uint32_t blended = (mean * 2U + peak) / 3U;
  constexpr uint32_t kFullScale = 12000U;
  if (blended >= kFullScale) {
    return 100;
  }
  return static_cast<uint8_t>((blended * 100U) / kFullScale);
}

inline std::string sanitizeSttTranscript(const std::string& raw) {
  std::string clean = webhook_detail::sanitizeAsciiSingleLine(raw, MAX_BLE_TYPE_TEXT_LEN);
  if (clean.empty()) {
    return clean;
  }
  const std::string lower = webhook_detail::toLowerAscii(clean);
  if (voice_stt_detail::isBlankWhisperToken(lower)) {
    return std::string();
  }
  return clean;
}

inline bool parseSttResponseBody(int httpCode, const std::string& body, std::string* transcriptOut,
                                 std::string* errorOut) {
  if (httpCode < 200 || httpCode >= 300) {
    if (errorOut != nullptr) {
      if (httpCode > 0) {
        char buf[16];
        snprintf(buf, sizeof(buf), "HTTP %d", httpCode);
        *errorOut = buf;
      } else {
        *errorOut = "Bad HTTP";
      }
    }
    return false;
  }

  std::string extracted;
  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, body);
  if (!err && doc.is<JsonObject>()) {
    if (const char* v = doc["text"].as<const char*>()) {
      extracted = v;
    } else if (const char* v = doc["transcript"].as<const char*>()) {
      extracted = v;
    } else if (const char* v = doc["result"].as<const char*>()) {
      extracted = v;
    }
  } else {
    extracted = body;
  }

  const std::string clean = sanitizeSttTranscript(extracted);
  if (clean.empty()) {
    if (errorOut != nullptr) {
      *errorOut = "No speech";
    }
    return false;
  }

  if (transcriptOut != nullptr) {
    *transcriptOut = clean;
  }
  return true;
}
