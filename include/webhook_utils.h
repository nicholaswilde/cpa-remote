#pragma once

#include <ArduinoJson.h>
#include <ctype.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <string>
#include <vector>

#include "ir_types.h"

constexpr size_t MAX_WEBHOOK_URL_LEN = 256;
constexpr size_t MAX_WEBHOOK_BODY_LEN = 1024;
constexpr size_t MAX_WEBHOOK_HEADERS = 4;
constexpr size_t MAX_WEBHOOK_HEADER_NAME = 48;
constexpr size_t MAX_WEBHOOK_HEADER_VALUE = 512;
constexpr size_t MAX_NOW_PLAYING_LEN = 40;
constexpr size_t MAX_HTTP_RESPONSE_BYTES = 2048;

namespace webhook_detail {

inline std::string trimAscii(const std::string& input) {
  size_t start = 0;
  while (start < input.size() &&
         isspace(static_cast<unsigned char>(input[start]))) {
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

inline std::string toUpperAscii(const std::string& input) {
  std::string out = input;
  for (char& ch : out) {
    ch = static_cast<char>(toupper(static_cast<unsigned char>(ch)));
  }
  return out;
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

inline bool startsWithCi(const std::string& text, const char* prefix) {
  size_t i = 0;
  while (prefix[i] != '\0') {
    if (i >= text.size() || tolower(static_cast<unsigned char>(text[i])) !=
                                tolower(static_cast<unsigned char>(prefix[i]))) {
      return false;
    }
    ++i;
  }
  return true;
}

inline bool hasControlChars(const std::string& text) {
  for (unsigned char c : text) {
    if (c < 0x20 || c == 0x7F) {
      return true;
    }
  }
  return false;
}

inline void setError(std::string* errorOut, const char* message) {
  if (errorOut != nullptr) {
    *errorOut = message;
  }
}

inline bool isValidHostChar(unsigned char c) {
  return isalnum(c) || c == '.' || c == '-' || c == '_';
}

inline std::string sanitizeAsciiSingleLine(const std::string& raw, size_t maxLen) {
  std::string out;
  out.reserve(raw.size() < maxLen ? raw.size() : maxLen);
  bool lastSpace = true;

  auto pushChar = [&](char c) {
    if (out.size() >= maxLen) {
      return;
    }
    if (c == ' ') {
      if (!lastSpace) {
        out.push_back(' ');
        lastSpace = true;
      }
    } else {
      out.push_back(c);
      lastSpace = false;
    }
  };

  for (size_t i = 0; i < raw.size() && out.size() < maxLen;) {
    const unsigned char c = static_cast<unsigned char>(raw[i]);
    if (c == 0xE2 && i + 2 < raw.size()) {
      const unsigned char c1 = static_cast<unsigned char>(raw[i + 1]);
      const unsigned char c2 = static_cast<unsigned char>(raw[i + 2]);
      if (c1 == 0x80 && (c2 == 0x98 || c2 == 0x99)) {
        pushChar('\'');
        i += 3;
        continue;
      }
      if (c1 == 0x80 && (c2 == 0x9C || c2 == 0x9D)) {
        pushChar('"');
        i += 3;
        continue;
      }
      if (c1 == 0x80 && (c2 == 0x93 || c2 == 0x94)) {
        pushChar('-');
        i += 3;
        continue;
      }
      if (c1 == 0x80 && c2 == 0xA6) {
        pushChar('.');
        pushChar('.');
        pushChar('.');
        i += 3;
        continue;
      }
    }
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      pushChar(' ');
    } else if (c >= 0x20 && c <= 0x7E) {
      pushChar(static_cast<char>(c));
    }
    ++i;
  }

  while (!out.empty() && out.back() == ' ') {
    out.pop_back();
  }
  return out;
}

}  // namespace webhook_detail

struct ParsedHttpUrl {
  std::string host;
  uint16_t port = 80;
  std::string path = "/";
};

struct ParsedHttpResponse {
  int statusCode = -1;
  std::string body;
  bool chunked = false;
};

inline bool parseHttpUrl(const std::string& rawUrl, ParsedHttpUrl* out,
                         std::string* errorOut = nullptr) {
  const std::string trimmed = webhook_detail::trimAscii(rawUrl);
  if (trimmed.empty()) {
    webhook_detail::setError(errorOut, "Empty URL");
    return false;
  }
  if (trimmed.size() > MAX_WEBHOOK_URL_LEN) {
    webhook_detail::setError(errorOut, "URL too long");
    return false;
  }
  if (webhook_detail::hasControlChars(trimmed)) {
    webhook_detail::setError(errorOut, "Invalid URL chars");
    return false;
  }
  if (webhook_detail::startsWithCi(trimmed, "https://")) {
    webhook_detail::setError(errorOut, "HTTPS unsupported (LAN HTTP)");
    return false;
  }
  if (!webhook_detail::startsWithCi(trimmed, "http://")) {
    webhook_detail::setError(errorOut, "URL must start with http://");
    return false;
  }

  const std::string rest = trimmed.substr(7);
  if (rest.empty()) {
    webhook_detail::setError(errorOut, "Missing host");
    return false;
  }

  size_t pathPos = rest.find_first_of("/?#");
  std::string authority;
  std::string path;
  if (pathPos == std::string::npos) {
    authority = rest;
    path = "/";
  } else {
    authority = rest.substr(0, pathPos);
    const char sep = rest[pathPos];
    if (sep == '/') {
      const size_t fragPos = rest.find('#', pathPos);
      path = fragPos == std::string::npos ? rest.substr(pathPos)
                                          : rest.substr(pathPos, fragPos - pathPos);
    } else if (sep == '?') {
      const size_t fragPos = rest.find('#', pathPos);
      path = "/" + (fragPos == std::string::npos ? rest.substr(pathPos)
                                                 : rest.substr(pathPos, fragPos - pathPos));
    } else {
      path = "/";
    }
  }

  if (authority.empty()) {
    webhook_detail::setError(errorOut, "Missing host");
    return false;
  }
  if (authority.find('@') != std::string::npos || path.find(' ') != std::string::npos) {
    webhook_detail::setError(errorOut, "Invalid URL format");
    return false;
  }

  std::string host;
  uint16_t port = 80;
  const size_t colonPos = authority.rfind(':');
  if (colonPos != std::string::npos) {
    host = authority.substr(0, colonPos);
    const std::string portStr = authority.substr(colonPos + 1);
    if (portStr.empty() || portStr.size() > 5) {
      webhook_detail::setError(errorOut, "Invalid port");
      return false;
    }
    uint32_t portVal = 0;
    for (unsigned char c : portStr) {
      if (!isdigit(c)) {
        webhook_detail::setError(errorOut, "Invalid port");
        return false;
      }
      portVal = portVal * 10U + static_cast<uint32_t>(c - '0');
    }
    if (portVal < 1U || portVal > 65535U) {
      webhook_detail::setError(errorOut, "Invalid port");
      return false;
    }
    port = static_cast<uint16_t>(portVal);
  } else {
    host = authority;
  }

  if (host.empty()) {
    webhook_detail::setError(errorOut, "Missing host");
    return false;
  }
  for (unsigned char c : host) {
    if (!webhook_detail::isValidHostChar(c)) {
      webhook_detail::setError(errorOut, "Invalid host");
      return false;
    }
  }

  if (out != nullptr) {
    out->host = std::move(host);
    out->port = port;
    out->path = std::move(path);
  }
  return true;
}

inline bool normalizeHttpMethod(const std::string& rawMethod, std::string* outMethod) {
  const std::string trimmed = webhook_detail::trimAscii(rawMethod);
  if (trimmed.empty()) {
    if (outMethod != nullptr) {
      *outMethod = "POST";
    }
    return true;
  }
  const std::string upper = webhook_detail::toUpperAscii(trimmed);
  if (upper == "GET" || upper == "POST" || upper == "PUT") {
    if (outMethod != nullptr) {
      *outMethod = upper;
    }
    return true;
  }
  return false;
}

inline bool isValidHeaderToken(const std::string& name, const std::string& value) {
  if (name.empty() || name.size() > MAX_WEBHOOK_HEADER_NAME ||
      value.size() > MAX_WEBHOOK_HEADER_VALUE) {
    return false;
  }
  for (unsigned char c : name) {
    if (c <= 0x20 || c >= 0x7F || c == ':') {
      return false;
    }
  }
  for (unsigned char c : value) {
    if (c < 0x20 || c == 0x7F) {
      return false;
    }
  }
  return true;
}

inline std::string buildHttp11Request(const ParsedHttpUrl& parsed, const std::string& method,
                                      const std::string& body, const std::string& contentType,
                                      const std::vector<WebhookHeader>& headers) {
  std::string normMethod = "POST";
  if (!normalizeHttpMethod(method, &normMethod)) {
    normMethod = "POST";
  }

  std::string req;
  req.reserve(256 + body.size());
  req += normMethod;
  req += ' ';
  req += parsed.path.empty() ? "/" : parsed.path;
  req += " HTTP/1.1\r\nHost: ";
  req += parsed.host;
  if (parsed.port != 80) {
    char portBuf[8];
    snprintf(portBuf, sizeof(portBuf), ":%u", static_cast<unsigned>(parsed.port));
    req += portBuf;
  }
  req += "\r\nUser-Agent: cpa-remote\r\nConnection: close\r\n";

  bool hasContentType = false;
  for (const auto& hdr : headers) {
    if (isValidHeaderToken(hdr.name, hdr.value) &&
        webhook_detail::equalsCi(hdr.name, "Content-Type")) {
      hasContentType = true;
      break;
    }
  }

  if (!hasContentType) {
    if (!contentType.empty() && !webhook_detail::hasControlChars(contentType)) {
      req += "Content-Type: ";
      req += contentType;
      req += "\r\n";
    } else if (!body.empty()) {
      req += "Content-Type: application/json\r\n";
    }
  }

  if (normMethod == "POST" || normMethod == "PUT" || !body.empty()) {
    char lenBuf[24];
    snprintf(lenBuf, sizeof(lenBuf), "%u", static_cast<unsigned>(body.size()));
    req += "Content-Length: ";
    req += lenBuf;
    req += "\r\n";
  }

  for (const auto& hdr : headers) {
    if (isValidHeaderToken(hdr.name, hdr.value)) {
      req += hdr.name;
      req += ": ";
      req += hdr.value;
      req += "\r\n";
    }
  }

  req += "\r\n";
  req += body;
  return req;
}

inline int parseHttpStatusCode(const std::string& statusLine) {
  if (!webhook_detail::startsWithCi(statusLine, "HTTP/")) {
    return -1;
  }
  const size_t spacePos = statusLine.find(' ');
  if (spacePos == std::string::npos || spacePos + 3 >= statusLine.size()) {
    return -1;
  }
  const unsigned char d0 = static_cast<unsigned char>(statusLine[spacePos + 1]);
  const unsigned char d1 = static_cast<unsigned char>(statusLine[spacePos + 2]);
  const unsigned char d2 = static_cast<unsigned char>(statusLine[spacePos + 3]);
  if (!isdigit(d0) || !isdigit(d1) || !isdigit(d2)) {
    return -1;
  }
  return (d0 - '0') * 100 + (d1 - '0') * 10 + (d2 - '0');
}

inline bool decodeChunkedBody(const std::string& rawBody, std::string* outDecoded) {
  if (outDecoded == nullptr) {
    return false;
  }
  std::string decoded;
  size_t pos = 0;
  while (pos < rawBody.size()) {
    size_t lineEnd = rawBody.find("\r\n", pos);
    size_t sepLen = 2;
    if (lineEnd == std::string::npos) {
      lineEnd = rawBody.find('\n', pos);
      sepLen = 1;
      if (lineEnd == std::string::npos) {
        return false;
      }
    }
    std::string sizeLine = rawBody.substr(pos, lineEnd - pos);
    const size_t extPos = sizeLine.find(';');
    if (extPos != std::string::npos) {
      sizeLine = sizeLine.substr(0, extPos);
    }
    sizeLine = webhook_detail::trimAscii(sizeLine);
    if (sizeLine.empty()) {
      return false;
    }

    size_t chunkLen = 0;
    for (unsigned char c : sizeLine) {
      if (!isxdigit(c)) {
        return false;
      }
      const size_t nibble = isdigit(c) ? static_cast<size_t>(c - '0')
                                       : static_cast<size_t>(tolower(c) - 'a' + 10);
      if (chunkLen > (MAX_HTTP_RESPONSE_BYTES / 16)) {
        return false;
      }
      chunkLen = chunkLen * 16 + nibble;
    }

    pos = lineEnd + sepLen;
    if (chunkLen == 0) {
      *outDecoded = std::move(decoded);
      return true;
    }
    if (pos + chunkLen > rawBody.size()) {
      return false;
    }
    decoded.append(rawBody, pos, chunkLen);
    pos += chunkLen;
    if (pos + 2 <= rawBody.size() && rawBody[pos] == '\r' && rawBody[pos + 1] == '\n') {
      pos += 2;
    } else if (pos < rawBody.size() && rawBody[pos] == '\n') {
      pos += 1;
    } else if (pos < rawBody.size()) {
      return false;
    }
  }
  return false;
}

inline bool parseHttpResponse(const std::string& rawResponse, ParsedHttpResponse* out) {
  if (out == nullptr || rawResponse.empty()) {
    return false;
  }

  size_t headerEnd = rawResponse.find("\r\n\r\n");
  size_t delimLen = 4;
  if (headerEnd == std::string::npos) {
    headerEnd = rawResponse.find("\n\n");
    delimLen = 2;
    if (headerEnd == std::string::npos) {
      return false;
    }
  }

  const std::string headerBlock = rawResponse.substr(0, headerEnd);
  const std::string rawBody = rawResponse.substr(headerEnd + delimLen);

  size_t lineStart = 0;
  size_t lineEnd = headerBlock.find('\n');
  std::string statusLine =
      lineEnd == std::string::npos ? headerBlock : headerBlock.substr(0, lineEnd);
  if (!statusLine.empty() && statusLine.back() == '\r') {
    statusLine.pop_back();
  }
  const int code = parseHttpStatusCode(statusLine);
  if (code < 0) {
    return false;
  }

  bool isChunked = false;
  while (lineEnd != std::string::npos) {
    lineStart = lineEnd + 1;
    lineEnd = headerBlock.find('\n', lineStart);
    std::string line = lineEnd == std::string::npos
                           ? headerBlock.substr(lineStart)
                           : headerBlock.substr(lineStart, lineEnd - lineStart);
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    const size_t colon = line.find(':');
    if (colon == std::string::npos) {
      continue;
    }
    const std::string name = webhook_detail::trimAscii(line.substr(0, colon));
    const std::string val = webhook_detail::toLowerAscii(
        webhook_detail::trimAscii(line.substr(colon + 1)));
    if (webhook_detail::equalsCi(name, "Transfer-Encoding") &&
        val.find("chunked") != std::string::npos) {
      isChunked = true;
    }
  }

  out->statusCode = code;
  out->chunked = isChunked;
  if (isChunked) {
    std::string decoded;
    if (decodeChunkedBody(rawBody, &decoded)) {
      out->body = std::move(decoded);
    } else {
      return false;
    }
  } else {
    out->body = rawBody;
  }
  return true;
}

inline bool parseNowPlayingJson(const std::string& jsonBody, std::string* summaryOut) {
  if (summaryOut == nullptr || jsonBody.empty()) {
    return false;
  }

  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, jsonBody);
  if (err || !doc.is<JsonObject>()) {
    return false;
  }

  const char* stateRaw = doc["state"].as<const char*>();
  const std::string state = stateRaw != nullptr ? webhook_detail::toLowerAscii(
                                                      webhook_detail::trimAscii(stateRaw))
                                                : std::string();
  if (state == "idle" || state == "off" || state == "standby" || state == "unavailable" ||
      state == "unknown") {
    return false;
  }

  std::string title;
  std::string artist;
  std::string app;
  std::string fallback;

  JsonObjectConst attrs = doc["attributes"].as<JsonObjectConst>();
  if (!attrs.isNull()) {
    if (const char* v = attrs["media_title"].as<const char*>()) {
      title = v;
    }
    if (const char* v = attrs["media_artist"].as<const char*>()) {
      artist = v;
    }
    if (const char* v = attrs["app_name"].as<const char*>()) {
      app = v;
    }
  }

  if (title.empty()) {
    if (const char* v = doc["title"].as<const char*>()) {
      title = v;
    }
  }
  if (artist.empty()) {
    if (const char* v = doc["artist"].as<const char*>()) {
      artist = v;
    }
  }
  if (app.empty()) {
    if (const char* v = doc["app"].as<const char*>()) {
      app = v;
    }
  }
  if (const char* v = doc["now_playing"].as<const char*>()) {
    fallback = v;
  } else if (const char* v = doc["text"].as<const char*>()) {
    fallback = v;
  }

  title = webhook_detail::sanitizeAsciiSingleLine(title, MAX_NOW_PLAYING_LEN);
  artist = webhook_detail::sanitizeAsciiSingleLine(artist, MAX_NOW_PLAYING_LEN);
  app = webhook_detail::sanitizeAsciiSingleLine(app, MAX_NOW_PLAYING_LEN);
  fallback = webhook_detail::sanitizeAsciiSingleLine(fallback, MAX_NOW_PLAYING_LEN);

  std::string summary;
  if (!title.empty() && !artist.empty()) {
    summary = title + " - " + artist;
  } else if (!title.empty() && !app.empty()) {
    summary = app + ": " + title;
  } else if (!title.empty()) {
    summary = title;
  } else if (!fallback.empty()) {
    summary = fallback;
  } else if (!app.empty()) {
    summary = app;
  }

  if (summary.empty()) {
    return false;
  }
  if (state == "paused") {
    summary = "Paused: " + summary;
  }

  summary = webhook_detail::sanitizeAsciiSingleLine(summary, MAX_NOW_PLAYING_LEN);
  if (summary.empty()) {
    return false;
  }

  *summaryOut = std::move(summary);
  return true;
}

inline void formatWebhookStatus(int httpCode, const std::string& label, const char* errorMsg,
                                char* buf, size_t bufLen) {
  if (buf == nullptr || bufLen == 0) {
    return;
  }
  const std::string shortLabel = webhook_detail::sanitizeAsciiSingleLine(label, 18);
  if (errorMsg != nullptr && errorMsg[0] != '\0') {
    snprintf(buf, bufLen, "%s: %s", errorMsg, shortLabel.c_str());
    return;
  }
  if (httpCode > 0) {
    snprintf(buf, bufLen, "HTTP %d: %s", httpCode, shortLabel.c_str());
    return;
  }
  snprintf(buf, bufLen, "Err: %s", shortLabel.c_str());
}
