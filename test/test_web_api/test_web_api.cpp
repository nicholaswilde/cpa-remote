#include <unity.h>

#include <string>
#include <vector>

#include "config_loader.h"
#include "web_api_utils.h"

namespace {

std::vector<Device> buildTestDevices() {
  LoadedConfig cfg = loadDeviceConfig();

  Device placeholder;
  placeholder.name = "Placeholder";
  placeholder.subtitle = "IR · Empty";
  placeholder.mode = DeviceMode::IR;
  IrCommand emptyCmd;
  emptyCmd.key = 'x';
  emptyCmd.label = "EMPTY";
  emptyCmd.protocol = IrProtocol::NEC;
  emptyCmd.code = 0;
  placeholder.commands.push_back(emptyCmd);
  cfg.devices.push_back(placeholder);

  Device settings;
  settings.name = "Settings";
  settings.subtitle = "Wi-Fi & Device";
  settings.mode = DeviceMode::SETTINGS;
  cfg.devices.push_back(settings);

  return cfg.devices;
}

void test_normalize_managed_config_path() {
  std::string out;

  TEST_ASSERT_TRUE(normalizeManagedConfigPath("/cpa-remote.json", &out));
  TEST_ASSERT_EQUAL_STRING("/cpa-remote.json", out.c_str());

  TEST_ASSERT_TRUE(normalizeManagedConfigPath("cpa-remote.json", &out));
  TEST_ASSERT_EQUAL_STRING("/cpa-remote.json", out.c_str());

  TEST_ASSERT_TRUE(normalizeManagedConfigPath("  /CPA-REMOTE.JSON  ", &out));
  TEST_ASSERT_EQUAL_STRING("/cpa-remote.json", out.c_str());

  TEST_ASSERT_TRUE(normalizeManagedConfigPath("/remotes/lg_tv.ir", &out));
  TEST_ASSERT_EQUAL_STRING("/remotes/lg_tv.ir", out.c_str());

  TEST_ASSERT_TRUE(normalizeManagedConfigPath("remotes/extra-1.json", &out));
  TEST_ASSERT_EQUAL_STRING("/remotes/extra-1.json", out.c_str());

  TEST_ASSERT_FALSE(normalizeManagedConfigPath("", &out));
  TEST_ASSERT_FALSE(normalizeManagedConfigPath("../cpa-remote.json", &out));
  TEST_ASSERT_FALSE(normalizeManagedConfigPath("/remotes/../cpa-remote.json", &out));
  TEST_ASSERT_FALSE(normalizeManagedConfigPath("/etc/passwd", &out));
  TEST_ASSERT_FALSE(normalizeManagedConfigPath("/remotes/.hidden.ir", &out));
  TEST_ASSERT_FALSE(normalizeManagedConfigPath("/remotes/sub/a.ir", &out));
  TEST_ASSERT_FALSE(normalizeManagedConfigPath("/remotes/bad.txt", &out));
  TEST_ASSERT_FALSE(normalizeManagedConfigPath("/remotes/bad name.ir", &out));
  TEST_ASSERT_FALSE(normalizeManagedConfigPath("/remotes/.ir", &out));
  TEST_ASSERT_FALSE(normalizeManagedConfigPath("/remotes/a\\b.ir", &out));

  std::string tooLong = "/remotes/" + std::string(60, 'a') + ".ir";
  TEST_ASSERT_FALSE(normalizeManagedConfigPath(tooLong, &out));
}

void test_build_upload_target_path() {
  std::string out;

  TEST_ASSERT_TRUE(buildUploadTargetPath("cpa-remote.json", &out));
  TEST_ASSERT_EQUAL_STRING("/cpa-remote.json", out.c_str());

  TEST_ASSERT_TRUE(buildUploadTargetPath("/tmp/cpa-remote.json", &out));
  TEST_ASSERT_EQUAL_STRING("/cpa-remote.json", out.c_str());

  TEST_ASSERT_TRUE(buildUploadTargetPath("C:\\tmp\\lg_tv.ir", &out));
  TEST_ASSERT_EQUAL_STRING("/remotes/lg_tv.ir", out.c_str());

  TEST_ASSERT_TRUE(buildUploadTargetPath("sony_tv.IR", &out));
  TEST_ASSERT_EQUAL_STRING("/remotes/sony_tv.IR", out.c_str());

  TEST_ASSERT_FALSE(buildUploadTargetPath("firmware.bin", &out));
  TEST_ASSERT_FALSE(buildUploadTargetPath("../evil.ir", &out));
  TEST_ASSERT_FALSE(buildUploadTargetPath(".hidden.json", &out));
}

void test_validate_config_file_content() {
  std::string err;

  TEST_ASSERT_TRUE(validateConfigFileContent("/cpa-remote.json", "{\"devices\":[]}", &err));

  const char* validIr =
      "# comment\n"
      "\n"
      "Filetype: IR signals file\n"
      "Version: 1\n"
      "name: Power\n"
      "type: parsed\n"
      "protocol: FutureProto\n";
  TEST_ASSERT_TRUE(validateConfigFileContent("/remotes/test.ir", validIr, &err));

  const char* validLibIr =
      "Filetype: IR library file\r\n"
      "Version: 1\r\n";
  TEST_ASSERT_TRUE(validateConfigFileContent("/remotes/lib.ir", validLibIr, &err));

  TEST_ASSERT_FALSE(validateConfigFileContent("/cpa-remote.json", "", &err));
  TEST_ASSERT_FALSE(validateConfigFileContent("/cpa-remote.json", "{bad json", &err));
  TEST_ASSERT_FALSE(validateConfigFileContent("/cpa-remote.json", "[1,2,3]", &err));
  TEST_ASSERT_FALSE(validateConfigFileContent("/remotes/bad.ir", "name: Power\n", &err));
  TEST_ASSERT_FALSE(
      validateConfigFileContent("/remotes/bad.ir", "Filetype: IR signals file\nVersion: 2\n", &err));
  TEST_ASSERT_FALSE(
      validateConfigFileContent("/remotes/bad.ir", "Filetype: IR signals file\n", &err));

  std::string oversize(MAX_CONFIG_FILE_BYTES + 1, 'a');
  TEST_ASSERT_FALSE(validateConfigFileContent("/cpa-remote.json", oversize, &err));
}

void test_populate_devices_json() {
  const std::vector<Device> devices = buildTestDevices();
  JsonDocument doc;
  populateDevicesJson(doc, devices, ConfigSource::SD_CARD, true, false);

  TEST_ASSERT_EQUAL_STRING("sd", doc["config_source"].as<const char*>());
  TEST_ASSERT_TRUE(doc["ble_enabled"].as<bool>());
  TEST_ASSERT_FALSE(doc["ble_connected"].as<bool>());

  JsonArray devs = doc["devices"].as<JsonArray>();
  TEST_ASSERT_EQUAL_UINT32(4, devs.size());  // Apple TV, BLE Remote, LG TV, Placeholder (no Settings)

  JsonObject appleTv = devs[0];
  TEST_ASSERT_EQUAL_STRING("Apple TV", appleTv["name"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("ir", appleTv["mode"].as<const char*>());
  bool sawEnter = false;
  bool sawSpace = false;
  bool sawDel = false;
  for (JsonObject cmd : appleTv["commands"].as<JsonArray>()) {
    const std::string key = cmd["key"].as<const char*>();
    if (key == "enter") {
      sawEnter = true;
    } else if (key == "space") {
      sawSpace = true;
    } else if (key == "del") {
      sawDel = true;
    }
    TEST_ASSERT_EQUAL_STRING("ir", cmd["transport"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("NEC", cmd["protocol"].as<const char*>());
    TEST_ASSERT_TRUE(cmd["has_signal"].as<bool>());
  }
  TEST_ASSERT_TRUE(sawEnter && sawSpace && sawDel);

  JsonObject ble = devs[1];
  TEST_ASSERT_EQUAL_STRING("BLE Remote", ble["name"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("ble", ble["mode"].as<const char*>());
  bool sawBleCmd = false;
  bool sawHybridIr = false;
  for (JsonObject cmd : ble["commands"].as<JsonArray>()) {
    const std::string transport = cmd["transport"].as<const char*>();
    if (transport == "ble") {
      sawBleCmd = true;
    } else if (transport == "ir") {
      sawHybridIr = true;
    }
  }
  TEST_ASSERT_TRUE(sawBleCmd);
  TEST_ASSERT_TRUE(sawHybridIr);

  JsonObject placeholder = devs[3];
  TEST_ASSERT_EQUAL_STRING("Placeholder", placeholder["name"].as<const char*>());
  TEST_ASSERT_FALSE(placeholder["commands"][0]["has_signal"].as<bool>());
}

void test_resolve_remote_api_command_ir() {
  const std::vector<Device> devices = buildTestDevices();
  RemoteSendRequest req;
  std::string err;

  TEST_ASSERT_EQUAL(ApiSendResolveStatus::OK,
                    resolveRemoteApiCommand(devices, false, false, "apple tv", "enter", "", &req,
                                            &err));
  TEST_ASSERT_EQUAL(ApiCommandTransport::IR, req.transport);
  TEST_ASSERT_EQUAL_STRING("Apple TV", req.deviceName.c_str());
  TEST_ASSERT_EQUAL_STRING("OK", req.label.c_str());
  TEST_ASSERT_EQUAL_UINT64(0x77E13AC5, req.irCommand.code);

  TEST_ASSERT_EQUAL(ApiSendResolveStatus::OK,
                    resolveRemoteApiCommand(devices, false, false, "LG TV", "p", "", &req, &err));
  TEST_ASSERT_EQUAL_STRING("POWER", req.label.c_str());

  TEST_ASSERT_EQUAL(ApiSendResolveStatus::OK,
                    resolveRemoteApiCommand(devices, false, false, "LG TV", "", "VOL+", &req, &err));
  TEST_ASSERT_EQUAL_CHAR('=', req.key);

  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::OK,
      resolveRemoteApiCommand(devices, false, false, "Apple TV", "", "play/pause", &req, &err));
  TEST_ASSERT_EQUAL_CHAR(' ', req.key);

  TEST_ASSERT_EQUAL(ApiSendResolveStatus::BAD_REQUEST,
                    resolveRemoteApiCommand(devices, false, false, "", "p", "", &req, &err));
  TEST_ASSERT_EQUAL(400, apiResolveHttpStatus(ApiSendResolveStatus::BAD_REQUEST));

  TEST_ASSERT_EQUAL(ApiSendResolveStatus::BAD_REQUEST,
                    resolveRemoteApiCommand(devices, false, false, "LG TV", "", "", &req, &err));

  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::BAD_REQUEST,
      resolveRemoteApiCommand(devices, false, false, "LG TV", "invalidkey", "", &req, &err));

  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::BAD_REQUEST,
      resolveRemoteApiCommand(devices, false, false, "Placeholder", "x", "", &req, &err));

  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::DEVICE_NOT_FOUND,
      resolveRemoteApiCommand(devices, false, false, "Settings", "p", "", &req, &err));
  TEST_ASSERT_EQUAL(404, apiResolveHttpStatus(ApiSendResolveStatus::DEVICE_NOT_FOUND));

  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::COMMAND_NOT_FOUND,
      resolveRemoteApiCommand(devices, false, false, "LG TV", "z", "", &req, &err));
  TEST_ASSERT_EQUAL(404, apiResolveHttpStatus(ApiSendResolveStatus::COMMAND_NOT_FOUND));
}

void test_resolve_remote_api_command_ble_and_hybrid() {
  const std::vector<Device> devices = buildTestDevices();
  RemoteSendRequest req;
  std::string err;

  // Hybrid IR works even when BLE is disabled and disconnected
  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::OK,
      resolveRemoteApiCommand(devices, false, false, "BLE Remote", "+", "", &req, &err));
  TEST_ASSERT_EQUAL(ApiCommandTransport::IR, req.transport);
  TEST_ASSERT_EQUAL_CHAR('=', req.key);
  TEST_ASSERT_EQUAL_STRING("VOL+", req.label.c_str());

  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::OK,
      resolveRemoteApiCommand(devices, false, false, "BLE Remote", "", "VOL+", &req, &err));
  TEST_ASSERT_EQUAL(ApiCommandTransport::IR, req.transport);

