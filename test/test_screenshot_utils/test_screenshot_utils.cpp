#include <unity.h>

#include <cstring>
#include <string>
#include <vector>

#include "screenshot_utils.h"

namespace {

void test_crc32_known_vector() {
  const char* sample = "123456789";
  const uint8_t* bytes = reinterpret_cast<const uint8_t*>(sample);
  const size_t len = std::strlen(sample);

  uint32_t single = screenshotCrc32Init();
  single = screenshotCrc32Update(single, bytes, len);
  single = screenshotCrc32Finalize(single);
  TEST_ASSERT_EQUAL_HEX32(0xCBF43926u, single);

  uint32_t chunked = screenshotCrc32Init();
  chunked = screenshotCrc32Update(chunked, bytes, 4);
  chunked = screenshotCrc32Update(chunked, bytes + 4, len - 4);
  chunked = screenshotCrc32Finalize(chunked);
  TEST_ASSERT_EQUAL_HEX32(0xCBF43926u, chunked);
}

void test_parse_serial_commands() {
  TEST_ASSERT_EQUAL(SerialCommandKind::PING, parseSerialCommand("CPA:PING").kind);
  TEST_ASSERT_EQUAL(SerialCommandKind::PING, parseSerialCommand("  CPA:ping \r\n").kind);
  TEST_ASSERT_EQUAL(SerialCommandKind::SCREENSHOT, parseSerialCommand("CPA:SCREENSHOT").kind);
  TEST_ASSERT_EQUAL(SerialCommandKind::SCREENSHOT, parseSerialCommand("CPA:screenshot\n").kind);

  const struct {
    const char* line;
    SerialScreenTarget expected;
  } cases[] = {
      {"CPA:SCREEN launcher", SerialScreenTarget::LAUNCHER},
      {"CPA:SCREEN REMOTE", SerialScreenTarget::REMOTE},
      {"CPA:SCREEN ble", SerialScreenTarget::BLE},
      {"CPA:SCREEN ble_type", SerialScreenTarget::BLE_TYPE},
      {"CPA:SCREEN Settings", SerialScreenTarget::SETTINGS},
      {"CPA:SCREEN wifi", SerialScreenTarget::WIFI},
      {"CPA:SCREEN wifi_manual", SerialScreenTarget::WIFI_MANUAL},
      {"CPA:SCREEN ir_learn", SerialScreenTarget::IR_LEARN},
  };
  for (const auto& c : cases) {
    const SerialCommand cmd = parseSerialCommand(c.line);
    TEST_ASSERT_EQUAL(SerialCommandKind::SET_SCREEN, cmd.kind);
    TEST_ASSERT_EQUAL(c.expected, cmd.screen);
  }

  const SerialCommand devCmd = parseSerialCommand("CPA:SCREEN device 2");
  TEST_ASSERT_EQUAL(SerialCommandKind::SET_SCREEN, devCmd.kind);
  TEST_ASSERT_EQUAL(SerialScreenTarget::DEVICE_INDEX, devCmd.screen);
  TEST_ASSERT_EQUAL_UINT32(2u, static_cast<uint32_t>(devCmd.deviceIndex));

  TEST_ASSERT_EQUAL(SerialCommandKind::INVALID, parseSerialCommand("CPA:SCREEN bogus").kind);
  TEST_ASSERT_EQUAL(SerialCommandKind::INVALID, parseSerialCommand("CPA:SCREEN device abc").kind);
  TEST_ASSERT_EQUAL(SerialCommandKind::INVALID, parseSerialCommand("CPA:FOO").kind);
  TEST_ASSERT_EQUAL(SerialCommandKind::INVALID, parseSerialCommand("CPA:   ").kind);
  TEST_ASSERT_EQUAL(SerialCommandKind::NONE, parseSerialCommand("hello world").kind);
  TEST_ASSERT_EQUAL(SerialCommandKind::NONE, parseSerialCommand("cpa:ping").kind);
}

void test_serial_mux_cpa_commands_and_noise() {
  SerialMux mux;
  const std::string stream = "random noise\r\nCPA:PING\r\nfoo\nCPA:SCREEN ir_learn\nCPA:SCREENSHOT\n";
  std::vector<std::string> commands;
  std::string forwarded;

  for (unsigned char c : stream) {
    const SerialMuxResult res = mux.feed(c);
    if (res.forwardToImprov) {
      forwarded.push_back(static_cast<char>(c));
    }
    if (res.hasCommand) {
      commands.push_back(res.commandLine);
    }
  }

  TEST_ASSERT_TRUE(forwarded.empty());
  TEST_ASSERT_EQUAL_UINT32(3u, static_cast<uint32_t>(commands.size()));
  TEST_ASSERT_EQUAL_STRING("CPA:PING", commands[0].c_str());
  TEST_ASSERT_EQUAL_STRING("CPA:SCREEN ir_learn", commands[1].c_str());
  TEST_ASSERT_EQUAL_STRING("CPA:SCREENSHOT", commands[2].c_str());
}

void test_serial_mux_improv_packet_isolation() {
  SerialMux mux;
  const std::string payload = "CPA:SCREENSHOT\n";
  std::vector<uint8_t> packet;
  const char header[] = "IMPROV";
  packet.insert(packet.end(), header, header + 6);
  packet.push_back(0x01u);  // version
  packet.push_back(0x03u);  // TYPE_RPC
  packet.push_back(static_cast<uint8_t>(payload.size()));
  packet.insert(packet.end(), payload.begin(), payload.end());
  packet.push_back(0x55u);  // checksum byte

  std::vector<uint8_t> forwarded;
  std::vector<std::string> commands;

  for (uint8_t b : packet) {
    const SerialMuxResult res = mux.feed(b);
    if (res.forwardToImprov) {
      forwarded.push_back(b);
    }
    if (res.hasCommand) {
      commands.push_back(res.commandLine);
    }
  }

  TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(packet.size()),
                           static_cast<uint32_t>(forwarded.size()));
  TEST_ASSERT_EQUAL_UINT8_ARRAY(packet.data(), forwarded.data(), packet.size());
  TEST_ASSERT_EQUAL_UINT32(0u, static_cast<uint32_t>(commands.size()));

