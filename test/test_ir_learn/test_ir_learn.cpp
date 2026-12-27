#include <unity.h>

#include <string>
#include <vector>

#include "config_loader.h"
#include "ir_learn_utils.h"

namespace {

void assertRoundTrip(IrProtocol proto, uint64_t value, uint16_t bits, const char* expectedFlipper) {
  CapturedIrSignal sig;
  TEST_ASSERT_TRUE(encodeDecodedToFlipper(proto, value, bits, &sig));
  TEST_ASSERT_TRUE(sig.isParsed);
  TEST_ASSERT_EQUAL_STRING(expectedFlipper, sig.flipperProtocol.c_str());

  sig.name = "TestBtn";
  sig.key = 't';
  const std::string text = serializeFlipperIrFile({sig});
  Device dev;
  TEST_ASSERT_TRUE(parseFlipperIrText(text.c_str(), "/remotes/rt.ir", &dev));
  TEST_ASSERT_EQUAL_UINT(1, dev.commands.size());
  TEST_ASSERT_EQUAL(proto, dev.commands[0].protocol);
  TEST_ASSERT_EQUAL_UINT16(bits, dev.commands[0].bits);
  TEST_ASSERT_EQUAL_UINT64(value, dev.commands[0].code);
  TEST_ASSERT_EQUAL_CHAR('t', dev.commands[0].key);
}

void test_encode_and_roundtrip_all_protocols() {
  assertRoundTrip(IrProtocol::NEC, 0x20DF10EFULL, 32, "NEC");
  assertRoundTrip(IrProtocol::NEC, 0x20801040ULL, 32, "NECext");
  assertRoundTrip(IrProtocol::SAMSUNG, 0xE0E040BFULL, 32, "Samsung32");
  assertRoundTrip(IrProtocol::SONY, 0xA90ULL, 12, "SIRC");
  assertRoundTrip(IrProtocol::SONY, 0x5409ULL, 15, "SIRC15");
  assertRoundTrip(IrProtocol::SONY, 0xA8B90ULL, 20, "SIRC20");
  assertRoundTrip(IrProtocol::LG, 0x0400088ULL, 28, "LG");
  assertRoundTrip(IrProtocol::RC5, 0x00CULL, 12, "RC5");
  assertRoundTrip(IrProtocol::RC5, 0x1045ULL, 13, "RC5X");
  assertRoundTrip(IrProtocol::RC6, 0x040CULL, 20, "RC6");
  assertRoundTrip(IrProtocol::PANASONIC, 0x40040538BC81ULL, 48, "Kaseikyo");
  assertRoundTrip(IrProtocol::JVC, 0xC0E8ULL, 16, "JVC");
  assertRoundTrip(IrProtocol::DENON, 0x1210ULL, 15, "Denon");
  assertRoundTrip(IrProtocol::SHARP, 0x41A2ULL, 15, "Sharp");
}

void test_raw_fallback_and_edge_cases() {
  CapturedIrSignal sig;
  // NECext with b3 == 0 and non-inverted command falls back to RAW
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::NEC, 0x20801000ULL, 32, &sig));
  // Bad LG checksum falls back to RAW
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::LG, 0x0400089ULL, 28, &sig));
  // Bad Panasonic checksum falls back to RAW
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::PANASONIC, 0x40040538BC82ULL, 48, &sig));
  // RC6 36-bit MCE falls back to RAW
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::RC6, 0x800F040CULL, 36, &sig));

  const uint16_t timings[] = {9000, 4500, 0, 560, 1690};
  TEST_ASSERT_TRUE(buildRawCapturedSignal(timings, 5, 38000, &sig));
  TEST_ASSERT_FALSE(sig.isParsed);
  TEST_ASSERT_EQUAL_UINT(4, sig.rawData.size());
  TEST_ASSERT_EQUAL_STRING("RAW (4t)", sig.summary.c_str());

  sig.name = "RawBtn";
  IrCommand cmd;
  TEST_ASSERT_TRUE(capturedSignalToIrCommand(sig, &cmd));
  TEST_ASSERT_EQUAL(IrProtocol::RAW, cmd.protocol);
  TEST_ASSERT_EQUAL_UINT(4, cmd.rawData.size());
}