  // BLE nav fails 503 when disabled
  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::BLE_DISABLED,
      resolveRemoteApiCommand(devices, false, false, "BLE Remote", "enter", "", &req, &err));
  TEST_ASSERT_EQUAL(503, apiResolveHttpStatus(ApiSendResolveStatus::BLE_DISABLED));

  // BLE nav fails 503 when disconnected
  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::BLE_DISCONNECTED,
      resolveRemoteApiCommand(devices, true, false, "BLE Remote", "", "PLAY", &req, &err));
  TEST_ASSERT_EQUAL(503, apiResolveHttpStatus(ApiSendResolveStatus::BLE_DISCONNECTED));

  // BLE nav succeeds when enabled & connected
  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::OK,
      resolveRemoteApiCommand(devices, true, true, "BLE Remote", "", "PLAY/PAUSE", &req, &err));
  TEST_ASSERT_EQUAL(ApiCommandTransport::BLE_NAV, req.transport);
  TEST_ASSERT_EQUAL_CHAR(' ', req.key);

  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::OK,
      resolveRemoteApiCommand(devices, true, true, "BLE Remote", "H", "", &req, &err));
  TEST_ASSERT_EQUAL(ApiCommandTransport::BLE_NAV, req.transport);
  TEST_ASSERT_EQUAL_CHAR('h', req.key);
}

