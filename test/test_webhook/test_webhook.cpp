#include <unity.h>

#include <string>
#include <vector>

#include "webhook_utils.h"

namespace {

void test_parse_http_url_valid_and_invalid() {
  ParsedHttpUrl parsed;
  std::string err;

  TEST_ASSERT_TRUE(parseHttpUrl("http://192.168.1.50:8123/api/webhook/plex?a=1#frag", &parsed, &err));
  TEST_ASSERT_EQUAL_STRING("192.168.1.50", parsed.host.c_str());
  TEST_ASSERT_EQUAL_UINT16(8123, parsed.port);
  TEST_ASSERT_EQUAL_STRING("/api/webhook/plex?a=1", parsed.path.c_str());

  TEST_ASSERT_TRUE(parseHttpUrl("  HTTP://homeassistant.local  ", &parsed, &err));
  TEST_ASSERT_EQUAL_STRING("homeassistant.local", parsed.host.c_str());
  TEST_ASSERT_EQUAL_UINT16(80, parsed.port);
  TEST_ASSERT_EQUAL_STRING("/", parsed.path.c_str());

  TEST_ASSERT_TRUE(parseHttpUrl("http://ha.local?x=1", &parsed, &err));
  TEST_ASSERT_EQUAL_STRING("/?x=1", parsed.path.c_str());

  TEST_ASSERT_FALSE(parseHttpUrl("", &parsed, &err));
  TEST_ASSERT_FALSE(parseHttpUrl("https://192.168.1.10/api", &parsed, &err));
  TEST_ASSERT_EQUAL_STRING("HTTPS unsupported (LAN HTTP)", err.c_str());
  TEST_ASSERT_FALSE(parseHttpUrl("http://192.168.1.10\r\nEvil: 1", &parsed, &err));
  TEST_ASSERT_FALSE(parseHttpUrl("http:///path", &parsed, &err));
  TEST_ASSERT_FALSE(parseHttpUrl("http://192.168.1.10:99999/a", &parsed, &err));
  TEST_ASSERT_FALSE(parseHttpUrl("http://192.168.1.10:0/a", &parsed, &err));
  TEST_ASSERT_FALSE(parseHttpUrl("http://192.168.1.10:abc/a", &parsed, &err));
  TEST_ASSERT_FALSE(parseHttpUrl("ftp://192.168.1.10/a", &parsed, &err));
  TEST_ASSERT_FALSE(parseHttpUrl("http://user@192.168.1.10/a", &parsed, &err));

  std::string tooLong = "http://192.168.1.1/" + std::string(MAX_WEBHOOK_URL_LEN, 'a');
  TEST_ASSERT_FALSE(parseHttpUrl(tooLong, &parsed, &err));
}

void test_method_and_header_validation() {
  std::string method;
  TEST_ASSERT_TRUE(normalizeHttpMethod("", &method));
  TEST_ASSERT_EQUAL_STRING("POST", method.c_str());
  TEST_ASSERT_TRUE(normalizeHttpMethod(" get ", &method));
  TEST_ASSERT_EQUAL_STRING("GET", method.c_str());
  TEST_ASSERT_TRUE(normalizeHttpMethod("Put", &method));
  TEST_ASSERT_EQUAL_STRING("PUT", method.c_str());
  TEST_ASSERT_FALSE(normalizeHttpMethod("DELETE", &method));

  TEST_ASSERT_TRUE(isValidHeaderToken("Authorization", "Bearer abc123"));
  TEST_ASSERT_FALSE(isValidHeaderToken("", "v"));
  TEST_ASSERT_FALSE(isValidHeaderToken("Bad Name", "v"));
  TEST_ASSERT_FALSE(isValidHeaderToken("Bad:Name", "v"));
  TEST_ASSERT_FALSE(isValidHeaderToken("X-Test", "ok\r\ninjected"));
  TEST_ASSERT_FALSE(isValidHeaderToken("X-Test\n", "ok"));
}

void test_build_http11_request() {
  ParsedHttpUrl parsed;
  TEST_ASSERT_TRUE(parseHttpUrl("http://192.168.1.50:8123/api/webhook/plex", &parsed));

  const std::string body = "{\"app\":\"plex\"}";
  const std::string req = buildHttp11Request(parsed, "POST", body, "", {{"X-Key", "1"}});
  TEST_ASSERT_NOT_NULL(strstr(req.c_str(), "POST /api/webhook/plex HTTP/1.1\r\n"));
  TEST_ASSERT_NOT_NULL(strstr(req.c_str(), "Host: 192.168.1.50:8123\r\n"));
  TEST_ASSERT_NOT_NULL(strstr(req.c_str(), "Content-Type: application/json\r\n"));
  TEST_ASSERT_NOT_NULL(strstr(req.c_str(), "Content-Length: 14\r\n"));
  TEST_ASSERT_NOT_NULL(strstr(req.c_str(), "X-Key: 1\r\n"));
  TEST_ASSERT_NOT_NULL(strstr(req.c_str(), "\r\n\r\n{\"app\":\"plex\"}"));

  // Custom Content-Type header should suppress default Content-Type
  const std::string customReq =
      buildHttp11Request(parsed, "POST", "hello", "", {{"content-type", "text/plain"}});
  TEST_ASSERT_NULL(strstr(customReq.c_str(), "Content-Type: application/json"));
  TEST_ASSERT_NOT_NULL(strstr(customReq.c_str(), "content-type: text/plain\r\n"));

  // GET with empty body omits Content-Length
  ParsedHttpUrl getParsed;
  TEST_ASSERT_TRUE(parseHttpUrl("http://ha.local/api/states/media_player.atv", &getParsed));
  const std::string getReq = buildHttp11Request(getParsed, "GET", "", "", {});
  TEST_ASSERT_NOT_NULL(strstr(getReq.c_str(), "Host: ha.local\r\n"));
  TEST_ASSERT_NULL(strstr(getReq.c_str(), "Content-Length:"));
}

void test_parse_http_response_and_chunked() {
  TEST_ASSERT_EQUAL_INT(200, parseHttpStatusCode("HTTP/1.1 200 OK"));
  TEST_ASSERT_EQUAL_INT(404, parseHttpStatusCode("HTTP/1.0 404 Not Found"));
  TEST_ASSERT_EQUAL_INT(-1, parseHttpStatusCode("GARBAGE"));

  std::string decoded;
  TEST_ASSERT_TRUE(decodeChunkedBody("5\r\nhello\r\n6;ext=1\r\n world\r\n0\r\n\r\n", &decoded));
  TEST_ASSERT_EQUAL_STRING("hello world", decoded.c_str());
  TEST_ASSERT_FALSE(decodeChunkedBody("5\r\nhi", &decoded));

  ParsedHttpResponse resp;
  TEST_ASSERT_TRUE(parseHttpResponse(
      "HTTP/1.1 201 Created\r\nContent-Type: text/plain\r\n\r\nok!", &resp));
  TEST_ASSERT_EQUAL_INT(201, resp.statusCode);
  TEST_ASSERT_FALSE(resp.chunked);
  TEST_ASSERT_EQUAL_STRING("ok!", resp.body.c_str());

  TEST_ASSERT_TRUE(parseHttpResponse(
      "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n4\r\ntest\r\n0\r\n\r\n", &resp));
  TEST_ASSERT_EQUAL_INT(200, resp.statusCode);
  TEST_ASSERT_TRUE(resp.chunked);
  TEST_ASSERT_EQUAL_STRING("test", resp.body.c_str());
}

void test_parse_now_playing_and_format_status() {
  std::string summary;

  // Home Assistant media_player state
  TEST_ASSERT_TRUE(parseNowPlayingJson(
      "{\"state\":\"playing\",\"attributes\":{\"media_title\":\"Severance\xE2\x80\x99s Ep\",\"media_artist\":\"Apple TV+\"}}",
      &summary));
  TEST_ASSERT_EQUAL_STRING("Severance's Ep - Apple TV+", summary.c_str());

  // Flat pyatv bridge paused state
  TEST_ASSERT_TRUE(parseNowPlayingJson(
      R"({"state":"paused","app":"Plex","title":"Dune"})", &summary));
  TEST_ASSERT_EQUAL_STRING("Paused: Plex: Dune", summary.c_str());

  // Idle / off / unavailable return false
  TEST_ASSERT_FALSE(parseNowPlayingJson(R"({"state":"idle","title":"Ignored"})", &summary));
  TEST_ASSERT_FALSE(parseNowPlayingJson(R"({"state":"off"})", &summary));
  TEST_ASSERT_FALSE(parseNowPlayingJson(R"({"state":"unavailable"})", &summary));
  TEST_ASSERT_FALSE(parseNowPlayingJson("not json", &summary));

  // Truncation to MAX_NOW_PLAYING_LEN
  const std::string longJson =
      R"({"state":"playing","now_playing":"This is a very long movie title that exceeds forty characters easily"})";
  TEST_ASSERT_TRUE(parseNowPlayingJson(longJson, &summary));
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(MAX_NOW_PLAYING_LEN, summary.size());

  char status[40];
  formatWebhookStatus(200, "Plex", nullptr, status, sizeof(status));
  TEST_ASSERT_EQUAL_STRING("HTTP 200: Plex", status);
  formatWebhookStatus(-1, "Plex", "Wi-Fi Off", status, sizeof(status));
  TEST_ASSERT_EQUAL_STRING("Wi-Fi Off: Plex", status);
  formatWebhookStatus(-1, "Plex", nullptr, status, sizeof(status));
  TEST_ASSERT_EQUAL_STRING("Err: Plex", status);
}

void test_parse_http_url_error_and_default_path_edges() {
  ParsedHttpUrl parsed;
  std::string err;

  TEST_ASSERT_FALSE(parseHttpUrl("http://", &parsed, &err));
  TEST_ASSERT_EQUAL_STRING("Missing host", err.c_str());

  TEST_ASSERT_TRUE(parseHttpUrl("http://host.local:8080", &parsed, &err));
  TEST_ASSERT_EQUAL_STRING("host.local", parsed.host.c_str());
  TEST_ASSERT_EQUAL_UINT16(8080, parsed.port);
  TEST_ASSERT_EQUAL_STRING("/", parsed.path.c_str());

  TEST_ASSERT_FALSE(parseHttpUrl("http://host.local:/path", &parsed, &err));
  TEST_ASSERT_EQUAL_STRING("Invalid port", err.c_str());
  TEST_ASSERT_FALSE(parseHttpUrl("http://host.local:123456/path", &parsed, &err));
  TEST_ASSERT_EQUAL_STRING("Invalid port", err.c_str());

  TEST_ASSERT_FALSE(parseHttpUrl("http://:80/path", &parsed, &err));
  TEST_ASSERT_EQUAL_STRING("Missing host", err.c_str());
  TEST_ASSERT_FALSE(parseHttpUrl("http://bad host/path", &parsed, &err));
  TEST_ASSERT_EQUAL_STRING("Invalid host", err.c_str());

  TEST_ASSERT_FALSE(webhook_detail::equalsCi("abc", "abd"));
  TEST_ASSERT_EQUAL_STRING("abcde", webhook_detail::sanitizeAsciiSingleLine("abcdefgh", 5).c_str());
}

void test_build_request_and_parse_http_response_edges() {
  ParsedHttpUrl parsed;
  TEST_ASSERT_TRUE(parseHttpUrl("http://192.168.1.50:8123/api/test", &parsed));

  const std::string req = buildHttp11Request(parsed, "HACK", "hi", "text/plain", {});
  TEST_ASSERT_NOT_NULL(strstr(req.c_str(), "POST /api/test HTTP/1.1\r\n"));
  TEST_ASSERT_NOT_NULL(strstr(req.c_str(), "Content-Type: text/plain\r\n"));

  TEST_ASSERT_EQUAL_INT(-1, parseHttpStatusCode("HTTP/1.1"));
  TEST_ASSERT_EQUAL_INT(-1, parseHttpStatusCode("HTTP/1.1 ABC OK"));

  std::string decoded;
  TEST_ASSERT_FALSE(decodeChunkedBody("0\r\n\r\n", nullptr));
  TEST_ASSERT_TRUE(decodeChunkedBody("a\n0123456789\n0\n\n", &decoded));
  TEST_ASSERT_EQUAL_STRING("0123456789", decoded.c_str());
  TEST_ASSERT_FALSE(decodeChunkedBody("5", &decoded));
  TEST_ASSERT_FALSE(decodeChunkedBody("\r\n", &decoded));
  TEST_ASSERT_FALSE(decodeChunkedBody("g\r\n", &decoded));
  TEST_ASSERT_FALSE(decodeChunkedBody("ffffff\r\n", &decoded));
  TEST_ASSERT_FALSE(decodeChunkedBody("1\r\naX0\r\n\r\n", &decoded));
  TEST_ASSERT_FALSE(decodeChunkedBody("1\r\na\r\n", &decoded));

  ParsedHttpResponse resp;
  TEST_ASSERT_FALSE(parseHttpResponse("HTTP/1.1 200 OK\r\n\r\n", nullptr));
  TEST_ASSERT_FALSE(parseHttpResponse("", &resp));
  TEST_ASSERT_FALSE(parseHttpResponse("HTTP/1.1 200 OK", &resp));
  TEST_ASSERT_FALSE(parseHttpResponse("HTTP/1.1 ABC OK\r\n\r\n", &resp));
  TEST_ASSERT_TRUE(parseHttpResponse("HTTP/1.1 200 OK\r\nNoColonLine\nX-A: 1\n\nbody", &resp));
  TEST_ASSERT_EQUAL_INT(200, resp.statusCode);
  TEST_ASSERT_EQUAL_STRING("body", resp.body.c_str());
  TEST_ASSERT_FALSE(parseHttpResponse(
      "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nbadchunk", &resp));
}

void test_now_playing_all_fallback_branches() {
  std::string summary;
  TEST_ASSERT_FALSE(parseNowPlayingJson(R"({"state":"playing"})", nullptr));
  TEST_ASSERT_FALSE(parseNowPlayingJson("", &summary));

  TEST_ASSERT_TRUE(parseNowPlayingJson(R"({"attributes":{"app_name":"Plex"}})", &summary));
  TEST_ASSERT_EQUAL_STRING("Plex", summary.c_str());

  TEST_ASSERT_TRUE(parseNowPlayingJson(R"({"title":"Song","artist":"Band"})", &summary));
  TEST_ASSERT_EQUAL_STRING("Song - Band", summary.c_str());

  TEST_ASSERT_TRUE(parseNowPlayingJson(R"({"title":"Only Title"})", &summary));
  TEST_ASSERT_EQUAL_STRING("Only Title", summary.c_str());

  TEST_ASSERT_TRUE(parseNowPlayingJson(R"({"text":"Playing TV"})", &summary));
  TEST_ASSERT_EQUAL_STRING("Playing TV", summary.c_str());

  TEST_ASSERT_FALSE(parseNowPlayingJson(R"({"state":"playing"})", &summary));
  TEST_ASSERT_FALSE(parseNowPlayingJson(R"({"state":"playing","title":"\r\n"})", &summary));
}

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_parse_http_url_valid_and_invalid);
  RUN_TEST(test_method_and_header_validation);
  RUN_TEST(test_build_http11_request);
  RUN_TEST(test_parse_http_response_and_chunked);
  RUN_TEST(test_parse_now_playing_and_format_status);
  RUN_TEST(test_parse_http_url_error_and_default_path_edges);
  RUN_TEST(test_build_request_and_parse_http_response_edges);
  RUN_TEST(test_now_playing_all_fallback_branches);
  return UNITY_END();
}
