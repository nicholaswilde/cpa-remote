#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <string>

constexpr uint8_t MAX_BLE_SLOTS = 4;
constexpr size_t MAX_BLE_ADV_NAME_LEN = 18;

inline uint8_t sanitizeBleSlot(int rawSlot) {
  if (rawSlot < 0 || rawSlot >= MAX_BLE_SLOTS) {
    return 0;
  }
  return static_cast<uint8_t>(rawSlot);
}

inline void deriveBleSlotStaticAddr(const uint8_t efuseMac[6], uint8_t slot, uint8_t outAddr[6]) {
  const uint8_t s = sanitizeBleSlot(slot);
  for (size_t i = 0; i < 6; ++i) {
    outAddr[i] = efuseMac[5 - i];
  }
  outAddr[0] ^= static_cast<uint8_t>(0xA5u ^ (s * 0x37u));
  outAddr[2] ^= static_cast<uint8_t>(0x5Au ^ (s * 0x1Du));
  outAddr[5] = static_cast<uint8_t>((outAddr[5] & 0x3Fu) | 0xC0u);

  const bool allZero = (outAddr[0] == 0 && outAddr[1] == 0 && outAddr[2] == 0 &&
                        outAddr[3] == 0 && outAddr[4] == 0 && (outAddr[5] & 0x3Fu) == 0);
  const bool allOne = (outAddr[0] == 0xFFu && outAddr[1] == 0xFFu && outAddr[2] == 0xFFu &&
                       outAddr[3] == 0xFFu && outAddr[4] == 0xFFu &&
                       (outAddr[5] & 0x3Fu) == 0x3Fu);
  if (allZero || allOne) {
    outAddr[0] ^= 0x55u;
  }
}

inline std::string formatBleSlotAdvName(const std::string& baseName,
                                        const std::string& deviceBleName, uint8_t slot) {
  const uint8_t s = sanitizeBleSlot(slot);
  if (!deviceBleName.empty()) {
    return deviceBleName.substr(0, MAX_BLE_ADV_NAME_LEN);
  }
  const std::string base = baseName.empty() ? "cpa-remote" : baseName;
  if (s == 0) {
    return base.substr(0, MAX_BLE_ADV_NAME_LEN);
  }
  char suffix[4];
  snprintf(suffix, sizeof(suffix), "-%u", static_cast<unsigned>(s + 1));
  const std::string suffixStr(suffix);
  const size_t maxBase = MAX_BLE_ADV_NAME_LEN > suffixStr.size()
                             ? MAX_BLE_ADV_NAME_LEN - suffixStr.size()
                             : 0;
  return base.substr(0, maxBase) + suffixStr;
}

inline void formatBleSlotBadge(uint8_t slot, char* out, size_t outLen) {
  if (out == nullptr || outLen == 0) {
    return;
  }
  const uint8_t s = sanitizeBleSlot(slot);
  snprintf(out, outLen, "S%u", static_cast<unsigned>(s + 1));
}