void test_remote_send_queue_fifo_and_bounds() {
  RemoteSendQueue queue;
  TEST_ASSERT_TRUE(queue.empty());
  TEST_ASSERT_FALSE(queue.full());
  TEST_ASSERT_EQUAL_UINT32(0, queue.size());

  RemoteSendRequest out;
  TEST_ASSERT_FALSE(queue.pop(&out));

  for (size_t i = 0; i < REMOTE_API_QUEUE_CAPACITY; ++i) {
    RemoteSendRequest req;
    req.label = "CMD_" + std::to_string(i);
    req.key = static_cast<char>('0' + i);
    TEST_ASSERT_TRUE(queue.push(req));
  }
  TEST_ASSERT_TRUE(queue.full());
  TEST_ASSERT_EQUAL_UINT32(REMOTE_API_QUEUE_CAPACITY, queue.size());

  RemoteSendRequest extra;
  extra.label = "OVERFLOW";
  TEST_ASSERT_FALSE(queue.push(extra));

  // Pop two and push two to test wraparound
  TEST_ASSERT_TRUE(queue.pop(&out));
  TEST_ASSERT_EQUAL_STRING("CMD_0", out.label.c_str());
  TEST_ASSERT_TRUE(queue.pop(&out));
  TEST_ASSERT_EQUAL_STRING("CMD_1", out.label.c_str());

  RemoteSendRequest wrapA;
  wrapA.label = "WRAP_A";
  RemoteSendRequest wrapB;
  wrapB.label = "WRAP_B";
  TEST_ASSERT_TRUE(queue.push(wrapA));
  TEST_ASSERT_TRUE(queue.push(wrapB));
  TEST_ASSERT_TRUE(queue.full());

  for (size_t i = 2; i < REMOTE_API_QUEUE_CAPACITY; ++i) {
    TEST_ASSERT_TRUE(queue.pop(&out));
    TEST_ASSERT_EQUAL_STRING(("CMD_" + std::to_string(i)).c_str(), out.label.c_str());
  }
  TEST_ASSERT_TRUE(queue.pop(&out));
  TEST_ASSERT_EQUAL_STRING("WRAP_A", out.label.c_str());
  TEST_ASSERT_TRUE(queue.pop(&out));
  TEST_ASSERT_EQUAL_STRING("WRAP_B", out.label.c_str());
  TEST_ASSERT_TRUE(queue.empty());

  TEST_ASSERT_TRUE(queue.push(wrapA));
  queue.clear();
  TEST_ASSERT_TRUE(queue.empty());
  TEST_ASSERT_EQUAL_UINT32(0, queue.size());
}

