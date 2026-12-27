#pragma once

#include <stddef.h>
#include <stdint.h>

#include <string>

constexpr const char* SCREENSHOT_BEGIN_PREFIX = "CPA_SCR_BEGIN";
constexpr const char* SCREENSHOT_END_PREFIX = "CPA_SCR_END";
constexpr const char* SCREENSHOT_OK_PREFIX = "CPA_OK";
constexpr const char* SCREENSHOT_ERR_PREFIX = "CPA_ERR";
constexpr size_t SCREENSHOT_CMD_MAX_LEN = 64;

inline uint32_t screenshotCrc32Init() {
  return 0xFFFFFFFFu;
}

inline uint32_t screenshotCrc32Update(uint32_t crc, const uint8_t* data, size_t len) {
  if (data == nullptr) {
    return crc;
  }
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) {
      const uint32_t mask = static_cast<uint32_t>(-static_cast<int32_t>(crc & 1u));
      crc = (crc >> 1) ^ (0xEDB88320u & mask);
    }
  }
  return crc;
}

inline uint32_t screenshotCrc32Finalize(uint32_t crc) {
  return crc ^ 0xFFFFFFFFu;
}

enum class SerialCommandKind {
  NONE,
  PING,
  SCREENSHOT,
  SET_SCREEN,
  INVALID,
};

enum class SerialScreenTarget {
  LAUNCHER,
  REMOTE,
  BLE,
  BLE_TYPE,
  SETTINGS,
  WIFI,
  WIFI_MANUAL,
  IR_LEARN,
  DEVICE_INDEX,
};

struct SerialCommand {
  SerialCommandKind kind = SerialCommandKind::NONE;
  SerialScreenTarget screen = SerialScreenTarget::LAUNCHER;
  size_t deviceIndex = 0;
  std::string arg;
};

