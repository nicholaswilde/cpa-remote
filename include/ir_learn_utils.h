#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <string>
#include <vector>

#include "config_loader.h"
#include "ir_types.h"
#include "web_api_utils.h"

constexpr size_t IR_LEARN_MAX_RAW_TIMINGS = 512;
constexpr size_t IR_LEARN_MAX_REMOTE_NAME = 24;
constexpr size_t IR_LEARN_MAX_BUTTON_NAME = 14;

struct CapturedIrSignal {
  std::string name;
  char key = 0;
  bool isParsed = false;
  std::string flipperProtocol;
  uint8_t address[4] = {};
  uint8_t command[4] = {};
  uint16_t rawFreqHz = 38000;
  std::vector<uint16_t> rawData;
  std::string summary;
};

namespace ir_learn_detail {

inline uint8_t revByte(uint8_t value) {
  uint8_t out = 0;
  for (int i = 0; i < 8; ++i) {
    out = static_cast<uint8_t>((out << 1) | (value & 1U));
    value >>= 1;
  }
  return out;
}

inline uint64_t revBits(uint64_t value, uint16_t nbits) {
  uint64_t out = 0;
  for (uint16_t i = 0; i < nbits; ++i) {
    out = (out << 1) | (value & 1ULL);
    value >>= 1;
  }
  return out;
}

inline void resetSignalPayload(CapturedIrSignal* out) {
  out->isParsed = false;
  out->flipperProtocol.clear();
  for (int i = 0; i < 4; ++i) {
    out->address[i] = 0;
    out->command[i] = 0;
  }
  out->rawFreqHz = 38000;
  out->rawData.clear();
  out->summary.clear();
}

inline void setParsedSummary(CapturedIrSignal* out, const char* protoLabel, uint64_t value,
                             uint16_t bits) {
  char buf[36];
  if (bits == 48) {
    snprintf(buf, sizeof(buf), "%s 0x%012llX", protoLabel,
             static_cast<unsigned long long>(value));
  } else if (bits == 32) {
    snprintf(buf, sizeof(buf), "%s 0x%08llX", protoLabel,
             static_cast<unsigned long long>(value));
  } else if (bits == 16) {
    snprintf(buf, sizeof(buf), "%s 0x%04llX", protoLabel,
             static_cast<unsigned long long>(value));
  } else {
    snprintf(buf, sizeof(buf), "%s 0x%llX", protoLabel, static_cast<unsigned long long>(value));
  }
  out->summary = buf;
}

inline std::string formatFourBytesHex(const uint8_t bytes[4]) {
  char buf[16];
  snprintf(buf, sizeof(buf), "%02X %02X %02X %02X", bytes[0], bytes[1], bytes[2], bytes[3]);
  return buf;
}

}  // namespace ir_learn_detail

