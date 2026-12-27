#include <unity.h>

#include <limits>

#include "power_policy.h"

namespace {

void test_sanitize_presets_and_defaults() {
  TEST_ASSERT_EQUAL_UINT8(26, sanitizeBrightness(26));
  TEST_ASSERT_EQUAL_UINT8(192, sanitizeBrightness(192));
  TEST_ASSERT_EQUAL_UINT8(255, sanitizeBrightness(255));
  TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_DEFAULT, sanitizeBrightness(0));
  TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_DEFAULT, sanitizeBrightness(100));

  TEST_ASSERT_EQUAL_UINT16(0, sanitizeDimTimeout(0));
  TEST_ASSERT_EQUAL_UINT16(30, sanitizeDimTimeout(30));
  TEST_ASSERT_EQUAL_UINT16(DIM_TIMEOUT_DEFAULT_SEC, sanitizeDimTimeout(45));

  TEST_ASSERT_EQUAL_UINT16(0, sanitizeOffTimeout(0));
  TEST_ASSERT_EQUAL_UINT16(120, sanitizeOffTimeout(120));
  TEST_ASSERT_EQUAL_UINT16(OFF_TIMEOUT_DEFAULT_SEC, sanitizeOffTimeout(99));

  TEST_ASSERT_EQUAL_UINT16(0, sanitizeWifiTimeout(0));
  TEST_ASSERT_EQUAL_UINT16(600, sanitizeWifiTimeout(600));
  TEST_ASSERT_EQUAL_UINT16(WIFI_TIMEOUT_DEFAULT_SEC, sanitizeWifiTimeout(42));
}

void test_cycle_presets_forward_and_backward_wraparound() {
  TEST_ASSERT_EQUAL_UINT8(255, cycleBrightness(192, 1));
  TEST_ASSERT_EQUAL_UINT8(26, cycleBrightness(255, 1));
  TEST_ASSERT_EQUAL_UINT8(255, cycleBrightness(26, -1));
  TEST_ASSERT_EQUAL_UINT8(128, cycleBrightness(192, -1));
  TEST_ASSERT_EQUAL_UINT8(255, cycleBrightness(99, 1));

  TEST_ASSERT_EQUAL_UINT16(0, cycleDimTimeout(120, 1));
  TEST_ASSERT_EQUAL_UINT16(120, cycleDimTimeout(0, -1));

  TEST_ASSERT_EQUAL_UINT16(0, cycleOffTimeout(300, 1));
  TEST_ASSERT_EQUAL_UINT16(300, cycleOffTimeout(0, -1));

  TEST_ASSERT_EQUAL_UINT16(0, cycleWifiTimeout(900, 1));
  TEST_ASSERT_EQUAL_UINT16(900, cycleWifiTimeout(0, -1));
  TEST_ASSERT_EQUAL_UINT16(600, cycleWifiTimeout(900, -1));
}

void test_compute_dim_brightness() {
  TEST_ASSERT_EQUAL_UINT8(DISPLAY_DIM_BRIGHTNESS, computeDimBrightness(255));
  TEST_ASSERT_EQUAL_UINT8(DISPLAY_DIM_BRIGHTNESS, computeDimBrightness(192));
  TEST_ASSERT_EQUAL_UINT8(DISPLAY_DIM_BRIGHTNESS, computeDimBrightness(26));
  TEST_ASSERT_EQUAL_UINT8(DISPLAY_DIM_BRIGHTNESS, computeDimBrightness(DISPLAY_DIM_BRIGHTNESS));
  TEST_ASSERT_EQUAL_UINT8(5, computeDimBrightness(5));
  TEST_ASSERT_EQUAL_UINT8(0, computeDimBrightness(0));
}

void test_idle_timeout_expiry_and_u32_wraparound() {
  TEST_ASSERT_FALSE(isIdleTimeoutExpired(100000U, 0U, 0));
  TEST_ASSERT_FALSE(isIdleTimeoutExpired(29999U, 0U, 30));
  TEST_ASSERT_TRUE(isIdleTimeoutExpired(30000U, 0U, 30));
  TEST_ASSERT_TRUE(isIdleTimeoutExpired(31000U, 0U, 30));

  const uint32_t last = std::numeric_limits<uint32_t>::max() - 9999U;
  TEST_ASSERT_FALSE(isIdleTimeoutExpired(last + 29999U, last, 30));
  TEST_ASSERT_TRUE(isIdleTimeoutExpired(last + 30000U, last, 30));
}