  const std::string followUp = "CPA:PING\n";
  for (unsigned char c : followUp) {
    const SerialMuxResult res = mux.feed(c);
    TEST_ASSERT_FALSE(res.forwardToImprov);
    if (res.hasCommand) {
      commands.push_back(res.commandLine);
    }
  }

  TEST_ASSERT_EQUAL_UINT32(1u, static_cast<uint32_t>(commands.size()));
  TEST_ASSERT_EQUAL_STRING("CPA:PING", commands[0].c_str());
}

void test_serial_mux_aborted_improv_header_recovery() {
  SerialMux mux;
  const std::string stream = "ICPA:PING\n";
  std::vector<uint8_t> forwarded;
  std::vector<std::string> commands;

  for (unsigned char c : stream) {
    const SerialMuxResult res = mux.feed(c);
    if (res.forwardToImprov) {
      forwarded.push_back(c);
    }
    if (res.hasCommand) {
      commands.push_back(res.commandLine);
    }
  }

  TEST_ASSERT_EQUAL_UINT32(2u, static_cast<uint32_t>(forwarded.size()));
  TEST_ASSERT_EQUAL_UINT8('I', forwarded[0]);
  TEST_ASSERT_EQUAL_UINT8('C', forwarded[1]);
  TEST_ASSERT_EQUAL_UINT32(1u, static_cast<uint32_t>(commands.size()));
  TEST_ASSERT_EQUAL_STRING("CPA:PING", commands[0].c_str());
}

void test_guards_overflow_and_mux_edges() {
  const uint32_t init = screenshotCrc32Init();
  TEST_ASSERT_EQUAL_HEX32(init, screenshotCrc32Update(init, nullptr, 10));

  size_t idx = 0;
  TEST_ASSERT_FALSE(screenshot_detail::parseNonNegativeIndex("", &idx));
  TEST_ASSERT_FALSE(screenshot_detail::parseNonNegativeIndex("1", nullptr));
  TEST_ASSERT_FALSE(
      screenshot_detail::parseNonNegativeIndex("999999999999999999999999999999", &idx));

  SerialMux mux;
  const std::string abortedRestart = "IMI";
  std::vector<uint8_t> forwarded;
  for (unsigned char c : abortedRestart) {
    const SerialMuxResult res = mux.feed(c);
    if (res.forwardToImprov) {
      forwarded.push_back(c);
    }
    TEST_ASSERT_FALSE(res.hasCommand);
  }
  TEST_ASSERT_EQUAL_UINT32(3u, static_cast<uint32_t>(forwarded.size()));

  // Reset mux state with a newline, then feed an oversized CPA: line
  mux.feed('\n');
  const std::string tooLong = "CPA:" + std::string(SCREENSHOT_CMD_MAX_LEN + 5, 'A') + "\n";
  bool sawCmd = false;
  for (unsigned char c : tooLong) {
    if (mux.feed(c).hasCommand) {
      sawCmd = true;
    }
  }
  TEST_ASSERT_FALSE(sawCmd);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_crc32_known_vector);
  RUN_TEST(test_parse_serial_commands);
  RUN_TEST(test_serial_mux_cpa_commands_and_noise);
  RUN_TEST(test_serial_mux_improv_packet_isolation);
  RUN_TEST(test_serial_mux_aborted_improv_header_recovery);
  RUN_TEST(test_guards_overflow_and_mux_edges);
  return UNITY_END();
}