void test_wave4_ble_fallback_and_macros() {
  std::vector<Device> devices = buildTestDevices();

  // Pure BLE device without hybrid IR falls back to BLE VOL+/VOL-/MUTE
  Device pureBle;
  pureBle.name = "Pure BLE";
  pureBle.mode = DeviceMode::BLE_KEYBOARD;
  devices.push_back(pureBle);

  // Macro device
  Device macroDev;
  macroDev.name = "Activities";
  macroDev.mode = DeviceMode::IR;
  IrCommand macroCmd;
  macroCmd.key = '1';
  macroCmd.label = "Watch ATV";
  MacroStep s1;
  s1.device = "LG TV";
  s1.label = "POWER";
  s1.delayMs = 1500;
  macroCmd.macroSteps.push_back(s1);
  macroDev.commands.push_back(macroCmd);
  devices.push_back(macroDev);

  RemoteSendRequest req;
  std::string err;

  // Extra BLE media & search keys
  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::OK,
      resolveRemoteApiCommand(devices, true, true, "BLE Remote", "]", "", &req, &err));
  TEST_ASSERT_EQUAL(ApiCommandTransport::BLE_NAV, req.transport);
  TEST_ASSERT_EQUAL_STRING("NEXT", req.label.c_str());

  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::OK,
      resolveRemoteApiCommand(devices, true, true, "BLE Remote", "", "Prev Track", &req, &err));
  TEST_ASSERT_EQUAL(ApiCommandTransport::BLE_NAV, req.transport);
  TEST_ASSERT_EQUAL_CHAR('[', req.key);

  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::OK,
      resolveRemoteApiCommand(devices, true, true, "BLE Remote", "S", "", &req, &err));
  TEST_ASSERT_EQUAL(ApiCommandTransport::BLE_NAV, req.transport);
  TEST_ASSERT_EQUAL_CHAR('s', req.key);

  // Hybrid BLE Remote prioritizes IR for VOL+/VOL-/MUTE even when BLE is off
  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::OK,
      resolveRemoteApiCommand(devices, false, false, "BLE Remote", "m", "", &req, &err));
  TEST_ASSERT_EQUAL(ApiCommandTransport::IR, req.transport);

  // Pure BLE device routes VOL+/VOL-/MUTE over BLE
  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::OK,
      resolveRemoteApiCommand(devices, true, true, "Pure BLE", "=", "", &req, &err));
  TEST_ASSERT_EQUAL(ApiCommandTransport::BLE_NAV, req.transport);
  TEST_ASSERT_EQUAL_CHAR('=', req.key);

  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::OK,
      resolveRemoteApiCommand(devices, true, true, "Pure BLE", "", "voldown", &req, &err));
  TEST_ASSERT_EQUAL(ApiCommandTransport::BLE_NAV, req.transport);
  TEST_ASSERT_EQUAL_CHAR('-', req.key);

  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::BLE_DISCONNECTED,
      resolveRemoteApiCommand(devices, true, false, "Pure BLE", "m", "", &req, &err));

  // Macro resolution + nested macro guard
  TEST_ASSERT_EQUAL(
      ApiSendResolveStatus::OK,
      resolveRemoteApiCommand(devices, false, false, "Activities", "1", "", &req, &err));
  TEST_ASSERT_EQUAL(ApiCommandTransport::MACRO, req.transport);
  TEST_ASSERT_EQUAL_UINT(1, req.irCommand.macroSteps.size());

  TEST_ASSERT_EQUAL(ApiSendResolveStatus::BAD_REQUEST,
                    resolveRemoteApiCommand(devices, false, false, "Activities", "1", "", &req,
                                            &err, false));

  JsonDocument doc;
  populateDevicesJson(doc, devices, ConfigSource::BUILTIN, true, true);
  bool sawMacroTransport = false;
  bool sawPureBleVol = false;
  for (JsonObject dev : doc["devices"].as<JsonArray>()) {
    const std::string name = dev["name"].as<const char*>();
    if (name == "Activities") {
      JsonObject cmd = dev["commands"][0];
      sawMacroTransport = std::string(cmd["transport"].as<const char*>()) == "macro" &&
                          cmd["steps"].as<int>() == 1 && cmd["has_signal"].as<bool>();
    } else if (name == "Pure BLE") {
      for (JsonObject cmd : dev["commands"].as<JsonArray>()) {
        if (std::string(cmd["label"].as<const char*>()) == "VOL+" &&
            std::string(cmd["transport"].as<const char*>()) == "ble") {
          sawPureBleVol = true;
        }
      }
    }
  }
  TEST_ASSERT_TRUE(sawMacroTransport);
  TEST_ASSERT_TRUE(sawPureBleVol);
}