void test_evaluate_display_power_transitions_and_precedence() {
  // Normal dim (30s) -> off (60s) progression
  TEST_ASSERT_EQUAL(DisplayPowerState::ACTIVE, evaluateDisplayPower(29999U, 0U, 30, 60));
  TEST_ASSERT_EQUAL(DisplayPowerState::DIMMED, evaluateDisplayPower(30000U, 0U, 30, 60));
  TEST_ASSERT_EQUAL(DisplayPowerState::DIMMED, evaluateDisplayPower(59999U, 0U, 30, 60));
  TEST_ASSERT_EQUAL(DisplayPowerState::OFF, evaluateDisplayPower(60000U, 0U, 30, 60));

  // off <= dim skips straight to OFF
  TEST_ASSERT_EQUAL(DisplayPowerState::ACTIVE, evaluateDisplayPower(29999U, 0U, 60, 30));
  TEST_ASSERT_EQUAL(DisplayPowerState::OFF, evaluateDisplayPower(30000U, 0U, 60, 30));
  TEST_ASSERT_EQUAL(DisplayPowerState::OFF, evaluateDisplayPower(30000U, 0U, 30, 30));

  // dim == 0 skips dimming and goes straight to OFF
  TEST_ASSERT_EQUAL(DisplayPowerState::ACTIVE, evaluateDisplayPower(59999U, 0U, 0, 60));
  TEST_ASSERT_EQUAL(DisplayPowerState::OFF, evaluateDisplayPower(60000U, 0U, 0, 60));

  // off == 0 dims and never turns off
  TEST_ASSERT_EQUAL(DisplayPowerState::DIMMED, evaluateDisplayPower(600000U, 0U, 15, 0));

  // both 0 stays ACTIVE forever
  TEST_ASSERT_EQUAL(DisplayPowerState::ACTIVE, evaluateDisplayPower(600000U, 0U, 0, 0));
}

void test_format_brightness_and_timeout_labels() {
  char buf[16];

  formatBrightnessLabel(26, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("10%", buf);
  formatBrightnessLabel(64, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("25%", buf);
  formatBrightnessLabel(128, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("50%", buf);
  formatBrightnessLabel(192, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("75%", buf);
  formatBrightnessLabel(255, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("100%", buf);
  formatBrightnessLabel(51, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("20%", buf);

  formatTimeoutLabel(0, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("Off", buf);
  formatTimeoutLabel(15, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("15s", buf);
  formatTimeoutLabel(30, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("30s", buf);
  formatTimeoutLabel(60, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("1m", buf);
  formatTimeoutLabel(300, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("5m", buf);
  formatTimeoutLabel(900, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("15m", buf);
}

void test_cycle_unknown_preset_and_null_format_buffers() {
  TEST_ASSERT_EQUAL_UINT8(BRIGHTNESS_PRESETS[0],
                          cyclePreset(static_cast<uint8_t>(99), BRIGHTNESS_PRESETS, 1));
  char buf[8];
  formatBrightnessLabel(128, nullptr, 0);
  formatBrightnessLabel(128, buf, 0);
  formatTimeoutLabel(30, nullptr, 0);
  formatTimeoutLabel(30, buf, 0);
  formatWifiTimeoutLabel(0, nullptr, 0);
  formatWifiTimeoutLabel(0, buf, 0);
}

void test_wifi_always_on_helpers_and_labels() {
  TEST_ASSERT_TRUE(isWifiAlwaysOn(0));
  TEST_ASSERT_FALSE(isWifiAlwaysOn(180));
  TEST_ASSERT_FALSE(isWifiAlwaysOn(300));
  TEST_ASSERT_FALSE(isWifiAlwaysOn(42));

  TEST_ASSERT_EQUAL_UINT16(0, toggleWifiAlwaysOn(300));
  TEST_ASSERT_EQUAL_UINT16(0, toggleWifiAlwaysOn(180));
  TEST_ASSERT_EQUAL_UINT16(WIFI_TIMEOUT_DEFAULT_SEC, toggleWifiAlwaysOn(0));

  char buf[16];
  formatWifiTimeoutLabel(0, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("Always On", buf);
  formatWifiTimeoutLabel(300, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("5m", buf);
  formatWifiTimeoutLabel(180, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("3m", buf);
}

void test_format_wifi_disconnect_reason() {
  TEST_ASSERT_EQUAL_STRING("", formatWifiDisconnectReason(0));
  TEST_ASSERT_EQUAL_STRING("", formatWifiDisconnectReason(8));
  TEST_ASSERT_EQUAL_STRING("SSID not found", formatWifiDisconnectReason(201));
  TEST_ASSERT_EQUAL_STRING("Auth / wrong pass", formatWifiDisconnectReason(2));
  TEST_ASSERT_EQUAL_STRING("Auth / wrong pass", formatWifiDisconnectReason(15));
  TEST_ASSERT_EQUAL_STRING("Auth / wrong pass", formatWifiDisconnectReason(202));
  TEST_ASSERT_EQUAL_STRING("Auth / wrong pass", formatWifiDisconnectReason(204));
  TEST_ASSERT_EQUAL_STRING("Weak signal / lost", formatWifiDisconnectReason(200));
  TEST_ASSERT_EQUAL_STRING("Assoc / conn failed", formatWifiDisconnectReason(203));
  TEST_ASSERT_EQUAL_STRING("Assoc / conn failed", formatWifiDisconnectReason(205));
  TEST_ASSERT_EQUAL_STRING("Conn failed", formatWifiDisconnectReason(99));
}

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_sanitize_presets_and_defaults);
  RUN_TEST(test_cycle_presets_forward_and_backward_wraparound);
  RUN_TEST(test_compute_dim_brightness);
  RUN_TEST(test_idle_timeout_expiry_and_u32_wraparound);
  RUN_TEST(test_evaluate_display_power_transitions_and_precedence);
  RUN_TEST(test_format_brightness_and_timeout_labels);
  RUN_TEST(test_cycle_unknown_preset_and_null_format_buffers);
  RUN_TEST(test_wifi_always_on_helpers_and_labels);
  RUN_TEST(test_format_wifi_disconnect_reason);
  return UNITY_END();
}