inline bool encodeDecodedToFlipper(IrProtocol proto, uint64_t value, uint16_t bits,
                                   CapturedIrSignal* out) {
  if (out == nullptr) {
    return false;
  }
  ir_learn_detail::resetSignalPayload(out);

  switch (proto) {
    case IrProtocol::NEC: {
      if (bits != 32) {
        return false;
      }
      const uint8_t b0 = static_cast<uint8_t>((value >> 24) & 0xFFU);
      const uint8_t b1 = static_cast<uint8_t>((value >> 16) & 0xFFU);
      const uint8_t b2 = static_cast<uint8_t>((value >> 8) & 0xFFU);
      const uint8_t b3 = static_cast<uint8_t>(value & 0xFFU);
      const bool stdAddr = static_cast<uint8_t>(b0 ^ b1) == 0xFFU;
      const bool stdCmd = static_cast<uint8_t>(b2 ^ b3) == 0xFFU;
      if (stdAddr && stdCmd) {
        out->flipperProtocol = "NEC";
        out->address[0] = ir_learn_detail::revByte(b0);
        out->command[0] = ir_learn_detail::revByte(b2);
      } else {
        // Flipper NECext parser interprets cmd[1] == 0 as inverted ~rc0.
        if (!stdCmd && b3 == 0x00U) {
          return false;
        }
        out->flipperProtocol = "NECext";
        out->address[0] = ir_learn_detail::revByte(b0);
        out->address[1] = ir_learn_detail::revByte(b1);
        out->command[0] = ir_learn_detail::revByte(b2);
        out->command[1] = ir_learn_detail::revByte(b3);
      }
      out->isParsed = true;
      ir_learn_detail::setParsedSummary(out, out->flipperProtocol.c_str(), value, 32);
      return true;
    }

    case IrProtocol::SAMSUNG: {
      if (bits != 32) {
        return false;
      }
      const uint8_t b0 = static_cast<uint8_t>((value >> 24) & 0xFFU);
      const uint8_t b1 = static_cast<uint8_t>((value >> 16) & 0xFFU);
      const uint8_t b2 = static_cast<uint8_t>((value >> 8) & 0xFFU);
      const uint8_t b3 = static_cast<uint8_t>(value & 0xFFU);
      if (b0 != b1 || static_cast<uint8_t>(b2 ^ b3) != 0xFFU) {
        return false;
      }
      out->flipperProtocol = "Samsung32";
      out->address[0] = ir_learn_detail::revByte(b0);
      out->command[0] = ir_learn_detail::revByte(b2);
      out->isParsed = true;
      ir_learn_detail::setParsedSummary(out, "Samsung32", value, 32);
      return true;
    }

    case IrProtocol::SONY: {
      if (bits == 12) {
        const uint64_t raw = ir_learn_detail::revBits(value, 12);
        out->flipperProtocol = "SIRC";
        out->command[0] = static_cast<uint8_t>(raw & 0x7FU);
        out->address[0] = static_cast<uint8_t>((raw >> 7) & 0x1FU);
      } else if (bits == 15) {
        const uint64_t raw = ir_learn_detail::revBits(value, 15);
        out->flipperProtocol = "SIRC15";
        out->command[0] = static_cast<uint8_t>(raw & 0x7FU);
        out->address[0] = static_cast<uint8_t>((raw >> 7) & 0xFFU);
      } else if (bits == 20) {
        const uint64_t raw = ir_learn_detail::revBits(value, 20);
        const uint16_t addr20 = static_cast<uint16_t>((raw >> 7) & 0x1FFFU);
        out->flipperProtocol = "SIRC20";
        out->command[0] = static_cast<uint8_t>(raw & 0x7FU);
        out->address[0] = static_cast<uint8_t>(addr20 & 0xFFU);
        out->address[1] = static_cast<uint8_t>((addr20 >> 8) & 0x1FU);
      } else {
        return false;
      }
      out->isParsed = true;
      ir_learn_detail::setParsedSummary(out, out->flipperProtocol.c_str(), value, bits);
      return true;
    }

    case IrProtocol::LG: {
      if (bits != 28) {
        return false;
      }
      const uint16_t cmd16 = static_cast<uint16_t>((value >> 4) & 0xFFFFU);
      const uint8_t csum = static_cast<uint8_t>((((cmd16 >> 12) & 0x0FU) +
                                                 ((cmd16 >> 8) & 0x0FU) +
                                                 ((cmd16 >> 4) & 0x0FU) + (cmd16 & 0x0FU)) &
                                                0x0FU);
      if ((value & 0x0FULL) != csum) {
        return false;
      }
      out->flipperProtocol = "LG";
      out->address[0] = static_cast<uint8_t>((value >> 20) & 0xFFU);
      out->command[0] = static_cast<uint8_t>(cmd16 & 0xFFU);
      out->command[1] = static_cast<uint8_t>((cmd16 >> 8) & 0xFFU);
      out->isParsed = true;
      ir_learn_detail::setParsedSummary(out, "LG", value, 28);
      return true;
    }

    case IrProtocol::RC5: {
      if (bits == 12) {
        out->flipperProtocol = "RC5";
        out->address[0] = static_cast<uint8_t>((value >> 6) & 0x1FU);
        out->command[0] = static_cast<uint8_t>(value & 0x3FU);
      } else if (bits == 13) {
        out->flipperProtocol = "RC5X";
        const uint8_t s2 = static_cast<uint8_t>((value >> 12) & 0x01U);
        out->address[0] = static_cast<uint8_t>((value >> 6) & 0x1FU);
        out->command[0] = static_cast<uint8_t>((s2 << 6) | (value & 0x3FU));
      } else {
        return false;
      }
      out->isParsed = true;
      ir_learn_detail::setParsedSummary(out, out->flipperProtocol.c_str(), value, bits);
      return true;
    }

    case IrProtocol::RC6: {
      if (bits != 20 || (value >> 16) != 0) {
        return false;
      }
      out->flipperProtocol = "RC6";
      out->address[0] = static_cast<uint8_t>((value >> 8) & 0xFFU);
      out->command[0] = static_cast<uint8_t>(value & 0xFFU);
      out->isParsed = true;
      ir_learn_detail::setParsedSummary(out, "RC6", value, 20);
      return true;
    }

    case IrProtocol::PANASONIC: {
      if (bits != 48) {
        return false;
      }
      uint8_t d[6];
      for (int i = 0; i < 6; ++i) {
        const uint8_t msbByte = static_cast<uint8_t>((value >> ((5 - i) * 8)) & 0xFFU);
        d[i] = ir_learn_detail::revByte(msbByte);
      }
      uint8_t vp = static_cast<uint8_t>(d[0] ^ d[1]);
      vp = static_cast<uint8_t>((vp & 0x0FU) ^ (vp >> 4));
      if ((d[2] & 0x0FU) != (vp & 0x0FU)) {
        return false;
      }
      if (d[5] != static_cast<uint8_t>(d[2] ^ d[3] ^ d[4])) {
        return false;
      }
      const uint16_t vendorId =
          static_cast<uint16_t>(d[0] | (static_cast<uint16_t>(d[1]) << 8));
      const uint8_t genre1 = static_cast<uint8_t>((d[2] >> 4) & 0x0FU);
      const uint8_t genre2 = static_cast<uint8_t>(d[3] & 0x0FU);
      const uint8_t id = static_cast<uint8_t>((d[4] >> 6) & 0x03U);
      const uint16_t cmd10 =
          static_cast<uint16_t>(((d[3] >> 4) & 0x0FU) | (static_cast<uint16_t>(d[4] & 0x3FU) << 4));
      const uint32_t flipperAddr = (static_cast<uint32_t>(id) << 24) |
                                   (static_cast<uint32_t>(vendorId) << 8) |
                                   (static_cast<uint32_t>(genre1) << 4) | genre2;
      out->flipperProtocol = "Kaseikyo";
      out->address[0] = static_cast<uint8_t>(flipperAddr & 0xFFU);
      out->address[1] = static_cast<uint8_t>((flipperAddr >> 8) & 0xFFU);
      out->address[2] = static_cast<uint8_t>((flipperAddr >> 16) & 0xFFU);
      out->address[3] = static_cast<uint8_t>((flipperAddr >> 24) & 0xFFU);
      out->command[0] = static_cast<uint8_t>(cmd10 & 0xFFU);
      out->command[1] = static_cast<uint8_t>((cmd10 >> 8) & 0x03U);
      out->isParsed = true;
      ir_learn_detail::setParsedSummary(out, "Kaseikyo", value, 48);
      return true;
    }

    case IrProtocol::JVC: {
      if (bits != 16) {
        return false;
      }
      out->flipperProtocol = "JVC";
      out->address[0] = ir_learn_detail::revByte(static_cast<uint8_t>((value >> 8) & 0xFFU));
      out->command[0] = ir_learn_detail::revByte(static_cast<uint8_t>(value & 0xFFU));
      out->isParsed = true;
      ir_learn_detail::setParsedSummary(out, "JVC", value, 16);
      return true;
    }

    case IrProtocol::DENON: {
      if (bits != 15 || (value & 0x03ULL) != 0) {
        return false;
      }
      out->flipperProtocol = "Denon";
      out->address[0] =
          static_cast<uint8_t>(ir_learn_detail::revBits((value >> 10) & 0x1FULL, 5));
      out->command[0] = ir_learn_detail::revByte(static_cast<uint8_t>((value >> 2) & 0xFFU));
      out->isParsed = true;
      ir_learn_detail::setParsedSummary(out, "Denon", value, 15);
      return true;
    }

    case IrProtocol::SHARP: {
      if (bits != 15 || (value & 0x03ULL) != 0x02ULL) {
        return false;
      }
      out->flipperProtocol = "Sharp";
      out->address[0] =
          static_cast<uint8_t>(ir_learn_detail::revBits((value >> 10) & 0x1FULL, 5));
      out->command[0] = ir_learn_detail::revByte(static_cast<uint8_t>((value >> 2) & 0xFFU));
      out->isParsed = true;
      ir_learn_detail::setParsedSummary(out, "Sharp", value, 15);
      return true;
    }

    case IrProtocol::RAW:
      return false;
  }
  return false;
}