void test_wave6_ble_shortcut_keys_and_aliases() {
  const std::vector<Device> devices = buildTestDevices();
  RemoteSendRequest req;
  std::string err;

  struct Case {
    const char* key;
    const char* label;
    char expectedKey;
    const char* expectedLabel;
  };
  const Case cases[] = {
      {"r", "", 'r', "RECENTS"},     {"R", "", 'r', "RECENTS"},  {"x", "", 'x', "STOP"},
      {"b", "", 'b', "SCRUB-"},      {"F", "", 'f', "SCRUB+"},   {"", "recents", 'r', "RECENTS"},
      {"", "App Switcher", 'r', "RECENTS"}, {"", "stop", 'x', "STOP"},
      {"", "rewind", 'b', "SCRUB-"}, {"", "ffwd", 'f', "SCRUB+"},
  };
  for (const auto& c : cases) {
    TEST_ASSERT_EQUAL(
        ApiSendResolveStatus::OK,
        resolveRemoteApiCommand(devices, true, true, "BLE Remote", c.key, c.label, &req, &err));
    TEST_ASSERT_EQUAL(ApiCommandTransport::BLE_NAV, req.transport);
    TEST_ASSERT_EQUAL_CHAR(c.expectedKey, req.key);
    TEST_ASSERT_EQUAL_STRING(c.expectedLabel, req.label.c_str());
  }

  JsonDocument doc;
  populateDevicesJson(doc, devices, ConfigSource::BUILTIN, true, true);
  bool sawRecents = false;
  bool sawStop = false;
  bool sawScrubBack = false;
  bool sawScrubFwd = false;
  for (JsonObject dev : doc["devices"].as<JsonArray>()) {
    if (std::string(dev["name"].as<const char*>()) != "BLE Remote") {
      continue;
    }
    for (JsonObject cmd : dev["commands"].as<JsonArray>()) {
      const std::string label = cmd["label"].as<const char*>();
      sawRecents = sawRecents || label == "RECENTS";
      sawStop = sawStop || label == "STOP";
      sawScrubBack = sawScrubBack || label == "SCRUB-";
      sawScrubFwd = sawScrubFwd || label == "SCRUB+";
    }
  }
  TEST_ASSERT_TRUE(sawRecents);
  TEST_ASSERT_TRUE(sawStop);
  TEST_ASSERT_TRUE(sawScrubBack);
  TEST_ASSERT_TRUE(sawScrubFwd);
}

