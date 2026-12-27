#include <unity.h>

#include <string>
#include <vector>

#include "ha_utils.h"

namespace {

void test_normalize_ha_url_and_token() {
  std::string out;
  std::string err;

  TEST_ASSERT_TRUE(normalizeHaBaseUrl("  http://192.168.1.50:8123///  ", &out, &err));
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50:8123", out.c_str());

  TEST_ASSERT_FALSE(normalizeHaBaseUrl("", &out, &err));
  TEST_ASSERT_FALSE(normalizeHaBaseUrl("https://192.168.1.50:8123", &out, &err));
  TEST_ASSERT_FALSE(normalizeHaBaseUrl("http://192.168.1.50:8123\r\nBad: 1", &out, &err));
  const std::string longUrl = "http://192.168.1.50/" + std::string(MAX_HA_URL_LEN, 'a');
  TEST_ASSERT_FALSE(normalizeHaBaseUrl(longUrl, &out, &err));

  // Empty token allowed (clears saved token)
  TEST_ASSERT_TRUE(sanitizeHaToken("   ", &out, &err));
  TEST_ASSERT_TRUE(out.empty());

  // Strips accidental Bearer prefix and accepts long synthetic JWT (>200 chars)
  const std::string longJwt = "testjwt." + std::string(240, 'x');
  TEST_ASSERT_TRUE(sanitizeHaToken("  Bearer  " + longJwt + "  ", &out, &err));
  TEST_ASSERT_EQUAL_STRING(longJwt.c_str(), out.c_str());

  // Rejects control chars and oversized tokens
  TEST_ASSERT_FALSE(sanitizeHaToken("tok\r\ninjected", &out, &err));
  TEST_ASSERT_FALSE(sanitizeHaToken(std::string(MAX_HA_TOKEN_LEN + 1, 'x'), &out, &err));

  // Auth header formatting
  TEST_ASSERT_EQUAL_STRING("", formatHaAuthHeader("   ").c_str());
  TEST_ASSERT_EQUAL_STRING("Bearer abc123", formatHaAuthHeader("abc123").c_str());
  TEST_ASSERT_EQUAL_STRING("Bearer abc123", formatHaAuthHeader("bearer abc123").c_str());
}

void test_identifiers_entities_and_origin() {
  std::string out;
  TEST_ASSERT_TRUE(isValidHaIdentifier("  Light  ", &out));
  TEST_ASSERT_EQUAL_STRING("light", out.c_str());
  TEST_ASSERT_TRUE(isValidHaIdentifier("turn_on_2", &out));
  TEST_ASSERT_FALSE(isValidHaIdentifier(""));
  TEST_ASSERT_FALSE(isValidHaIdentifier("bad-name"));
  TEST_ASSERT_FALSE(isValidHaIdentifier("a/b"));

  TEST_ASSERT_TRUE(normalizeHaEntityId("  Light.Living_Room_1 ", &out));
  TEST_ASSERT_EQUAL_STRING("light.living_room_1", out.c_str());
  TEST_ASSERT_FALSE(normalizeHaEntityId("light"));
  TEST_ASSERT_FALSE(normalizeHaEntityId("light.a.b"));
  TEST_ASSERT_FALSE(normalizeHaEntityId(".living_room"));
  TEST_ASSERT_FALSE(normalizeHaEntityId("light."));

  TEST_ASSERT_EQUAL_STRING("light", extractHaDomainFromEntityId("Light.Lamp").c_str());
  TEST_ASSERT_EQUAL_STRING("", extractHaDomainFromEntityId("invalid").c_str());

  TEST_ASSERT_TRUE(isSameHttpOrigin("http://192.168.1.50:8123/api/states/media_player.atv",
                                    "http://192.168.1.50:8123"));
  TEST_ASSERT_TRUE(isSameHttpOrigin("http://HA.LOCAL/api/states/light.desk", "http://ha.local:80"));
  TEST_ASSERT_FALSE(
      isSameHttpOrigin("http://192.168.1.51:8123/api/states/light.desk", "http://192.168.1.50:8123"));
  TEST_ASSERT_FALSE(
      isSameHttpOrigin("http://192.168.1.50:8080/api/states/light.desk", "http://192.168.1.50:8123"));
}

void test_build_ha_service_webhook_and_state_url() {
  std::string stateUrl;
  TEST_ASSERT_TRUE(buildHaStateUrl("http://192.168.1.50:8123/", "Light.Living_Room", &stateUrl));
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50:8123/api/states/light.living_room",
                           stateUrl.c_str());
  TEST_ASSERT_FALSE(buildHaStateUrl("", "light.desk", &stateUrl));
  TEST_ASSERT_FALSE(buildHaStateUrl("http://192.168.1.50:8123", "badentity", &stateUrl));