void test_build_learned_remote_path() {
  std::string out;
  TEST_ASSERT_TRUE(buildLearnedRemotePath("Bedroom TV!", &out));
  TEST_ASSERT_EQUAL_STRING("/remotes/bedroom_tv.ir", out.c_str());

  TEST_ASSERT_TRUE(buildLearnedRemotePath("LG-OLED 2025", &out));
  TEST_ASSERT_EQUAL_STRING("/remotes/lg-oled_2025.ir", out.c_str());

  TEST_ASSERT_TRUE(buildLearnedRemotePath("../Evil Name", &out));
  TEST_ASSERT_EQUAL_STRING("/remotes/evil_name.ir", out.c_str());

  TEST_ASSERT_FALSE(buildLearnedRemotePath("!!!", &out));
  TEST_ASSERT_FALSE(buildLearnedRemotePath("", &out));
}

void test_validation_guards_and_path_truncation() {
  CapturedIrSignal sig;
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::NEC, 0x20DF10EFULL, 32, nullptr));
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::NEC, 0x20DF10EFULL, 16, &sig));
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::SAMSUNG, 0xE0E040BFULL, 16, &sig));
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::SAMSUNG, 0xE0E040BEULL, 32, &sig));
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::SONY, 0xA90ULL, 16, &sig));
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::LG, 0x0400088ULL, 32, &sig));
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::RC5, 0x00CULL, 16, &sig));
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::PANASONIC, 0x40040538BC81ULL, 32, &sig));
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::PANASONIC, 0x40040538BC81ULL ^ (1ULL << 24),
                                           48, &sig));
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::JVC, 0xC0E8ULL, 32, &sig));
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::DENON, 0x1210ULL, 16, &sig));
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::DENON, 0x1211ULL, 15, &sig));
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::SHARP, 0x41A2ULL, 16, &sig));
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::SHARP, 0x41A0ULL, 15, &sig));
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(IrProtocol::RAW, 0, 0, &sig));
  TEST_ASSERT_FALSE(encodeDecodedToFlipper(static_cast<IrProtocol>(99), 0, 0, &sig));

  TEST_ASSERT_FALSE(buildRawCapturedSignal(nullptr, 0, 38000, &sig));
  const uint16_t zeros[] = {0, 0};
  TEST_ASSERT_FALSE(buildRawCapturedSignal(zeros, 2, 38000, &sig));

  TEST_ASSERT_FALSE(buildLearnedRemotePath("tv", nullptr));
  std::string out;
  TEST_ASSERT_TRUE(
      buildLearnedRemotePath("a_very_long_remote_device_name_exceeding_32_chars", &out));
  TEST_ASSERT_EQUAL_STRING("/remotes/a_very_long_remote_device_name_e.ir", out.c_str());
  TEST_ASSERT_TRUE(buildLearnedRemotePath("living_room---", &out));
  TEST_ASSERT_EQUAL_STRING("/remotes/living_room.ir", out.c_str());

  IrCommand cmd;
  TEST_ASSERT_FALSE(capturedSignalToIrCommand(sig, nullptr));
  CapturedIrSignal emptyRaw;
  emptyRaw.isParsed = false;
  TEST_ASSERT_FALSE(capturedSignalToIrCommand(emptyRaw, &cmd));
}

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_encode_and_roundtrip_all_protocols);
  RUN_TEST(test_raw_fallback_and_edge_cases);
  RUN_TEST(test_build_learned_remote_path);
  RUN_TEST(test_validation_guards_and_path_truncation);
  return UNITY_END();
}