inline bool buildRawCapturedSignal(const uint16_t* rawTimings, size_t count, uint16_t freqHz,
                                   CapturedIrSignal* out) {
  if (rawTimings == nullptr || count == 0 || out == nullptr) {
    return false;
  }
  ir_learn_detail::resetSignalPayload(out);
  out->rawFreqHz = (freqHz >= 10000U && freqHz <= 100000U) ? freqHz : 38000U;
  for (size_t i = 0; i < count && out->rawData.size() < IR_LEARN_MAX_RAW_TIMINGS; ++i) {
    if (rawTimings[i] > 0) {
      out->rawData.push_back(rawTimings[i]);
    }
  }
  if (out->rawData.empty()) {
    return false;
  }
  char buf[24];
  snprintf(buf, sizeof(buf), "RAW (%ut)", static_cast<unsigned>(out->rawData.size()));
  out->summary = buf;
  return true;
}

inline std::string serializeFlipperIrFile(const std::vector<CapturedIrSignal>& signals) {
  std::string out = "Filetype: IR signals file\nVersion: 1\n# Learned with cpa-remote\n";
  for (const auto& sig : signals) {
    out += "#\n";
    out += "name: " + (sig.name.empty() ? std::string("Button") : sig.name) + "\n";
    if (sig.key >= 0x20 && sig.key <= 0x7E && sig.key != '`') {
      out += "key: ";
      out.push_back(sig.key);
      out += "\n";
    }
    if (sig.isParsed) {
      out += "type: parsed\n";
      out += "protocol: " + sig.flipperProtocol + "\n";
      out += "address: " + ir_learn_detail::formatFourBytesHex(sig.address) + "\n";
      out += "command: " + ir_learn_detail::formatFourBytesHex(sig.command) + "\n";
    } else {
      out += "type: raw\n";
      out += "frequency: " + std::to_string(sig.rawFreqHz) + "\n";
      out += "duty_cycle: 0.330000\n";
      out += "data:";
      for (uint16_t timing : sig.rawData) {
        out.push_back(' ');
        out += std::to_string(timing);
      }
      out += "\n";
    }
  }
  return out;
}