  // Long synthetic JWT (>192 chars) must survive isValidHeaderToken & attach once
  const std::string longJwt = "testjwt." + std::string(240, 'y');
  JsonDocument dataDoc;
  dataDoc["brightness_pct"] = 40;
  std::vector<WebhookHeader> extra = {
      {"Authorization", "Bearer should-be-skipped"},
      {"X-Custom", "1"},
  };

  WebhookAction action;
  TEST_ASSERT_TRUE(buildHaServiceWebhook("http://192.168.1.50:8123/", longJwt, "Light", "Turn_On",
                                         "Light.Living_Room", dataDoc.as<JsonObjectConst>(), extra,
                                         &action));
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50:8123/api/services/light/turn_on",
                           action.url.c_str());
  TEST_ASSERT_EQUAL_STRING("POST", action.method.c_str());
  TEST_ASSERT_EQUAL_STRING("application/json", action.contentType.c_str());
  TEST_ASSERT_EQUAL_UINT32(2, action.headers.size());
  TEST_ASSERT_EQUAL_STRING("Authorization", action.headers[0].name.c_str());
  TEST_ASSERT_EQUAL_STRING((std::string("Bearer ") + longJwt).c_str(),
                           action.headers[0].value.c_str());
  TEST_ASSERT_EQUAL_STRING("X-Custom", action.headers[1].name.c_str());

  JsonDocument bodyCheck;
  TEST_ASSERT_FALSE(deserializeJson(bodyCheck, action.body));
  TEST_ASSERT_EQUAL_INT(40, bodyCheck["brightness_pct"].as<int>());
  TEST_ASSERT_EQUAL_STRING("light.living_room", bodyCheck["entity_id"].as<const char*>());

  // Entity-less service yields "{}"
  WebhookAction noEntity;
  TEST_ASSERT_TRUE(buildHaServiceWebhook("http://192.168.1.50:8123", "", "script", "movie_night",
                                         "", JsonObjectConst(), {}, &noEntity));
  TEST_ASSERT_EQUAL_STRING("{}", noEntity.body.c_str());
  TEST_ASSERT_TRUE(noEntity.headers.empty());

  // Missing base URL rejected
  TEST_ASSERT_FALSE(buildHaServiceWebhook("", "", "light", "toggle", "light.desk",
                                          JsonObjectConst(), {}, &noEntity));
}

void test_parse_ha_entity_state_json_and_truncated_fallback() {
  TEST_ASSERT_EQUAL(HaEntityState::ON, parseHaEntityStateJson(R"({"state":"on"})"));
  TEST_ASSERT_EQUAL(HaEntityState::ON, parseHaEntityStateJson(R"({"state":"PLAYING"})"));
  TEST_ASSERT_EQUAL(HaEntityState::ON, parseHaEntityStateJson(R"({"state":"open"})"));
  TEST_ASSERT_EQUAL(HaEntityState::ON, parseHaEntityStateJson(R"({"state":"unlocked"})"));
  TEST_ASSERT_EQUAL(HaEntityState::ON, parseHaEntityStateJson(R"({"state":"home"})"));
  TEST_ASSERT_EQUAL(HaEntityState::ON, parseHaEntityStateJson(R"({"state":"heating"})"));

  TEST_ASSERT_EQUAL(HaEntityState::OFF, parseHaEntityStateJson(R"({"state":"off"})"));
  TEST_ASSERT_EQUAL(HaEntityState::OFF, parseHaEntityStateJson(R"({"state":"idle"})"));
  TEST_ASSERT_EQUAL(HaEntityState::OFF, parseHaEntityStateJson(R"({"state":"standby"})"));
  TEST_ASSERT_EQUAL(HaEntityState::OFF, parseHaEntityStateJson(R"({"state":"paused"})"));
  TEST_ASSERT_EQUAL(HaEntityState::OFF, parseHaEntityStateJson(R"({"state":"closed"})"));
  TEST_ASSERT_EQUAL(HaEntityState::OFF, parseHaEntityStateJson(R"({"state":"locked"})"));
  TEST_ASSERT_EQUAL(HaEntityState::OFF, parseHaEntityStateJson(R"({"state":"not_home"})"));

  TEST_ASSERT_EQUAL(HaEntityState::UNAVAILABLE,
                    parseHaEntityStateJson(R"({"state":"unavailable"})"));
  TEST_ASSERT_EQUAL(HaEntityState::UNKNOWN, parseHaEntityStateJson(R"({"state":"weird"})"));
  TEST_ASSERT_EQUAL(HaEntityState::UNKNOWN, parseHaEntityStateJson(""));

  // Truncated >2048-byte HA light group payload (invalid JSON overall, state near start)
  std::string truncated =
      R"({"entity_id":"light.living_room_group","state": "on","attributes":{"entity_id":[)" +
      std::string(2200, 'a');
  TEST_ASSERT_EQUAL(HaEntityState::ON, parseHaEntityStateJson(truncated));
}