namespace screenshot_detail {

inline bool isAsciiSpace(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

inline char toLowerAscii(char c) {
  if (c >= 'A' && c <= 'Z') {
    return static_cast<char>(c - 'A' + 'a');
  }
  return c;
}

inline std::string trimAscii(const std::string& input) {
  size_t start = 0;
  while (start < input.size() && isAsciiSpace(input[start])) {
    ++start;
  }
  size_t end = input.size();
  while (end > start && isAsciiSpace(input[end - 1])) {
    --end;
  }
  return input.substr(start, end - start);
}

inline std::string toLowerCopy(const std::string& input) {
  std::string out;
  out.reserve(input.size());
  for (char c : input) {
    out.push_back(toLowerAscii(c));
  }
  return out;
}

inline bool parseNonNegativeIndex(const std::string& text, size_t* out) {
  if (text.empty() || out == nullptr) {
    return false;
  }
  size_t value = 0;
  constexpr size_t kMaxSize = static_cast<size_t>(-1);
  for (char c : text) {
    if (c < '0' || c > '9') {
      return false;
    }
    const size_t digit = static_cast<size_t>(c - '0');
    if (value > (kMaxSize - digit) / 10u) {
      return false;
    }
    value = value * 10u + digit;
  }
  *out = value;
  return true;
}

}  // namespace screenshot_detail

inline SerialCommand parseSerialCommand(const std::string& line) {
  SerialCommand cmd;
  const std::string trimmed = screenshot_detail::trimAscii(line);
  if (trimmed.rfind("CPA:", 0) != 0) {
    return cmd;
  }

  const std::string body = screenshot_detail::trimAscii(trimmed.substr(4));
  if (body.empty()) {
    cmd.kind = SerialCommandKind::INVALID;
    return cmd;
  }

  size_t sep = 0;
  while (sep < body.size() && !screenshot_detail::isAsciiSpace(body[sep])) {
    ++sep;
  }

  const std::string verb = screenshot_detail::toLowerCopy(body.substr(0, sep));
  const std::string rest =
      sep < body.size() ? screenshot_detail::trimAscii(body.substr(sep)) : std::string();

  if (verb == "ping" && rest.empty()) {
    cmd.kind = SerialCommandKind::PING;
    return cmd;
  }
  if (verb == "screenshot" && rest.empty()) {
    cmd.kind = SerialCommandKind::SCREENSHOT;
    return cmd;
  }
  if (verb == "screen") {
    cmd.arg = rest;
    const std::string lowerArg = screenshot_detail::toLowerCopy(rest);
    if (lowerArg == "launcher") {
      cmd.kind = SerialCommandKind::SET_SCREEN;
      cmd.screen = SerialScreenTarget::LAUNCHER;
      return cmd;
    }
    if (lowerArg == "remote") {
      cmd.kind = SerialCommandKind::SET_SCREEN;
      cmd.screen = SerialScreenTarget::REMOTE;
      return cmd;
    }
    if (lowerArg == "ble") {
      cmd.kind = SerialCommandKind::SET_SCREEN;
      cmd.screen = SerialScreenTarget::BLE;
      return cmd;
    }
    if (lowerArg == "ble_type") {
      cmd.kind = SerialCommandKind::SET_SCREEN;
      cmd.screen = SerialScreenTarget::BLE_TYPE;
      return cmd;
    }
    if (lowerArg == "settings") {
      cmd.kind = SerialCommandKind::SET_SCREEN;
      cmd.screen = SerialScreenTarget::SETTINGS;
      return cmd;
    }
    if (lowerArg == "wifi") {
      cmd.kind = SerialCommandKind::SET_SCREEN;
      cmd.screen = SerialScreenTarget::WIFI;
      return cmd;
    }
    if (lowerArg == "wifi_manual") {
      cmd.kind = SerialCommandKind::SET_SCREEN;
      cmd.screen = SerialScreenTarget::WIFI_MANUAL;
      return cmd;
    }
    if (lowerArg == "ir_learn") {
      cmd.kind = SerialCommandKind::SET_SCREEN;
      cmd.screen = SerialScreenTarget::IR_LEARN;
      return cmd;
    }
    if (lowerArg.rfind("device", 0) == 0 && lowerArg.size() > 6 &&
        screenshot_detail::isAsciiSpace(lowerArg[6])) {
      const std::string idxText = screenshot_detail::trimAscii(rest.substr(6));
      size_t idx = 0;
      if (screenshot_detail::parseNonNegativeIndex(idxText, &idx)) {
        cmd.kind = SerialCommandKind::SET_SCREEN;
        cmd.screen = SerialScreenTarget::DEVICE_INDEX;
        cmd.deviceIndex = idx;
        return cmd;
      }
    }
    cmd.kind = SerialCommandKind::INVALID;
    return cmd;
  }

  cmd.kind = SerialCommandKind::INVALID;
  cmd.arg = body;
  return cmd;
}

struct SerialMuxResult {
  bool forwardToImprov = false;
  bool hasCommand = false;
  std::string commandLine;
};

class SerialMux {
 public:
  SerialMuxResult feed(uint8_t b) {
    SerialMuxResult res;

    if (improvRemaining_ > 0) {
      --improvRemaining_;
      if (improvRemaining_ == 0) {
        improvPos_ = 0;
      }
      res.forwardToImprov = true;
      return res;
    }

    if (improvPos_ > 0) {
      static constexpr const char kImprovHeader[6] = {'I', 'M', 'P', 'R', 'O', 'V'};
      bool matched = false;
      if (improvPos_ < 6) {
        matched = (b == static_cast<uint8_t>(kImprovHeader[improvPos_]));
      } else if (improvPos_ == 6) {
        matched = (b == 0x01u);
      } else if (improvPos_ == 7) {
        matched = true;
      } else if (improvPos_ == 8) {
        matched = true;
        improvRemaining_ = static_cast<size_t>(b) + 1u;
      }

      if (matched) {
        ++improvPos_;
        res.forwardToImprov = true;
        return res;
      }

      improvPos_ = 0;
      res.forwardToImprov = true;
      if (b == static_cast<uint8_t>('I')) {
        improvPos_ = 1;
        return res;
      }
      // Fall through to handle b as potential CPA: start while forwarding reset byte to Improv.
    } else if (cmdBuf_.empty() && b == static_cast<uint8_t>('I')) {
      lineDiscarded_ = false;
      improvPos_ = 1;
      res.forwardToImprov = true;
      return res;
    }

    if (b == static_cast<uint8_t>('\r')) {
      return res;
    }
    if (b == static_cast<uint8_t>('\n')) {
      if (!lineDiscarded_ && cmdBuf_.rfind("CPA:", 0) == 0) {
        res.hasCommand = true;
        res.commandLine = cmdBuf_;
      }
      cmdBuf_.clear();
      lineDiscarded_ = false;
      return res;
    }

    if (lineDiscarded_) {
      return res;
    }
    if (cmdBuf_.size() >= SCREENSHOT_CMD_MAX_LEN) {
      lineDiscarded_ = true;
      cmdBuf_.clear();
      return res;
    }

    cmdBuf_.push_back(static_cast<char>(b));
    static constexpr const char kCmdPrefix[4] = {'C', 'P', 'A', ':'};
    if (cmdBuf_.size() <= 4 && cmdBuf_.back() != kCmdPrefix[cmdBuf_.size() - 1]) {
      lineDiscarded_ = true;
      cmdBuf_.clear();
    }
    return res;
  }

 private:
  uint8_t improvPos_ = 0;
  size_t improvRemaining_ = 0;
  std::string cmdBuf_;
  bool lineDiscarded_ = false;
};
