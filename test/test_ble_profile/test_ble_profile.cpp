#include <unity.h>

#include <string.h>

#include "ble_profile_utils.h"

namespace {

bool isValidStaticRandomAddr(const uint8_t addr[6]) {
  if ((addr[5] & 0xC0u) != 0xC0u) {
    return false;
  }
  const bool allZero = (addr[0] == 0 && addr[1] == 0 && addr[2] == 0 && addr[3] == 0 &&
                        addr[4] == 0 && (addr[5] & 0x3Fu) == 0);
  const bool allOne = (addr[0] == 0xFFu && addr[1] == 0xFFu && addr[2] == 0xFFu &&
                       addr[3] == 0xFFu && addr[4] == 0xFFu && (addr[5] & 0x3Fu) == 0x3Fu);
  return !allZero && !allOne;
}

void test_sanitize_ble_slot() {
  TEST_ASSERT_EQUAL_UINT8(0, sanitizeBleSlot(-1));
  TEST_ASSERT_EQUAL_UINT8(0, sanitizeBleSlot(0));
  TEST_ASSERT_EQUAL_UINT8(1, sanitizeBleSlot(1));
  TEST_ASSERT_EQUAL_UINT8(2, sanitizeBleSlot(2));
  TEST_ASSERT_EQUAL_UINT8(3, sanitizeBleSlot(3));
  TEST_ASSERT_EQUAL_UINT8(0, sanitizeBleSlot(4));
  TEST_ASSERT_EQUAL_UINT8(0, sanitizeBleSlot(255));
}

void test_derive_ble_slot_static_addr() {
  const uint8_t mac[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0x11};
  uint8_t addrs[MAX_BLE_SLOTS][6] = {};
  for (uint8_t s = 0; s < MAX_BLE_SLOTS; ++s) {
    deriveBleSlotStaticAddr(mac, s, addrs[s]);
    TEST_ASSERT_TRUE(isValidStaticRandomAddr(addrs[s]));
  }
  // Deterministic
  uint8_t repeat[6] = {};
  deriveBleSlotStaticAddr(mac, 2, repeat);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(addrs[2], repeat, 6);

  // Distinct across all slots
  for (uint8_t i = 0; i < MAX_BLE_SLOTS; ++i) {
    for (uint8_t j = i + 1; j < MAX_BLE_SLOTS; ++j) {
      TEST_ASSERT_TRUE(memcmp(addrs[i], addrs[j], 6) != 0);
    }
  }

  // Degenerate all-zero and all-FF eFuse MACs stay valid
  const uint8_t zeroMac[6] = {0, 0, 0, 0, 0, 0};
  const uint8_t ffMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  for (uint8_t s = 0; s < MAX_BLE_SLOTS; ++s) {
    uint8_t outZ[6] = {};
    uint8_t outF[6] = {};
    deriveBleSlotStaticAddr(zeroMac, s, outZ);
    deriveBleSlotStaticAddr(ffMac, s, outF);
    TEST_ASSERT_TRUE(isValidStaticRandomAddr(outZ));
    TEST_ASSERT_TRUE(isValidStaticRandomAddr(outF));
  }
  // Exact eFuse MACs whose XORed slot-0 static address hits allZero and allOne guards
  const uint8_t forceZeroMac[6] = {0x00, 0x00, 0x00, 0x5A, 0x00, 0xA5};
  const uint8_t forceOneMac[6] = {0xFF, 0xFF, 0xFF, 0xA5, 0xFF, 0x5A};
  uint8_t forcedOut[6] = {};
  deriveBleSlotStaticAddr(forceZeroMac, 0, forcedOut);
  TEST_ASSERT_TRUE(isValidStaticRandomAddr(forcedOut));
  TEST_ASSERT_EQUAL_HEX8(0x55, forcedOut[0]);
  deriveBleSlotStaticAddr(forceOneMac, 0, forcedOut);
  TEST_ASSERT_TRUE(isValidStaticRandomAddr(forcedOut));
  TEST_ASSERT_EQUAL_HEX8(0xAA, forcedOut[0]);
}

void test_format_ble_slot_adv_name_and_badge() {
  TEST_ASSERT_EQUAL_STRING("cpa-remote", formatBleSlotAdvName("cpa-remote", "", 0).c_str());
  TEST_ASSERT_EQUAL_STRING("cpa-remote-2", formatBleSlotAdvName("cpa-remote", "", 1).c_str());
  TEST_ASSERT_EQUAL_STRING("cpa-remote-4", formatBleSlotAdvName("cpa-remote", "", 3).c_str());
  TEST_ASSERT_EQUAL_STRING("cpa-bedroom", formatBleSlotAdvName("cpa-remote", "cpa-bedroom", 1).c_str());
  TEST_ASSERT_EQUAL_STRING("cpa-remote", formatBleSlotAdvName("", "", 0).c_str());

  // Long base name truncates cleanly to keep suffix within 18 chars
  const std::string longAdv = formatBleSlotAdvName("very-long-device-name-here", "", 2);
  TEST_ASSERT_EQUAL_UINT(MAX_BLE_ADV_NAME_LEN, longAdv.size());
  TEST_ASSERT_EQUAL_STRING("-3", longAdv.substr(longAdv.size() - 2).c_str());

  // Long custom name truncates cleanly to 18 chars
  const std::string longCustom =
      formatBleSlotAdvName("cpa-remote", "my-super-long-apple-tv-name", 1);
  TEST_ASSERT_EQUAL_UINT(MAX_BLE_ADV_NAME_LEN, longCustom.size());

  char badge[4] = {};
  formatBleSlotBadge(0, nullptr, 0);
  formatBleSlotBadge(0, badge, 0);
  formatBleSlotBadge(0, badge, sizeof(badge));
  TEST_ASSERT_EQUAL_STRING("S1", badge);
  formatBleSlotBadge(1, badge, sizeof(badge));
  TEST_ASSERT_EQUAL_STRING("S2", badge);
  formatBleSlotBadge(3, badge, sizeof(badge));
  TEST_ASSERT_EQUAL_STRING("S4", badge);
  formatBleSlotBadge(99, badge, sizeof(badge));
  TEST_ASSERT_EQUAL_STRING("S1", badge);
}

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_sanitize_ble_slot);
  RUN_TEST(test_derive_ble_slot_static_addr);
  RUN_TEST(test_format_ble_slot_adv_name_and_badge);
  return UNITY_END();
}