void test_wave6_ble_type_validation_and_resolve() {
  std::string err;
  TEST_ASSERT_TRUE(validateBleTypeText(""));
  TEST_ASSERT_TRUE(validateBleTypeText("Hello, World! ~ user@example.com"));
  TEST_ASSERT_TRUE(validateBleTypeText(std::string(MAX_BLE_TYPE_TEXT_LEN, 'a')));
  TEST_ASSERT_FALSE(validateBleTypeText(std::string(MAX_BLE_TYPE_TEXT_LEN + 1, 'a'), &err));
  TEST_ASSERT_EQUAL_STRING("Text exceeds 256 character limit", err.c_str());
  TEST_ASSERT_FALSE(validateBleTypeText("line\nbreak", &err));
  TEST_ASSERT_EQUAL_STRING("Text must be printable ASCII", err.c_str());
  TEST_ASSERT_FALSE(validateBleTypeText("caf\xC3\xA9", &err));

  RemoteSendRequest req;
  TEST_ASSERT_EQUAL(ApiSendResolveStatus::BAD_REQUEST,
                    resolveBleTypeApiRequest(true, true, "", false, false, &req, &err));
  TEST_ASSERT_EQUAL(400, apiResolveHttpStatus(ApiSendResolveStatus::BAD_REQUEST));
  TEST_ASSERT_EQUAL(ApiSendResolveStatus::BAD_REQUEST,
                    resolveBleTypeApiRequest(true, true, "tab\there", false, false, &req, &err));
  TEST_ASSERT_EQUAL(ApiSendResolveStatus::BLE_DISABLED,
                    resolveBleTypeApiRequest(false, false, "hi", false, false, &req, &err));
  TEST_ASSERT_EQUAL(ApiSendResolveStatus::BLE_DISCONNECTED,
                    resolveBleTypeApiRequest(true, false, "hi", false, false, &req, &err));
  TEST_ASSERT_EQUAL(ApiSendResolveStatus::OK,
                    resolveBleTypeApiRequest(true, true, "", true, false, &req, &err));
  TEST_ASSERT_TRUE(req.clearBeforeType);
  TEST_ASSERT_EQUAL(ApiSendResolveStatus::OK,
                    resolveBleTypeApiRequest(true, true, "", false, true, &req, &err));
  TEST_ASSERT_TRUE(req.submitAfterType);

  TEST_ASSERT_EQUAL(ApiSendResolveStatus::OK,
                    resolveBleTypeApiRequest(true, true, "Severance", true, true, &req, &err));
  TEST_ASSERT_EQUAL(ApiCommandTransport::BLE_TYPE_TEXT, req.transport);
  TEST_ASSERT_EQUAL_STRING("TYPE", req.label.c_str());
  TEST_ASSERT_EQUAL_STRING("Severance", req.text.c_str());
  TEST_ASSERT_TRUE(req.clearBeforeType);
  TEST_ASSERT_TRUE(req.submitAfterType);

  // Queue carries text payload intact
  RemoteSendQueue queue;
  TEST_ASSERT_TRUE(queue.push(req));
  RemoteSendRequest popped;
  TEST_ASSERT_TRUE(queue.pop(&popped));
  TEST_ASSERT_EQUAL_STRING("Severance", popped.text.c_str());
  TEST_ASSERT_EQUAL(ApiCommandTransport::BLE_TYPE_TEXT, popped.transport);
}

void test_wave6_ble_text_typer_state_machine() {
  BleTextTyper typer;
  char ch = 0;
  TEST_ASSERT_EQUAL(BleTextTickAction::IDLE, typer.tick(0, &ch));
  typer.start("", false, false, 0);
  TEST_ASSERT_FALSE(typer.isActive());

  const uint32_t t0 = 0xFFFFFFF0U;  // exercise u32 wraparound
  typer.start("ab", true, true, t0);
  TEST_ASSERT_TRUE(typer.isActive());
  TEST_ASSERT_EQUAL_UINT(2, typer.totalCount());
  TEST_ASSERT_EQUAL(BleTextTickAction::CLEAR_FIELD, typer.tick(t0, &ch));
  TEST_ASSERT_EQUAL(BleTextTickAction::WAITING,
                    typer.tick(t0 + BLE_TYPE_CLEAR_SETTLE_MS - 1, &ch));
  uint32_t t = t0 + BLE_TYPE_CLEAR_SETTLE_MS;
  TEST_ASSERT_EQUAL(BleTextTickAction::SEND_CHAR, typer.tick(t, &ch));
  TEST_ASSERT_EQUAL_CHAR('a', ch);
  TEST_ASSERT_EQUAL(BleTextTickAction::WAITING, typer.tick(t + BLE_TYPE_CHAR_INTERVAL_MS - 1, &ch));
  t += BLE_TYPE_CHAR_INTERVAL_MS;
  TEST_ASSERT_EQUAL(BleTextTickAction::SEND_CHAR, typer.tick(t, &ch));
  TEST_ASSERT_EQUAL_CHAR('b', ch);
  TEST_ASSERT_EQUAL_UINT(2, typer.sentCount());
  t += BLE_TYPE_CHAR_INTERVAL_MS;
  TEST_ASSERT_EQUAL(BleTextTickAction::SUBMIT_ENTER, typer.tick(t, &ch));
  t += BLE_TYPE_CHAR_INTERVAL_MS;
  TEST_ASSERT_EQUAL(BleTextTickAction::COMPLETED, typer.tick(t, &ch));
  TEST_ASSERT_FALSE(typer.isActive());

  typer.start(std::string(MAX_BLE_TYPE_TEXT_LEN + 50, 'z'), false, false, 0);
  TEST_ASSERT_EQUAL_UINT(MAX_BLE_TYPE_TEXT_LEN, typer.totalCount());
  TEST_ASSERT_EQUAL(BleTextTickAction::SEND_CHAR, typer.tick(0, &ch));
  typer.abort();
  TEST_ASSERT_FALSE(typer.isActive());
  TEST_ASSERT_EQUAL(BleTextTickAction::IDLE, typer.tick(1000, &ch));
}