void test_ha_state_tracker_lifecycle() {
  Device dev;
  dev.name = "Home";
  dev.mode = DeviceMode::WEBHOOK;
  IrCommand c0;
  c0.key = '1';
  c0.label = "Living";
  c0.haEntityId = "light.living";
  IrCommand c1;
  c1.key = '2';
  c1.label = "Living Dup";
  c1.haEntityId = "light.living";
  IrCommand c2;
  c2.key = '3';
  c2.label = "Desk";
  c2.haEntityId = "light.desk";
  IrCommand c3;
  c3.key = '4';
  c3.label = "Scene";  // No entity_id
  dev.commands = {c0, c1, c2, c3};

  TEST_ASSERT_TRUE(HaStateTracker::hasTrackableEntities(dev));

  HaStateTracker tracker;
  tracker.reset(1000);
  std::string entity;

  // Respects initial delay
  TEST_ASSERT_FALSE(tracker.nextEntityToPoll(dev, 0, 8, 1000 + HA_STATE_INITIAL_DELAY_MS - 1, &entity));
  TEST_ASSERT_TRUE(tracker.nextEntityToPoll(dev, 0, 8, 1000 + HA_STATE_INITIAL_DELAY_MS, &entity));
  TEST_ASSERT_EQUAL_STRING("light.living", entity.c_str());

  // Respects step gap and deduplicates light.living
  const uint32_t t1 = 1000 + HA_STATE_INITIAL_DELAY_MS;
  TEST_ASSERT_FALSE(tracker.nextEntityToPoll(dev, 0, 8, t1 + HA_STATE_STEP_GAP_MS - 1, &entity));
  TEST_ASSERT_TRUE(tracker.nextEntityToPoll(dev, 0, 8, t1 + HA_STATE_STEP_GAP_MS, &entity));
  TEST_ASSERT_EQUAL_STRING("light.desk", entity.c_str());

  // Nothing else due before 15s poll interval (no tight loop on dropped/unanswered entities)
  const uint32_t t2 = t1 + HA_STATE_STEP_GAP_MS;
  TEST_ASSERT_FALSE(tracker.nextEntityToPoll(dev, 0, 8, t2 + HA_STATE_STEP_GAP_MS, &entity));

  // Record results and check change detection
  TEST_ASSERT_TRUE(tracker.recordResult("light.living", HaEntityState::ON, t1 + 50));
  TEST_ASSERT_FALSE(tracker.recordResult("light.living", HaEntityState::ON, t1 + 100));
  TEST_ASSERT_TRUE(tracker.recordResult("light.desk", HaEntityState::OFF, t2 + 50));

  std::vector<HaEntityState> states;
  tracker.buildCommandStates(dev, &states);
  TEST_ASSERT_EQUAL_UINT32(4, states.size());
  TEST_ASSERT_EQUAL(HaEntityState::ON, states[0]);
  TEST_ASSERT_EQUAL(HaEntityState::ON, states[1]);
  TEST_ASSERT_EQUAL(HaEntityState::OFF, states[2]);
  TEST_ASSERT_EQUAL(HaEntityState::UNKNOWN, states[3]);

  // scheduleRefresh triggers prompt re-poll after toggle
  const uint32_t tAction = t2 + 500;
  tracker.scheduleRefresh("light.living", tAction, HA_POST_ACTION_REFRESH_MS);
  TEST_ASSERT_FALSE(
      tracker.nextEntityToPoll(dev, 0, 8, tAction + HA_POST_ACTION_REFRESH_MS - 1, &entity));
  TEST_ASSERT_TRUE(tracker.nextEntityToPoll(dev, 0, 8, tAction + HA_POST_ACTION_REFRESH_MS, &entity));
  TEST_ASSERT_EQUAL_STRING("light.living", entity.c_str());

  // onPageChanged keeps cached states but enforces initial delay
  tracker.onPageChanged(50000);
  TEST_ASSERT_EQUAL(HaEntityState::ON, tracker.stateFor("light.living"));
  TEST_ASSERT_FALSE(tracker.nextEntityToPoll(dev, 0, 8, 50000 + HA_STATE_INITIAL_DELAY_MS - 1, &entity));
  TEST_ASSERT_TRUE(tracker.nextEntityToPoll(dev, 0, 8, 50000 + HA_STATE_INITIAL_DELAY_MS, &entity));
}

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_normalize_ha_url_and_token);
  RUN_TEST(test_identifiers_entities_and_origin);
  RUN_TEST(test_build_ha_service_webhook_and_state_url);
  RUN_TEST(test_parse_ha_entity_state_json_and_truncated_fallback);
  RUN_TEST(test_ha_state_tracker_lifecycle);
  return UNITY_END();
}
