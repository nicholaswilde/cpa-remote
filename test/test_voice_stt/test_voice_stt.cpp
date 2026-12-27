#include <unity.h>

#include <stdint.h>
#include <string>

#include "voice_stt_utils.h"

namespace {

uint32_t readLe32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

uint16_t readLe16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

void test_streaming_wav_header() {
  uint8_t hdr[44] = {};
  buildStreamingWavHeader(hdr, 16000, 1, 16);

  TEST_ASSERT_EQUAL_MEMORY("RIFF", hdr, 4);
  TEST_ASSERT_EQUAL_HEX32(0xFFFFFFFFU, readLe32(hdr + 4));
  TEST_ASSERT_EQUAL_MEMORY("WAVEfmt ", hdr + 8, 8);
  TEST_ASSERT_EQUAL_UINT32(16U, readLe32(hdr + 16));
  TEST_ASSERT_EQUAL_UINT16(1U, readLe16(hdr + 20));
  TEST_ASSERT_EQUAL_UINT16(1U, readLe16(hdr + 22));
  TEST_ASSERT_EQUAL_UINT32(16000U, readLe32(hdr + 24));
  TEST_ASSERT_EQUAL_UINT32(32000U, readLe32(hdr + 28));
  TEST_ASSERT_EQUAL_UINT16(2U, readLe16(hdr + 32));
  TEST_ASSERT_EQUAL_UINT16(16U, readLe16(hdr + 34));
  TEST_ASSERT_EQUAL_MEMORY("data", hdr + 36, 4);
  TEST_ASSERT_EQUAL_HEX32(0xFFFFFFFFU, readLe32(hdr + 40));
}

void test_stt_request_headers_and_multipart() {
  ParsedHttpUrl parsed;
  TEST_ASSERT_TRUE(parseHttpUrl("http://192.168.1.50:8080/inference", &parsed));

  const std::string hdrs = buildSttRequestHeaders(parsed, "Bearer tok123");
  TEST_ASSERT_NOT_NULL(strstr(hdrs.c_str(), "POST /inference HTTP/1.1\r\n"));
  TEST_ASSERT_NOT_NULL(strstr(hdrs.c_str(), "Host: 192.168.1.50:8080\r\n"));
  TEST_ASSERT_NOT_NULL(strstr(hdrs.c_str(), "Transfer-Encoding: chunked\r\n"));
  TEST_ASSERT_NOT_NULL(strstr(hdrs.c_str(), "multipart/form-data; boundary="));
  TEST_ASSERT_NOT_NULL(strstr(hdrs.c_str(), "Authorization: Bearer tok123\r\n"));

  // CRLF injection in authHeader must be omitted
  const std::string badAuth = buildSttRequestHeaders(parsed, "Bearer x\r\nEvil: 1");
  TEST_ASSERT_NULL(strstr(badAuth.c_str(), "Authorization:"));

  const std::string prefix = buildSttMultipartPrefix("");
  TEST_ASSERT_NOT_NULL(strstr(prefix.c_str(), VOICE_DEFAULT_MODEL));
  TEST_ASSERT_NOT_NULL(strstr(prefix.c_str(), "filename=\"voice.wav\""));
  TEST_ASSERT_EQUAL_MEMORY("RIFF", prefix.data() + prefix.size() - 44, 4);

  const std::string suffix = buildSttMultipartSuffix();
  TEST_ASSERT_NOT_NULL(strstr(suffix.c_str(), VOICE_MULTIPART_BOUNDARY));
  TEST_ASSERT_NOT_NULL(strstr(suffix.c_str(), "--\r\n"));

  char chunkHdr[16];
  const size_t n = formatHttpChunkHeader(1024, chunkHdr, sizeof(chunkHdr));
  TEST_ASSERT_EQUAL_STRING("400\r\n", chunkHdr);
  TEST_ASSERT_EQUAL_UINT32(5, n);
}

void test_pcm_level_pct() {
  int16_t silence[16] = {};
  TEST_ASSERT_EQUAL_UINT8(0, computePcmLevelPct(silence, 16));
  TEST_ASSERT_EQUAL_UINT8(0, computePcmLevelPct(nullptr, 16));

  int16_t loud[16];
  for (size_t i = 0; i < 16; ++i) {
    loud[i] = (i % 2 == 0) ? 20000 : -20000;
  }
  TEST_ASSERT_EQUAL_UINT8(100, computePcmLevelPct(loud, 16));

  int16_t mid[16];
  for (size_t i = 0; i < 16; ++i) {
    mid[i] = 6000;
  }
  const uint8_t pct = computePcmLevelPct(mid, 16);
  TEST_ASSERT_GREATER_THAN_UINT8(20, pct);
  TEST_ASSERT_LESS_THAN_UINT8(80, pct);
}

void test_sanitize_and_parse_stt_response() {
  TEST_ASSERT_EQUAL_STRING(
      "\"It's Dune - Part Two\"...",
      sanitizeSttTranscript("  \xE2\x80\x9CIt\xE2\x80\x99s\tDune \xE2\x80\x94 Part Two\xE2\x80\x9D\xE2\x80\xA6 \n")
          .c_str());

  TEST_ASSERT_TRUE(sanitizeSttTranscript("[BLANK_AUDIO]").empty());
  TEST_ASSERT_TRUE(sanitizeSttTranscript(" (Silence) ").empty());
  TEST_ASSERT_TRUE(sanitizeSttTranscript("[music]").empty());

  const std::string longText(400, 'a');
  TEST_ASSERT_EQUAL_UINT32(MAX_BLE_TYPE_TEXT_LEN, sanitizeSttTranscript(longText).size());

  std::string transcript;
  std::string err;
  TEST_ASSERT_TRUE(parseSttResponseBody(200, R"({"text":" Severance "})", &transcript, &err));
  TEST_ASSERT_EQUAL_STRING("Severance", transcript.c_str());

  TEST_ASSERT_TRUE(parseSttResponseBody(200, R"({"transcript":"Andor"})", &transcript, &err));
  TEST_ASSERT_EQUAL_STRING("Andor", transcript.c_str());

  TEST_ASSERT_TRUE(parseSttResponseBody(200, R"({"result":"Silo"})", &transcript, &err));
  TEST_ASSERT_EQUAL_STRING("Silo", transcript.c_str());

  TEST_ASSERT_TRUE(parseSttResponseBody(200, "  plain text query\n", &transcript, &err));
  TEST_ASSERT_EQUAL_STRING("plain text query", transcript.c_str());

  TEST_ASSERT_FALSE(parseSttResponseBody(500, "boom", &transcript, &err));
  TEST_ASSERT_EQUAL_STRING("HTTP 500", err.c_str());

  TEST_ASSERT_FALSE(parseSttResponseBody(200, R"({"text":"[BLANK_AUDIO]"})", &transcript, &err));
  TEST_ASSERT_EQUAL_STRING("No speech", err.c_str());
}

void test_voice_stt_null_and_error_guards() {
  buildStreamingWavHeader(nullptr, 16000, 1, 16);

  const std::string customModel = buildSttMultipartPrefix("whisper-large-v3");
  TEST_ASSERT_NOT_NULL(strstr(customModel.c_str(), "whisper-large-v3"));
  const std::string badModel = buildSttMultipartPrefix("bad\nmodel");
  TEST_ASSERT_NOT_NULL(strstr(badModel.c_str(), VOICE_DEFAULT_MODEL));

  char buf[8];
  TEST_ASSERT_EQUAL_UINT32(0, formatHttpChunkHeader(16, nullptr, 0));
  TEST_ASSERT_EQUAL_UINT32(0, formatHttpChunkHeader(16, buf, 0));

  TEST_ASSERT_TRUE(sanitizeSttTranscript("   \r\n\t  ").empty());

  std::string transcript;
  std::string err;
  TEST_ASSERT_FALSE(parseSttResponseBody(0, "", &transcript, &err));
  TEST_ASSERT_EQUAL_STRING("Bad HTTP", err.c_str());
}

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_streaming_wav_header);
  RUN_TEST(test_stt_request_headers_and_multipart);
  RUN_TEST(test_pcm_level_pct);
  RUN_TEST(test_sanitize_and_parse_stt_response);
  RUN_TEST(test_voice_stt_null_and_error_guards);
  return UNITY_END();
}