inline bool buildLearnedRemotePath(const std::string& rawName, std::string* outPath) {
  if (outPath == nullptr) {
    return false;
  }
  std::string stem;
  stem.reserve(rawName.size());
  bool prevUnderscore = false;
  for (char ch : rawName) {
    const unsigned char uc = static_cast<unsigned char>(ch);
    if (isalnum(uc)) {
      stem.push_back(static_cast<char>(tolower(uc)));
      prevUnderscore = false;
    } else if (ch == '-' && !stem.empty()) {
      stem.push_back('-');
      prevUnderscore = false;
    } else if (ch == ' ' || ch == '_' || ch == '.') {
      if (!stem.empty() && !prevUnderscore) {
        stem.push_back('_');
        prevUnderscore = true;
      }
    }
    if (stem.size() >= 32) {
      break;
    }
  }
  while (!stem.empty() && (stem.back() == '_' || stem.back() == '-' || stem.back() == '.')) {
    stem.pop_back();
  }
  if (stem.empty()) {
    return false;
  }
  return normalizeManagedConfigPath("/remotes/" + stem + ".ir", outPath);
}

inline bool capturedSignalToIrCommand(const CapturedIrSignal& sig, IrCommand* out) {
  if (out == nullptr) {
    return false;
  }
  Device tempDev;
  const std::string text = serializeFlipperIrFile({sig});
  if (!parseFlipperIrText(text.c_str(), "/remotes/test.ir", &tempDev) ||
      tempDev.commands.empty()) {
    return false;
  }
  *out = tempDev.commands[0];
  return out->hasSignal();
}