void test_wave7_devices_json_includes_ble_slot_and_name() {
  std::vector<Device> devices = buildTestDevices();
  Device bedroom;
  bedroom.name = "Bedroom ATV";
  bedroom.subtitle = "BLE Slot 2";
  bedroom.mode = DeviceMode::BLE_KEYBOARD;
  bedroom.bleSlot = 1;
  bedroom.bleName = "cpa-bedroom";
  devices.push_back(bedroom);

  JsonDocument doc;
  populateDevicesJson(doc, devices, ConfigSource::SD_CARD, true, true);
  bool sawDefaultSlot = false;
  bool sawBedroomSlot = false;
  for (JsonObject dev : doc["devices"].as<JsonArray>()) {
    const std::string name = dev["name"].as<const char*>();
    if (name == "BLE Remote") {
      sawDefaultSlot = (dev["ble_slot"].as<int>() == 0 && dev["ble_name"].isNull());
    } else if (name == "Bedroom ATV") {
      sawBedroomSlot = (dev["ble_slot"].as<int>() == 1 &&
                        std::string(dev["ble_name"].as<const char*>()) == "cpa-bedroom");
    }
  }
  TEST_ASSERT_TRUE(sawDefaultSlot);
  TEST_ASSERT_TRUE(sawBedroomSlot);
}

void test_wave8_webhook_devices_json_and_resolve() {
  Device apps;
  apps.name = "Apps";
  apps.subtitle = "Webhooks";
  apps.mode = DeviceMode::WEBHOOK;
  IrCommand plex;
  plex.key = '1';
  plex.label = "Plex";
  plex.webhook.url = "http://192.168.1.50:8123/api/webhook/secret-token";
  plex.webhook.method = "POST";
  plex.webhook.body = "{\"secret\":\"abc\"}";
  plex.webhook.headers.push_back({"Authorization", "Bearer top-secret"});
  apps.commands.push_back(plex);

  IrCommand lamp;
  lamp.key = '2';
  lamp.label = "Living Lamp";
  lamp.haEntityId = "light.living_room";
  lamp.webhook.url = "http://192.168.1.50:8123/api/services/light/toggle";
  lamp.webhook.method = "POST";
  lamp.webhook.headers.push_back({"Authorization", "Bearer ha-secret-jwt"});
  apps.commands.push_back(lamp);

  std::vector<Device> devices = {apps};
  JsonDocument doc;
  populateDevicesJson(doc, devices, ConfigSource::LITTLEFS, false, false);

  std::string serialized;
  serializeJson(doc, serialized);
  // Secrets, headers, bodies, and raw URLs must not leak into /api/devices
  TEST_ASSERT_NULL(strstr(serialized.c_str(), "top-secret"));
  TEST_ASSERT_NULL(strstr(serialized.c_str(), "ha-secret-jwt"));
  TEST_ASSERT_NULL(strstr(serialized.c_str(), "secret-token"));
  TEST_ASSERT_NULL(strstr(serialized.c_str(), "/api/services/"));
  TEST_ASSERT_NULL(strstr(serialized.c_str(), "Authorization"));

  JsonObjectConst dev = doc["devices"][0];
  TEST_ASSERT_EQUAL_STRING("webhook", dev["mode"].as<const char*>());
  JsonObjectConst cmd = dev["commands"][0];
  TEST_ASSERT_EQUAL_STRING("webhook", cmd["transport"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("POST", cmd["method"].as<const char*>());
  TEST_ASSERT_TRUE(cmd["has_signal"].as<bool>());
  TEST_ASSERT_TRUE(cmd["entity_id"].isNull());

  JsonObjectConst haCmd = dev["commands"][1];
  TEST_ASSERT_EQUAL_STRING("webhook", haCmd["transport"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("light.living_room", haCmd["entity_id"].as<const char*>());

  RemoteSendRequest req;
  std::string err;
  TEST_ASSERT_EQUAL(ApiSendResolveStatus::OK,
                    resolveRemoteApiCommand(devices, false, false, "Apps", "1", "", &req, &err));
  TEST_ASSERT_EQUAL(ApiCommandTransport::WEBHOOK, req.transport);
  TEST_ASSERT_EQUAL_STRING("Plex", req.label.c_str());
  TEST_ASSERT_TRUE(req.irCommand.isWebhook());
}

void test_ble_char_and_name_mapping_complete() {
  Device ble;
  ble.name = "BLE";
  ble.mode = DeviceMode::BLE_KEYBOARD;
  std::vector<Device> devices = {ble};

  const struct {
    const char* key;
    char expectedKey;
    const char* expectedLabel;
  } charCases[] = {
      {";", ';', "UP"},
      {".", '.', "DOWN"},
      {",", ',', "LEFT"},
      {"/", '/', "RIGHT"},
      {"del", '\b', "MENU"},
      {"[", '[', "PREV"},
      {"-", '-', "VOL-"},
      {"_", '-', "VOL-"},
  };
  RemoteSendRequest req;
  std::string err;
  for (const auto& c : charCases) {
    TEST_ASSERT_EQUAL(ApiSendResolveStatus::OK,
                      resolveRemoteApiCommand(devices, true, true, "BLE", c.key, "", &req, &err));
    TEST_ASSERT_EQUAL(ApiCommandTransport::BLE_NAV, req.transport);
    TEST_ASSERT_EQUAL_CHAR(c.expectedKey, req.key);
    TEST_ASSERT_EQUAL_STRING(c.expectedLabel, req.label.c_str());
  }
  TEST_ASSERT_EQUAL(ApiSendResolveStatus::COMMAND_NOT_FOUND,
                    resolveRemoteApiCommand(devices, true, true, "BLE", "z", "", &req, &err));

  const struct {
    const char* name;
    char expectedKey;
    const char* expectedLabel;
  } nameCases[] = {
      {"up", ';', "UP"},
      {"down", '.', "DOWN"},
      {"dn", '.', "DOWN"},
      {"left", ',', "LEFT"},
      {"right", '/', "RIGHT"},
      {"ok", '\n', "OK"},
      {"enter", '\n', "OK"},
      {"select", '\n', "OK"},
      {"menu", '\b', "MENU"},
      {"back", '\b', "MENU"},
      {"esc", '\b', "MENU"},
      {"home", 'h', "HOME"},
      {"next", ']', "NEXT"},
      {"nexttrack", ']', "NEXT"},
      {"search", 's', "SEARCH"},
      {"vol+", '=', "VOL+"},
      {"volup", '=', "VOL+"},
      {"mute", 'm', "MUTE"},
  };
  for (const auto& n : nameCases) {
    TEST_ASSERT_EQUAL(ApiSendResolveStatus::OK,
                      resolveRemoteApiCommand(devices, true, true, "BLE", "", n.name, &req, &err));
    TEST_ASSERT_EQUAL(ApiCommandTransport::BLE_NAV, req.transport);
    TEST_ASSERT_EQUAL_CHAR(n.expectedKey, req.key);
    TEST_ASSERT_EQUAL_STRING(n.expectedLabel, req.label.c_str());
  }
  TEST_ASSERT_EQUAL(ApiSendResolveStatus::COMMAND_NOT_FOUND,
                    resolveRemoteApiCommand(devices, true, true, "BLE", "", "bogus", &req, &err));
}

void test_web_api_paths_validation_and_resolve_edge_cases() {
  std::string out;
  std::string err;
  TEST_ASSERT_FALSE(normalizeManagedConfigPath("a", &out));
  TEST_ASSERT_FALSE(normalizeManagedConfigPath("/cpa-remote.json", nullptr));
  TEST_ASSERT_FALSE(normalizeManagedConfigPath("/remotes/.ir", &out));

  TEST_ASSERT_FALSE(buildUploadTargetPath("tv.ir", nullptr));
  TEST_ASSERT_FALSE(buildUploadTargetPath("   ", &out));

  const std::string irNoNewline = "Filetype: IR signals file\nVersion: 1";
  TEST_ASSERT_TRUE(validateConfigFileContent("/remotes/no_nl.ir", irNoNewline, &err));
  TEST_ASSERT_FALSE(validateConfigFileContent("/remotes/foo.txt", "hello", &err));
  TEST_ASSERT_EQUAL_STRING("Unsupported config file extension", err.c_str());

  TEST_ASSERT_EQUAL_INT(200, apiResolveHttpStatus(ApiSendResolveStatus::OK));
  TEST_ASSERT_EQUAL_INT(400, apiResolveHttpStatus(static_cast<ApiSendResolveStatus>(99)));

  Device hybrid;
  hybrid.name = "Hybrid";
  hybrid.mode = DeviceMode::BLE_KEYBOARD;
  IrCommand volDownNoSig;
  volDownNoSig.key = '-';
  volDownNoSig.label = "VOL-";
  volDownNoSig.code = 0;
  hybrid.hybridIrCommands.push_back(volDownNoSig);
  std::vector<Device> devices = {hybrid};

  RemoteSendRequest req;
  TEST_ASSERT_EQUAL(ApiSendResolveStatus::DEVICE_NOT_FOUND,
                    resolveRemoteApiCommand(devices, true, true, "NoSuch", "p", "", &req, &err));
  TEST_ASSERT_EQUAL_STRING("Device not found", err.c_str());
  TEST_ASSERT_EQUAL(ApiSendResolveStatus::BAD_REQUEST,
                    resolveRemoteApiCommand(devices, true, true, "Hybrid", "_", "", &req, &err));
  TEST_ASSERT_EQUAL_STRING("Command has no IR signal", err.c_str());
}

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_normalize_managed_config_path);
  RUN_TEST(test_build_upload_target_path);
  RUN_TEST(test_validate_config_file_content);
  RUN_TEST(test_populate_devices_json);
  RUN_TEST(test_resolve_remote_api_command_ir);
  RUN_TEST(test_resolve_remote_api_command_ble_and_hybrid);
  RUN_TEST(test_remote_send_queue_fifo_and_bounds);
  RUN_TEST(test_wave4_ble_fallback_and_macros);
  RUN_TEST(test_wave6_ble_shortcut_keys_and_aliases);
  RUN_TEST(test_wave6_ble_type_validation_and_resolve);
  RUN_TEST(test_wave6_ble_text_typer_state_machine);
  RUN_TEST(test_wave7_devices_json_includes_ble_slot_and_name);
  RUN_TEST(test_wave8_webhook_devices_json_and_resolve);
  RUN_TEST(test_ble_char_and_name_mapping_complete);
  RUN_TEST(test_web_api_paths_validation_and_resolve_edge_cases);
  return UNITY_END();
}
