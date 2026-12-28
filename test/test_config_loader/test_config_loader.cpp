#include <unity.h>

#include <stdio.h>

#include <string>
#include <vector>

#include "config.h"
#include "config_loader.h"
#include "devices.h"
#include "ha_utils.h"
#include "macro_runner.h"
#include "web_api_utils.h"
#include "webhook_utils.h"

namespace {

const IrCommand* findCmdByLabel(const Device& dev, const char* label) {
  for (const auto& cmd : dev.commands) {
    if (cmd.label == label) {
      return &cmd;
    }
  }
  return nullptr;
}

const IrCommand* findCmdByKey(const Device& dev, char key) {
  for (const auto& cmd : dev.commands) {
    if (cmd.key == key) {
      return &cmd;
    }
  }
  return nullptr;
}

void test_json_full_config_and_hybrid_ref() {
  static constexpr const char* kJson = R"json({
    "ble_name": "living-room-remote",
    "default_device": "BLE Remote",
    "include_defaults": false,
    "devices": [
      {
        "name": "Multi IR",
        "subtitle": "All protocols",
        "mode": "ir",
        "accent": "green",
        "commands": [
          { "key": "enter", "label": "NEC", "protocol": "NEC", "code": "0x20DF10EF", "bits": 32 },
          { "key": "space", "label": "SAM", "protocol": "SAMSUNG", "code": 3772793023, "bits": 32 },
          { "key": "del", "label": "SONY", "protocol": "SONY", "code": "0xA90", "bits": 12 },
          { "key": "l", "label": "LG", "protocol": "LG", "code": "0x20DF10E" },
          { "key": "5", "label": "RC5", "protocol": "RC5", "code": "0x00C" },
          { "key": "6", "label": "RC6", "protocol": "RC6", "code": "0x800F040C" },
          { "key": "r", "label": "RAW", "protocol": "RAW", "freq": 38000, "raw": [9000, 4500, 560] },
          { "key": "`", "label": "BACKTICK", "protocol": "NEC", "code": "0x1" }
        ]
      },
      {
        "name": "BLE Remote",
        "mode": "ble",
        "hybrid_ir": "Multi IR"
      },
      {
        "name": "Inline BLE",
        "mode": "ble",
        "hybrid_ir": [
          { "key": "=", "label": "VOL+", "protocol": "NEC", "code": "0x20DF40BF", "bits": 32 }
        ]
      }
    ]
  })json";

  LoadedConfig cfg;
  TEST_ASSERT_TRUE(parseConfigJsonText(kJson, &cfg));
  TEST_ASSERT_EQUAL_STRING("living-room-remote", cfg.bleDeviceName.c_str());
  TEST_ASSERT_EQUAL_STRING("BLE Remote", cfg.defaultDevice.c_str());
  TEST_ASSERT_EQUAL_UINT(3, cfg.devices.size());

  const Device& multi = cfg.devices[0];
  TEST_ASSERT_EQUAL_UINT16(Catppuccin::Mocha::green, multi.accentColor);
  // Backtick key must be rejected.
  TEST_ASSERT_EQUAL_UINT(7, multi.commands.size());
  TEST_ASSERT_NULL(findCmdByLabel(multi, "BACKTICK"));

  const IrCommand* nec = findCmdByLabel(multi, "NEC");
  TEST_ASSERT_NOT_NULL(nec);
  TEST_ASSERT_EQUAL('\n', nec->key);
  TEST_ASSERT_EQUAL(IrProtocol::NEC, nec->protocol);
  TEST_ASSERT_EQUAL_UINT64(0x20DF10EFULL, nec->code);
  TEST_ASSERT_EQUAL_UINT16(32, nec->bits);

  const IrCommand* sam = findCmdByLabel(multi, "SAM");
  TEST_ASSERT_NOT_NULL(sam);
  TEST_ASSERT_EQUAL(' ', sam->key);
  TEST_ASSERT_EQUAL(IrProtocol::SAMSUNG, sam->protocol);
  TEST_ASSERT_EQUAL_UINT64(3772793023ULL, sam->code);

  const IrCommand* sony = findCmdByLabel(multi, "SONY");
  TEST_ASSERT_NOT_NULL(sony);
  TEST_ASSERT_EQUAL('\b', sony->key);
  TEST_ASSERT_EQUAL(IrProtocol::SONY, sony->protocol);
  TEST_ASSERT_EQUAL_UINT16(12, sony->bits);

  const IrCommand* lg = findCmdByLabel(multi, "LG");
  TEST_ASSERT_NOT_NULL(lg);
  TEST_ASSERT_EQUAL(IrProtocol::LG, lg->protocol);
  TEST_ASSERT_EQUAL_UINT16(28, lg->bits);

  const IrCommand* rc5 = findCmdByLabel(multi, "RC5");
  TEST_ASSERT_NOT_NULL(rc5);
  TEST_ASSERT_EQUAL(IrProtocol::RC5, rc5->protocol);
  TEST_ASSERT_EQUAL_UINT16(12, rc5->bits);

  const IrCommand* rc6 = findCmdByLabel(multi, "RC6");
  TEST_ASSERT_NOT_NULL(rc6);
  TEST_ASSERT_EQUAL(IrProtocol::RC6, rc6->protocol);
  TEST_ASSERT_EQUAL_UINT16(20, rc6->bits);

  const IrCommand* raw = findCmdByLabel(multi, "RAW");
  TEST_ASSERT_NOT_NULL(raw);
  TEST_ASSERT_EQUAL(IrProtocol::RAW, raw->protocol);
  TEST_ASSERT_EQUAL_UINT16(38000, raw->rawFreqHz);
  TEST_ASSERT_EQUAL_UINT(3, raw->rawData.size());
  TEST_ASSERT_EQUAL_UINT16(9000, raw->rawData[0]);
  TEST_ASSERT_EQUAL_UINT16(4500, raw->rawData[1]);
  TEST_ASSERT_EQUAL_UINT16(560, raw->rawData[2]);
  TEST_ASSERT_TRUE(raw->hasSignal());

  // Hybrid string reference copies commands from Multi IR.
  const Device& bleRef = cfg.devices[1];
  TEST_ASSERT_EQUAL(DeviceMode::BLE_KEYBOARD, bleRef.mode);
  TEST_ASSERT_EQUAL_UINT(7, bleRef.hybridIrCommands.size());

  // Inline hybrid_ir array parses directly.
  const Device& bleInline = cfg.devices[2];
  TEST_ASSERT_EQUAL_UINT(1, bleInline.hybridIrCommands.size());
  TEST_ASSERT_EQUAL('=', bleInline.hybridIrCommands[0].key);
  TEST_ASSERT_EQUAL_UINT64(0x20DF40BFULL, bleInline.hybridIrCommands[0].code);
}

void test_json_include_defaults_merges_without_duplicates() {
  static constexpr const char* kOnlyDefault = R"json({
    "default_device": "LG TV"
  })json";

  LoadedConfig cfg1;
  TEST_ASSERT_TRUE(parseConfigJsonText(kOnlyDefault, &cfg1));
  TEST_ASSERT_EQUAL_STRING("LG TV", cfg1.defaultDevice.c_str());
  TEST_ASSERT_EQUAL_UINT(3, cfg1.devices.size());

  static constexpr const char* kPartialMerge = R"json({
    "include_defaults": true,
    "devices": [
      {
        "name": "lg tv",
        "mode": "ir",
        "commands": [
          { "key": "p", "label": "CUSTOM_PWR", "protocol": "NEC", "code": "0x11223344", "bits": 32 }
        ]
      }
    ]
  })json";

  LoadedConfig cfg2;
  TEST_ASSERT_TRUE(parseConfigJsonText(kPartialMerge, &cfg2));
  TEST_ASSERT_EQUAL_UINT(3, cfg2.devices.size());
  TEST_ASSERT_EQUAL_STRING("lg tv", cfg2.devices[0].name.c_str());
  TEST_ASSERT_EQUAL_STRING("CUSTOM_PWR", cfg2.devices[0].commands[0].label.c_str());
}

void test_json_malformed_and_invalid_protocol() {
  LoadedConfig cfg;
  TEST_ASSERT_FALSE(parseConfigJsonText(nullptr, &cfg));
  TEST_ASSERT_FALSE(parseConfigJsonText("{bad json", &cfg));

  static constexpr const char* kUnknownProto = R"json({
    "include_defaults": false,
    "devices": [
      {
        "name": "Test",
        "mode": "ir",
        "commands": [
          { "key": "a", "label": "BAD", "protocol": "UNKNOWN_PROTO", "code": "0x1234" },
          { "key": "b", "label": "GOOD", "protocol": "NEC", "code": "0x20DF10EF" }
        ]
      }
    ]
  })json";

  TEST_ASSERT_TRUE(parseConfigJsonText(kUnknownProto, &cfg));
  TEST_ASSERT_EQUAL_UINT(1, cfg.devices[0].commands.size());
  TEST_ASSERT_EQUAL_STRING("GOOD", cfg.devices[0].commands[0].label.c_str());
}

void test_flipper_ir_lg_tv_nec_and_key_overrides() {
  static constexpr const char* kLgIr =
      "Filetype: IR signals file\n"
      "Version: 1\n"
      "#\n"
      "name: Power\n"
      "key: p\n"
      "type: parsed\n"
      "protocol: NEC\n"
      "address: 04 00 00 00\n"
      "command: 08 00 00 00\n"
      "name: Vol_up\n"
      "key: =\n"
      "type: parsed\n"
      "protocol: NEC\n"
      "address: 04 00 00 00\n"
      "command: 02 00 00 00\n"
      "name: Vol_dn\n"
      "key: -\n"
      "type: parsed\n"
      "protocol: NEC\n"
      "address: 04 00 00 00\n"
      "command: 03 00 00 00\n"
      "name: Mute\n"
      "key: m\n"
      "type: parsed\n"
      "protocol: NEC\n"
      "address: 04 00 00 00\n"
      "command: 09 00 00 00\n"
      "name: Input\n"
      "key: i\n"
      "type: parsed\n"
      "protocol: NEC\n"
      "address: 04 00 00 00\n"
      "command: 0B 00 00 00\n";

  Device dev;
  TEST_ASSERT_TRUE(parseFlipperIrText(kLgIr, "/remotes/lg_tv.ir", &dev));
  TEST_ASSERT_EQUAL_STRING("lg tv", dev.name.c_str());
  TEST_ASSERT_EQUAL(DeviceMode::IR, dev.mode);
  TEST_ASSERT_EQUAL_UINT(5, dev.commands.size());

  const IrCommand* pwr = findCmdByKey(dev, 'p');
  TEST_ASSERT_NOT_NULL(pwr);
  TEST_ASSERT_EQUAL_UINT64(0x20DF10EFULL, pwr->code);

  const IrCommand* volUp = findCmdByKey(dev, '=');
  TEST_ASSERT_NOT_NULL(volUp);
  TEST_ASSERT_EQUAL_UINT64(0x20DF40BFULL, volUp->code);

  const IrCommand* volDn = findCmdByKey(dev, '-');
  TEST_ASSERT_NOT_NULL(volDn);
  TEST_ASSERT_EQUAL_UINT64(0x20DFC03FULL, volDn->code);

  const IrCommand* mute = findCmdByKey(dev, 'm');
  TEST_ASSERT_NOT_NULL(mute);
  TEST_ASSERT_EQUAL_UINT64(0x20DF906FULL, mute->code);

  const IrCommand* input = findCmdByKey(dev, 'i');
  TEST_ASSERT_NOT_NULL(input);
  TEST_ASSERT_EQUAL_UINT64(0x20DFD02FULL, input->code);
}

void test_flipper_ir_all_protocols() {
  static constexpr const char* kAllIr =
      "Filetype: IR library file\r\n"
      "Version: 1\r\n"
      "name: NECextCmd\r\n"
      "type: parsed\r\n"
      "protocol: NECext\r\n"
      "address: 04 01 00 00\r\n"
      "command: 08 02 00 00\r\n"
      "name: SamCmd\r\n"
      "type: parsed\r\n"
      "protocol: Samsung32\r\n"
      "address: 07 00 00 00\r\n"
      "command: 02 00 00 00\r\n"
      "name: Sirc12\r\n"
      "type: parsed\r\n"
      "protocol: SIRC\r\n"
      "address: 01 00 00 00\r\n"
      "command: 15 00 00 00\r\n"
      "name: Sirc15\r\n"
      "type: parsed\r\n"
      "protocol: SIRC15\r\n"
      "address: 90 00 00 00\r\n"
      "command: 15 00 00 00\r\n"
      "name: Sirc20\r\n"
      "type: parsed\r\n"
      "protocol: SIRC20\r\n"
      "address: 3A 01 00 00\r\n"
      "command: 15 00 00 00\r\n"
      "name: Rc5Cmd\r\n"
      "type: parsed\r\n"
      "protocol: RC5\r\n"
      "address: 00 00 00 00\r\n"
      "command: 0C 00 00 00\r\n"
      "name: Rc5xCmd\r\n"
      "type: parsed\r\n"
      "protocol: RC5X\r\n"
      "address: 01 00 00 00\r\n"
      "command: 45 00 00 00\r\n"
      "name: Rc6Cmd\r\n"
      "type: parsed\r\n"
      "protocol: RC6\r\n"
      "address: 04 00 00 00\r\n"
      "command: 0C 00 00 00\r\n";

  Device dev;
  TEST_ASSERT_TRUE(parseFlipperIrText(kAllIr, "/remotes/all.ir", &dev));
  TEST_ASSERT_EQUAL_UINT(8, dev.commands.size());

  const IrCommand* necext = findCmdByLabel(dev, "NECextCmd");
  TEST_ASSERT_NOT_NULL(necext);
  TEST_ASSERT_EQUAL(IrProtocol::NEC, necext->protocol);
  TEST_ASSERT_EQUAL_UINT16(32, necext->bits);
  TEST_ASSERT_EQUAL_UINT64(0x20801040ULL, necext->code);

  const IrCommand* sam = findCmdByLabel(dev, "SamCmd");
  TEST_ASSERT_NOT_NULL(sam);
  TEST_ASSERT_EQUAL(IrProtocol::SAMSUNG, sam->protocol);
  TEST_ASSERT_EQUAL_UINT16(32, sam->bits);
  TEST_ASSERT_EQUAL_UINT64(0xE0E040BFULL, sam->code);

  const IrCommand* sirc12 = findCmdByLabel(dev, "Sirc12");
  TEST_ASSERT_NOT_NULL(sirc12);
  TEST_ASSERT_EQUAL(IrProtocol::SONY, sirc12->protocol);
  TEST_ASSERT_EQUAL_UINT16(12, sirc12->bits);
  TEST_ASSERT_EQUAL_UINT64(0xA90ULL, sirc12->code);

  const IrCommand* sirc15 = findCmdByLabel(dev, "Sirc15");
  TEST_ASSERT_NOT_NULL(sirc15);
  TEST_ASSERT_EQUAL(IrProtocol::SONY, sirc15->protocol);
  TEST_ASSERT_EQUAL_UINT16(15, sirc15->bits);
  TEST_ASSERT_EQUAL_UINT64(0x5409ULL, sirc15->code);

  const IrCommand* sirc20 = findCmdByLabel(dev, "Sirc20");
  TEST_ASSERT_NOT_NULL(sirc20);
  TEST_ASSERT_EQUAL(IrProtocol::SONY, sirc20->protocol);
  TEST_ASSERT_EQUAL_UINT16(20, sirc20->bits);
  TEST_ASSERT_EQUAL_UINT64(0xA8B90ULL, sirc20->code);

  const IrCommand* rc5 = findCmdByLabel(dev, "Rc5Cmd");
  TEST_ASSERT_NOT_NULL(rc5);
  TEST_ASSERT_EQUAL(IrProtocol::RC5, rc5->protocol);
  TEST_ASSERT_EQUAL_UINT16(12, rc5->bits);
  TEST_ASSERT_EQUAL_UINT64(0x00CULL, rc5->code);

  const IrCommand* rc5x = findCmdByLabel(dev, "Rc5xCmd");
  TEST_ASSERT_NOT_NULL(rc5x);
  TEST_ASSERT_EQUAL(IrProtocol::RC5, rc5x->protocol);
  TEST_ASSERT_EQUAL_UINT16(13, rc5x->bits);
  TEST_ASSERT_EQUAL_UINT64(0x1045ULL, rc5x->code);

  const IrCommand* rc6 = findCmdByLabel(dev, "Rc6Cmd");
  TEST_ASSERT_NOT_NULL(rc6);
  TEST_ASSERT_EQUAL(IrProtocol::RC6, rc6->protocol);
  TEST_ASSERT_EQUAL_UINT16(20, rc6->bits);
  TEST_ASSERT_EQUAL_UINT64(0x040CULL, rc6->code);
}

void test_flipper_ir_raw_and_errors() {
  static constexpr const char* kRawIr =
      "Filetype: IR signals file\n"
      "Version: 1\n"
      "name: RawValid\n"
      "type: raw\n"
      "frequency: 40000\n"
      "duty_cycle: 0.330000\n"
      "data: 9000 4500 560 1690\n"
      "name: RawBadFreq\n"
      "type: raw\n"
      "frequency: 500\n"
      "data: 1000 500\n"
      "name: RawEmpty\n"
      "type: raw\n"
      "frequency: 38000\n"
      "data: \n";

  Device dev;
  TEST_ASSERT_TRUE(parseFlipperIrText(kRawIr, "/remotes/raw_test.ir", &dev));
  TEST_ASSERT_EQUAL_UINT(2, dev.commands.size());
  TEST_ASSERT_EQUAL_UINT16(40000, dev.commands[0].rawFreqHz);
  TEST_ASSERT_EQUAL_UINT(4, dev.commands[0].rawData.size());
  TEST_ASSERT_EQUAL_UINT16(38000, dev.commands[1].rawFreqHz);
  TEST_ASSERT_EQUAL_UINT(2, dev.commands[1].rawData.size());

  TEST_ASSERT_FALSE(parseFlipperIrText("Filetype: Wrong\nVersion: 1\n", "/x.ir", &dev));
  TEST_ASSERT_FALSE(parseFlipperIrText("Filetype: IR signals file\nVersion: 2\n", "/x.ir", &dev));
  TEST_ASSERT_FALSE(parseFlipperIrText("Filetype: IR signals file\nVersion: 1\n", "/x.ir", &dev));
}

void test_flipper_ir_key_override_reserves_before_auto() {
  static constexpr const char* kCollideIr =
      "Filetype: IR signals file\n"
      "Version: 1\n"
      "name: Power\n"
      "type: parsed\n"
      "protocol: NEC\n"
      "address: 04 00 00 00\n"
      "command: 08 00 00 00\n"
      "name: CustomP\n"
      "key: p\n"
      "type: parsed\n"
      "protocol: NEC\n"
      "address: 04 00 00 00\n"
      "command: 09 00 00 00\n";

  Device dev;
  TEST_ASSERT_TRUE(parseFlipperIrText(kCollideIr, "/remotes/collide.ir", &dev));
  TEST_ASSERT_EQUAL_UINT(2, dev.commands.size());

  const IrCommand* power = findCmdByLabel(dev, "Power");
  const IrCommand* custom = findCmdByLabel(dev, "CustomP");
  TEST_ASSERT_NOT_NULL(power);
  TEST_ASSERT_NOT_NULL(custom);
  TEST_ASSERT_EQUAL('p', custom->key);
  TEST_ASSERT_NOT_EQUAL('p', power->key);
  TEST_ASSERT_NOT_EQUAL(0, power->key);
}

void test_startup_device_resolution() {
  std::vector<Device> devices = buildDefaultDevices();
  Device settings;
  settings.name = "Settings";
  settings.mode = DeviceMode::SETTINGS;
  devices.push_back(settings);

  TEST_ASSERT_EQUAL_INT(2, findDeviceIndexByName(devices, "lg tv"));
  TEST_ASSERT_EQUAL_INT(-1, findDeviceIndexByName(devices, "Settings"));
  TEST_ASSERT_EQUAL_INT(-1, findDeviceIndexByName(devices, "Missing"));

  // NVS overrides JSON default_device.
  StartupSelection s1 = resolveStartupDevice(devices, "LG TV", "BLE Remote");
  TEST_ASSERT_TRUE(s1.openRemote);
  TEST_ASSERT_EQUAL_UINT(2, s1.deviceIndex);

  // Missing NVS device falls back to JSON default_device.
  StartupSelection s2 = resolveStartupDevice(devices, "Old Removed TV", "BLE Remote");
  TEST_ASSERT_TRUE(s2.openRemote);
  TEST_ASSERT_EQUAL_UINT(1, s2.deviceIndex);

  // Settings card is ignored, falling back to launcher index 0.
  StartupSelection s3 = resolveStartupDevice(devices, "Settings", "Settings");
  TEST_ASSERT_FALSE(s3.openRemote);
  TEST_ASSERT_EQUAL_UINT(0, s3.deviceIndex);

  // Empty values return launcher index 0.
  StartupSelection s4 = resolveStartupDevice(devices, "", "");
  TEST_ASSERT_FALSE(s4.openRemote);
  TEST_ASSERT_EQUAL_UINT(0, s4.deviceIndex);

  // Hidden NVS/default devices are skipped, falling back to first visible device.
  devices[0].hidden = true;
  devices[2].hidden = true;
  StartupSelection s5 = resolveStartupDevice(devices, "LG TV", "Apple TV");
  TEST_ASSERT_FALSE(s5.openRemote);
  TEST_ASSERT_EQUAL_UINT(1, s5.deviceIndex);

  // When all remotes are hidden, startup lands on Settings.
  devices[1].hidden = true;
  StartupSelection s6 = resolveStartupDevice(devices, "BLE Remote", "LG TV");
  TEST_ASSERT_FALSE(s6.openRemote);
  TEST_ASSERT_EQUAL_UINT(3, s6.deviceIndex);
}

void test_wave4_protocols_json_and_flipper() {
  static constexpr const char* kJson = R"json({
    "include_defaults": false,
    "devices": [
      {
        "name": "AVR",
        "mode": "ir",
        "commands": [
          { "key": "1", "label": "PANA", "protocol": "PANASONIC", "code": "0x40040538BC81" },
          { "key": "2", "label": "KASEI", "protocol": "Kaseikyo", "code": "0x4004053BC0FE" },
          { "key": "3", "label": "JVC", "protocol": "JVC", "code": "0xC0E8" },
          { "key": "4", "label": "DENON", "protocol": "DENON", "code": "0x1210" },
          { "key": "5", "label": "SHARP", "protocol": "SHARP", "code": "0x41A2" }
        ]
      },
      {
        "name": "Activities",
        "mode": "macro",
        "commands": [
          {
            "key": "a",
            "label": "Watch ATV",
            "steps": [
              { "device": "AVR", "label": "PANA", "delay_ms": 2000 },
              { "delay_ms": 500 },
              { "device": "AVR", "key": "3", "delay_ms": 999999 }
            ]
          },
          { "key": "b", "label": "EmptyMacro", "steps": [] }
        ]
      }
    ]
  })json";

  LoadedConfig cfg;
  TEST_ASSERT_TRUE(parseConfigJsonText(kJson, &cfg));
  TEST_ASSERT_EQUAL_UINT(2, cfg.devices.size());

  const Device& avr = cfg.devices[0];
  const IrCommand* pana = findCmdByLabel(avr, "PANA");
  TEST_ASSERT_NOT_NULL(pana);
  TEST_ASSERT_EQUAL(IrProtocol::PANASONIC, pana->protocol);
  TEST_ASSERT_EQUAL_UINT16(48, pana->bits);
  TEST_ASSERT_EQUAL_UINT64(0x40040538BC81ULL, pana->code);
  TEST_ASSERT_EQUAL_STRING("PANASONIC", irProtocolName(IrProtocol::PANASONIC));

  const IrCommand* kasei = findCmdByLabel(avr, "KASEI");
  TEST_ASSERT_NOT_NULL(kasei);
  TEST_ASSERT_EQUAL(IrProtocol::PANASONIC, kasei->protocol);

  const IrCommand* jvc = findCmdByLabel(avr, "JVC");
  TEST_ASSERT_NOT_NULL(jvc);
  TEST_ASSERT_EQUAL(IrProtocol::JVC, jvc->protocol);
  TEST_ASSERT_EQUAL_UINT16(16, jvc->bits);
  TEST_ASSERT_EQUAL_STRING("JVC", irProtocolName(IrProtocol::JVC));

  const IrCommand* denon = findCmdByLabel(avr, "DENON");
  TEST_ASSERT_NOT_NULL(denon);
  TEST_ASSERT_EQUAL(IrProtocol::DENON, denon->protocol);
  TEST_ASSERT_EQUAL_UINT16(15, denon->bits);
  TEST_ASSERT_EQUAL_STRING("DENON", irProtocolName(IrProtocol::DENON));

  const IrCommand* sharp = findCmdByLabel(avr, "SHARP");
  TEST_ASSERT_NOT_NULL(sharp);
  TEST_ASSERT_EQUAL(IrProtocol::SHARP, sharp->protocol);
  TEST_ASSERT_EQUAL_UINT16(15, sharp->bits);
  TEST_ASSERT_EQUAL_STRING("SHARP", irProtocolName(IrProtocol::SHARP));

  const Device& act = cfg.devices[1];
  TEST_ASSERT_EQUAL(DeviceMode::IR, act.mode);
  TEST_ASSERT_EQUAL_UINT16(Theme::ACCENT_SETTINGS, act.accentColor);
  TEST_ASSERT_EQUAL_STRING("Macros", act.subtitle.c_str());
  TEST_ASSERT_EQUAL_UINT(1, act.commands.size());
  TEST_ASSERT_TRUE(act.commands[0].isMacro());
  TEST_ASSERT_TRUE(act.commands[0].hasSignal());
  TEST_ASSERT_EQUAL_UINT(3, act.commands[0].macroSteps.size());
  TEST_ASSERT_EQUAL_UINT32(2000, act.commands[0].macroSteps[0].delayMs);
  TEST_ASSERT_FALSE(act.commands[0].macroSteps[1].hasAction());
  TEST_ASSERT_EQUAL_UINT32(500, act.commands[0].macroSteps[1].delayMs);
  TEST_ASSERT_EQUAL_UINT32(MAX_MACRO_DELAY_MS, act.commands[0].macroSteps[2].delayMs);

  static constexpr const char* kFlipperWave4 =
      "Filetype: IR signals file\n"
      "Version: 1\n"
      "name: Pana\n"
      "type: parsed\n"
      "protocol: Kaseikyo\n"
      "address: AC 02 20 00\n"
      "command: D1 03 00 00\n"
      "name: Lg\n"
      "type: parsed\n"
      "protocol: LG\n"
      "address: 04 00 00 00\n"
      "command: 08 00 00 00\n"
      "name: Jvc\n"
      "type: parsed\n"
      "protocol: JVC\n"
      "address: 03 00 00 00\n"
      "command: 17 00 00 00\n"
      "name: Denon\n"
      "type: parsed\n"
      "protocol: Denon\n"
      "address: 04 00 00 00\n"
      "command: 21 00 00 00\n"
      "name: Sharp\n"
      "type: parsed\n"
      "protocol: Sharp\n"
      "address: 01 00 00 00\n"
      "command: 16 00 00 00\n"
      "name: Sirc15\n"
      "type: parsed\n"
      "protocol: SIRC15\n"
      "address: 90 00 00 00\n"
      "command: 15 00 00 00\n"
      "name: Sirc20\n"
      "type: parsed\n"
      "protocol: SIRC20\n"
      "address: 3A 01 00 00\n"
      "command: 15 00 00 00\n";

  Device irDev;
  TEST_ASSERT_TRUE(parseFlipperIrText(kFlipperWave4, "/remotes/wave4.ir", &irDev));
  TEST_ASSERT_EQUAL_UINT(7, irDev.commands.size());
  TEST_ASSERT_EQUAL_UINT64(0x40040538BC81ULL, findCmdByLabel(irDev, "Pana")->code);
  TEST_ASSERT_EQUAL_UINT64(0x0400088ULL, findCmdByLabel(irDev, "Lg")->code);
  TEST_ASSERT_EQUAL_UINT16(28, findCmdByLabel(irDev, "Lg")->bits);
  TEST_ASSERT_EQUAL_UINT64(0xC0E8ULL, findCmdByLabel(irDev, "Jvc")->code);
  TEST_ASSERT_EQUAL_UINT64(0x1210ULL, findCmdByLabel(irDev, "Denon")->code);
  TEST_ASSERT_EQUAL_UINT64(0x41A2ULL, findCmdByLabel(irDev, "Sharp")->code);
  TEST_ASSERT_EQUAL_UINT64(0x5409ULL, findCmdByLabel(irDev, "Sirc15")->code);
  TEST_ASSERT_EQUAL_UINT16(15, findCmdByLabel(irDev, "Sirc15")->bits);
  TEST_ASSERT_EQUAL_UINT64(0xA8B90ULL, findCmdByLabel(irDev, "Sirc20")->code);
  TEST_ASSERT_EQUAL_UINT16(20, findCmdByLabel(irDev, "Sirc20")->bits);
}

void test_wave6_macro_hold_text_parsing() {
  static constexpr const char* kJson = R"json({
    "include_defaults": false,
    "devices": [
      {
        "name": "Activities",
        "mode": "macro",
        "commands": [
          {
            "key": "1",
            "label": "Sleep",
            "steps": [
              { "device": "BLE Remote", "label": "HOME", "hold_ms": 1200, "delay_ms": 400 },
              { "device": "BLE Remote", "label": "HOME", "hold_ms": 99999 },
              { "text": "caf\u00e9" },
              { "text": "Severance", "clear": true, "submit": true, "delay_ms": 250 },
              { "clear": true },
              { "device": "LG TV", "label": "POWER" }
            ]
          }
        ]
      }
    ]
  })json";

  LoadedConfig cfg;
  TEST_ASSERT_TRUE(parseConfigJsonText(kJson, &cfg));
  TEST_ASSERT_EQUAL_UINT(1, cfg.devices.size());
  const IrCommand* macro = findCmdByKey(cfg.devices[0], '1');
  TEST_ASSERT_NOT_NULL(macro);
  TEST_ASSERT_TRUE(macro->isMacro());
  // Non-ASCII text step is skipped.
  TEST_ASSERT_EQUAL_UINT(5, macro->macroSteps.size());

  const MacroStep& s0 = macro->macroSteps[0];
  TEST_ASSERT_EQUAL_UINT32(1200, s0.holdMs);
  TEST_ASSERT_EQUAL_UINT32(400, s0.delayMs);
  TEST_ASSERT_FALSE(s0.hasTextAction());

  TEST_ASSERT_EQUAL_UINT32(MAX_MACRO_HOLD_MS, macro->macroSteps[1].holdMs);

  const MacroStep& s2 = macro->macroSteps[2];
  TEST_ASSERT_EQUAL_STRING("Severance", s2.text.c_str());
  TEST_ASSERT_TRUE(s2.clearBeforeType);
  TEST_ASSERT_TRUE(s2.submitAfterType);
  TEST_ASSERT_EQUAL_UINT32(250, s2.delayMs);
  TEST_ASSERT_TRUE(s2.hasAction());

  const MacroStep& s3 = macro->macroSteps[3];
  TEST_ASSERT_TRUE(s3.text.empty());
  TEST_ASSERT_TRUE(s3.clearBeforeType);
  TEST_ASSERT_TRUE(s3.hasTextAction());

  TEST_ASSERT_EQUAL_STRING("POWER", macro->macroSteps[4].label.c_str());
}

void test_wave6_apple_tv_learned_preset() {
  FILE* fp = fopen("examples/remotes/apple_tv_learned.ir", "rb");
  TEST_ASSERT_NOT_NULL_MESSAGE(fp, "run tests from repo root");
  std::string text;
  char buf[512];
  size_t n = 0;
  while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) {
    text.append(buf, n);
  }
  fclose(fp);

  Device dev;
  TEST_ASSERT_TRUE(parseFlipperIrText(text.c_str(), "/remotes/apple_tv_learned.ir", &dev));
  TEST_ASSERT_EQUAL_UINT(17, dev.commands.size());

  const char expectedKeys[] = {';', '.', ',', '/', '\n', '\b', ' ', 'p', 'x',
                               'b', 'f', '[', ']', '1',  '2',  'c', 'i'};
  for (char k : expectedKeys) {
    const IrCommand* cmd = findCmdByKey(dev, k);
    TEST_ASSERT_NOT_NULL(cmd);
    TEST_ASSERT_EQUAL(IrProtocol::NEC, cmd->protocol);
    TEST_ASSERT_EQUAL_UINT16(32, cmd->bits);
    TEST_ASSERT_TRUE(cmd->hasSignal());
    // Address 0x5A -> reversed 0x5A, inverse 0xA5
    TEST_ASSERT_EQUAL_UINT64(0x5AA5ULL, (cmd->code >> 16) & 0xFFFFULL);
  }
  for (size_t i = 0; i < dev.commands.size(); ++i) {
    for (size_t j = i + 1; j < dev.commands.size(); ++j) {
      TEST_ASSERT_NOT_EQUAL(dev.commands[i].key, dev.commands[j].key);
      TEST_ASSERT_NOT_EQUAL(dev.commands[i].code, dev.commands[j].code);
    }
  }
  TEST_ASSERT_EQUAL_UINT64(0x5AA5807FULL, findCmdByKey(dev, ';')->code);
}

void test_wave7_multi_host_ble_slots_json() {
  static constexpr const char* kJson = R"json({
    "ble_name": "cpa-remote",
    "include_defaults": false,
    "devices": [
      { "name": "Living ATV", "mode": "ble", "ble_slot": 0, "ble_name": "cpa-living" },
      { "name": "Bedroom ATV", "mode": "ble", "ble_slot": 2, "ble_name": "  cpa-bedroom  " },
      { "name": "Bad Slot ATV", "mode": "ble", "ble_slot": 9 }
    ]
  })json";

  LoadedConfig cfg;
  TEST_ASSERT_TRUE(parseConfigJsonText(kJson, &cfg));
  TEST_ASSERT_EQUAL_UINT(3, cfg.devices.size());

  TEST_ASSERT_EQUAL_UINT8(0, cfg.devices[0].bleSlot);
  TEST_ASSERT_EQUAL_STRING("cpa-living", cfg.devices[0].bleName.c_str());

  TEST_ASSERT_EQUAL_UINT8(2, cfg.devices[1].bleSlot);
  TEST_ASSERT_EQUAL_STRING("cpa-bedroom", cfg.devices[1].bleName.c_str());

  // Out-of-range ble_slot clamps to slot 0
  TEST_ASSERT_EQUAL_UINT8(0, cfg.devices[2].bleSlot);
  TEST_ASSERT_TRUE(cfg.devices[2].bleName.empty());
}

void test_wave8_webhooks_now_playing_and_stt_json() {
  static constexpr const char* kJson = R"json({
    "include_defaults": false,
    "now_playing_url": "http://192.168.1.50:8123/api/states/media_player.atv",
    "stt_url": "http://192.168.1.60:8080/inference",
    "stt_auth": "Bearer secret",
    "stt_model": "base.en",
    "stt_submit": true,
    "devices": [
      {
        "name": "Apps",
        "mode": "webhook",
        "commands": [
          {
            "key": "1",
            "label": "Plex",
            "url": "http://192.168.1.50:8123/api/webhook/plex",
            "method": "post",
            "body": {"app": "plex"},
            "headers": {"X-Source": "cpa-remote", "Bad\r\nKey": "x"}
          },
          {
            "key": "2",
            "label": "Ping",
            "url": "http://192.168.1.50:8080/ping",
            "method": "GET"
          },
          {
            "key": "3",
            "label": "BadHttps",
            "url": "https://192.168.1.50/secret"
          },
          {
            "key": "4",
            "label": "BadMethod",
            "url": "http://192.168.1.50/x",
            "method": "DELETE"
          }
        ]
      },
      {
        "name": "BLE Remote",
        "mode": "ble"
      },
      {
        "name": "BLE Two",
        "mode": "ble",
        "now_playing_url": "http://192.168.1.51:8080/now_playing"
      },
      {
        "name": "Activities",
        "mode": "macro",
        "commands": [
          {
            "key": "a",
            "label": "Movie",
            "steps": [
              {"label": "Lights", "url": "http://192.168.1.50:8123/api/webhook/dim", "delay_ms": 200},
              {"label": "Nested", "webhook": {"url": "http://192.168.1.50/nested", "body": "ok"}},
              {"label": "Bad", "url": "https://example.com/nope"}
            ]
          }
        ]
      }
    ]
  })json";

  LoadedConfig cfg;
  TEST_ASSERT_TRUE(parseConfigJsonText(kJson, &cfg));
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50:8123/api/states/media_player.atv",
                           cfg.nowPlayingUrl.c_str());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.60:8080/inference", cfg.sttUrl.c_str());
  TEST_ASSERT_EQUAL_STRING("Bearer secret", cfg.sttAuth.c_str());
  TEST_ASSERT_EQUAL_STRING("base.en", cfg.sttModel.c_str());
  TEST_ASSERT_TRUE(cfg.sttSubmit);

  TEST_ASSERT_EQUAL_UINT32(4, cfg.devices.size());
  TEST_ASSERT_EQUAL(DeviceMode::WEBHOOK, cfg.devices[0].mode);
  TEST_ASSERT_EQUAL_UINT32(2, cfg.devices[0].commands.size());
  TEST_ASSERT_TRUE(cfg.devices[0].commands[0].isWebhook());
  TEST_ASSERT_TRUE(cfg.devices[0].commands[0].hasSignal());
  TEST_ASSERT_EQUAL_STRING("POST", cfg.devices[0].commands[0].webhook.method.c_str());
  TEST_ASSERT_EQUAL_STRING("{\"app\":\"plex\"}", cfg.devices[0].commands[0].webhook.body.c_str());
  TEST_ASSERT_EQUAL_UINT32(1, cfg.devices[0].commands[0].webhook.headers.size());
  TEST_ASSERT_EQUAL_STRING("GET", cfg.devices[0].commands[1].webhook.method.c_str());

  // Top-level now_playing_url propagates to BLE devices without an override
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50:8123/api/states/media_player.atv",
                           cfg.devices[1].nowPlayingUrl.c_str());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.51:8080/now_playing",
                           cfg.devices[2].nowPlayingUrl.c_str());

  // Macro steps support both flat and nested webhook; HTTPS step rejected
  TEST_ASSERT_EQUAL_UINT32(2, cfg.devices[3].commands[0].macroSteps.size());
  TEST_ASSERT_TRUE(cfg.devices[3].commands[0].macroSteps[0].hasWebhookAction());
  TEST_ASSERT_TRUE(cfg.devices[3].commands[0].macroSteps[1].hasWebhookAction());
  TEST_ASSERT_EQUAL_STRING("ok", cfg.devices[3].commands[0].macroSteps[1].webhook.body.c_str());
}

void test_enum_labels_and_native_storage_stubs() {
  TEST_ASSERT_EQUAL_STRING("SD", configSourceLabel(ConfigSource::SD_CARD));
  TEST_ASSERT_EQUAL_STRING("FS", configSourceLabel(ConfigSource::LITTLEFS));
  TEST_ASSERT_EQUAL_STRING("", configSourceLabel(ConfigSource::BUILTIN));

  TEST_ASSERT_EQUAL_STRING("sd", configSourceName(ConfigSource::SD_CARD));
  TEST_ASSERT_EQUAL_STRING("littlefs", configSourceName(ConfigSource::LITTLEFS));
  TEST_ASSERT_EQUAL_STRING("builtin", configSourceName(ConfigSource::BUILTIN));

  TEST_ASSERT_EQUAL_STRING("sd", configStorageName(ConfigStorageTarget::SD_CARD));
  TEST_ASSERT_EQUAL_STRING("littlefs", configStorageName(ConfigStorageTarget::LITTLEFS));
  TEST_ASSERT_EQUAL_STRING("none", configStorageName(ConfigStorageTarget::NONE));

  TEST_ASSERT_EQUAL_STRING("NEC", irProtocolName(IrProtocol::NEC));
  TEST_ASSERT_EQUAL_STRING("SAMSUNG", irProtocolName(IrProtocol::SAMSUNG));
  TEST_ASSERT_EQUAL_STRING("SONY", irProtocolName(IrProtocol::SONY));
  TEST_ASSERT_EQUAL_STRING("LG", irProtocolName(IrProtocol::LG));
  TEST_ASSERT_EQUAL_STRING("RC5", irProtocolName(IrProtocol::RC5));
  TEST_ASSERT_EQUAL_STRING("RC6", irProtocolName(IrProtocol::RC6));
  TEST_ASSERT_EQUAL_STRING("PANASONIC", irProtocolName(IrProtocol::PANASONIC));
  TEST_ASSERT_EQUAL_STRING("JVC", irProtocolName(IrProtocol::JVC));
  TEST_ASSERT_EQUAL_STRING("DENON", irProtocolName(IrProtocol::DENON));
  TEST_ASSERT_EQUAL_STRING("SHARP", irProtocolName(IrProtocol::SHARP));
  TEST_ASSERT_EQUAL_STRING("RAW", irProtocolName(IrProtocol::RAW));
  TEST_ASSERT_EQUAL_STRING("NEC", irProtocolName(static_cast<IrProtocol>(99)));

  TEST_ASSERT_EQUAL_CHAR(0, parseKeySpec(nullptr));

  const ConfigFileList files = listConfigFiles();
  TEST_ASSERT_EQUAL(ConfigStorageTarget::NONE, files.storage);
  TEST_ASSERT_TRUE(files.files.empty());

  std::string content;
  ConfigStorageTarget target = ConfigStorageTarget::SD_CARD;
  TEST_ASSERT_FALSE(readConfigFile("/cpa-remote.json", nullptr, &target));
  TEST_ASSERT_FALSE(readConfigFile("/cpa-remote.json", &content, &target));
  TEST_ASSERT_EQUAL(ConfigStorageTarget::NONE, target);

  std::string err;
  TEST_ASSERT_FALSE(writeConfigFile("/bad/path.txt", "x", &target, &err));
  TEST_ASSERT_EQUAL_STRING("Invalid config path", err.c_str());
  TEST_ASSERT_FALSE(writeConfigFile("/bad/path.txt", "x", nullptr, nullptr));

  const std::string oversized(MAX_CONFIG_FILE_BYTES + 1, 'a');
  TEST_ASSERT_FALSE(writeConfigFile("/cpa-remote.json", oversized, &target, &err));
  TEST_ASSERT_EQUAL_STRING("File exceeds 64 KB limit", err.c_str());
  TEST_ASSERT_FALSE(writeConfigFile("/cpa-remote.json", oversized, nullptr, nullptr));

  target = ConfigStorageTarget::SD_CARD;
  TEST_ASSERT_FALSE(writeConfigFile("/cpa-remote.json", "{}", &target, &err));
  TEST_ASSERT_EQUAL(ConfigStorageTarget::NONE, target);
  TEST_ASSERT_EQUAL_STRING("Storage unavailable in native build", err.c_str());
  TEST_ASSERT_FALSE(writeConfigFile("/cpa-remote.json", "{}", nullptr, nullptr));

  TEST_ASSERT_FALSE(deleteConfigFile("/bad/path.txt", &target, &err));
  TEST_ASSERT_EQUAL_STRING("Invalid config path", err.c_str());
  TEST_ASSERT_FALSE(deleteConfigFile("/bad/path.txt", nullptr, nullptr));

  target = ConfigStorageTarget::SD_CARD;
  TEST_ASSERT_FALSE(deleteConfigFile("/cpa-remote.json", &target, &err));
  TEST_ASSERT_EQUAL(ConfigStorageTarget::NONE, target);
  TEST_ASSERT_EQUAL_STRING("Storage unavailable in native build", err.c_str());
  TEST_ASSERT_FALSE(deleteConfigFile("/cpa-remote.json", nullptr, nullptr));
}

void test_flipper_ir_auto_keys_and_edge_cases() {
  Device dev;
  TEST_ASSERT_FALSE(parseFlipperIrText(nullptr, "/remotes/x.ir", &dev));
  TEST_ASSERT_FALSE(
      parseFlipperIrText("Filetype: IR signals file\nVersion: 1\n", "/remotes/x.ir", nullptr));
  TEST_ASSERT_FALSE(parseFlipperIrText("Filetype: Wrong\nVersion: 1\n", "/remotes/x.ir", &dev));

  const char* kAutoIr =
      "Filetype: IR signals file\n"
      "Version: 1\n"
      "line without colon ignored\n"
      "#\n"
      "name: Vol+\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 01 00 00 00\n"
      "#\n"
      "name: Vol-Down\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 02 00 00 00\n"
      "#\n"
      "name: Vol-\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 03 00 00 00\n"
      "#\n"
      "name: Mute\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 04 00 00 00\n"
      "#\n"
      "name: Up\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 05 00 00 00\n"
      "#\n"
      "name: Down\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 06 00 00 00\n"
      "#\n"
      "name: Left\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 07 00 00 00\n"
      "#\n"
      "name: Right\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 08 00 00 00\n"
      "#\n"
      "name: OK\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 09 00 00 00\n"
      "#\n"
      "name: Play\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 0A 00 00 00\n"
      "#\n"
      "name: Menu\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 0B 00 00 00\n"
      "#\n"
      "name: Home\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 0C 00 00 00\n"
      "#\n"
      "name: Input\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 0D 00 00 00\n"
      "#\n"
      "name: Ch+\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 0E 00 00 00\n"
      "#\n"
      "name: Ch-\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 0F 00 00 00\n"
      "#\n"
      "name: 5\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 10 00 00 00\n"
      "#\n"
      "name: BadShort\ntype: parsed\nprotocol: NEC\naddress: 04 00\ncommand: 11 00 00 00\n"
      "#\n"
      "name: BadHex\ntype: parsed\nprotocol: NEC\naddress: 1FF 00 00 00\ncommand: 12 00 00 00\n"
      "#\n"
      "name: BadProto\ntype: parsed\nprotocol: UNKNOWN_PROTO\naddress: 04 00 00 00\ncommand: 13 00 00 00\n"
      "#\n"
      "name: RawTrail\ntype: raw\nfrequency: 38000\ndata: 9000 4500 abc 560   \n"
      "#\n"
      "name: RawSpace\ntype: raw\nfrequency: 38000\ndata: 9000 4500   \n";

  Device autoDev;
  TEST_ASSERT_TRUE(parseFlipperIrText(kAutoIr, "/remotes/auto.ir", &autoDev));
  TEST_ASSERT_EQUAL_CHAR('=', findCmdByLabel(autoDev, "Vol+")->key);
  TEST_ASSERT_EQUAL_CHAR('-', findCmdByLabel(autoDev, "Vol-")->key);
  TEST_ASSERT_EQUAL_CHAR('m', findCmdByLabel(autoDev, "Mute")->key);
  TEST_ASSERT_EQUAL_CHAR(';', findCmdByLabel(autoDev, "Up")->key);
  TEST_ASSERT_EQUAL_CHAR('.', findCmdByLabel(autoDev, "Down")->key);
  TEST_ASSERT_EQUAL_CHAR(',', findCmdByLabel(autoDev, "Left")->key);
  TEST_ASSERT_EQUAL_CHAR('/', findCmdByLabel(autoDev, "Right")->key);
  TEST_ASSERT_EQUAL_CHAR('\n', findCmdByLabel(autoDev, "OK")->key);
  TEST_ASSERT_EQUAL_CHAR(' ', findCmdByLabel(autoDev, "Play")->key);
  TEST_ASSERT_EQUAL_CHAR('\b', findCmdByLabel(autoDev, "Menu")->key);
  TEST_ASSERT_EQUAL_CHAR('h', findCmdByLabel(autoDev, "Home")->key);
  TEST_ASSERT_EQUAL_CHAR('i', findCmdByLabel(autoDev, "Input")->key);
  TEST_ASSERT_EQUAL_CHAR(']', findCmdByLabel(autoDev, "Ch+")->key);
  TEST_ASSERT_EQUAL_CHAR('[', findCmdByLabel(autoDev, "Ch-")->key);
  TEST_ASSERT_EQUAL_CHAR('5', findCmdByLabel(autoDev, "5")->key);
  TEST_ASSERT_NULL(findCmdByLabel(autoDev, "BadShort"));
  TEST_ASSERT_NULL(findCmdByLabel(autoDev, "BadHex"));
  TEST_ASSERT_NULL(findCmdByLabel(autoDev, "BadProto"));
  TEST_ASSERT_NOT_NULL(findCmdByLabel(autoDev, "RawTrail"));
  TEST_ASSERT_EQUAL_UINT32(2, findCmdByLabel(autoDev, "RawTrail")->rawData.size());
  TEST_ASSERT_NOT_NULL(findCmdByLabel(autoDev, "RawSpace"));
  TEST_ASSERT_EQUAL_UINT32(2, findCmdByLabel(autoDev, "RawSpace")->rawData.size());

  // Exhaust fallback key pool with >60 distinct unmapped buttons
  std::string many = "Filetype: IR signals file\nVersion: 1\n";
  for (int i = 0; i < 70; ++i) {
    char buf[160];
    snprintf(buf, sizeof(buf),
             "#\nname: Btn%d\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: %02X 00 00 00\n",
             i, static_cast<unsigned>(i));
    many += buf;
  }
  Device fullDev;
  TEST_ASSERT_TRUE(parseFlipperIrText(many.c_str(), "/remotes/full.ir", &fullDev));
  TEST_ASSERT_GREATER_THAN_UINT32(0, fullDev.commands.size());
  TEST_ASSERT_LESS_THAN_UINT32(70, fullDev.commands.size());
}

void test_json_validation_limits_and_edge_cases() {
  LoadedConfig emptyCfg;
  TEST_ASSERT_FALSE(parseConfigJsonText(R"({"include_defaults":false,"devices":[]})", &emptyCfg));

  std::string rawArr = "[";
  for (size_t i = 0; i < 520; ++i) {
    if (i > 0) {
      rawArr += ",";
    }
    rawArr += "500";
  }
  rawArr += "]";

  std::string stepsArr = "[";
  for (size_t i = 0; i < 18; ++i) {
    if (i > 0) {
      stepsArr += ",";
    }
    if (i == 0) {
      stepsArr += R"({"label":"BadWH","webhook":{"url":""}})";
    } else {
      stepsArr += R"({"device":"TV","label":"OK","delay_ms":10})";
    }
  }
  stepsArr += "]";

  const std::string longBody(MAX_WEBHOOK_BODY_LEN + 10, 'x');
  const std::string json =
      std::string(R"({
        "include_defaults": false,
        "devices": [
          {"name": "", "mode": "ir", "commands": []},
          {
            "name": "EdgeTV",
            "mode": "ir",
            "color": "notacolor",
            "commands": [
              {"key": "a", "label": "", "protocol": "NEC", "code": "0x20DF10EF"},
              {"key": "b", "label": "NegInt", "protocol": "NEC", "code": -5},
              {"key": "c", "label": "NegStr", "protocol": "NEC", "code": "-1"},
              {"key": "d", "label": "SpaceOk", "protocol": "NEC", "code": "123  "},
              {"key": "e", "label": "TrailJunk", "protocol": "NEC", "code": "123abc"},
              {"key": "f", "label": "NonDigit", "protocol": "NEC", "code": "xyz"},
              {"key": "g", "label": "PosInt", "protocol": "NEC", "code": 42},
              {"key": "r", "label": "LongRaw", "protocol": "RAW", "raw": )") +
      rawArr +
      R"(}
            ]
          },
          {
            "name": "EdgeWH",
            "mode": "webhook",
            "commands": [
              {"key": "1", "label": "EmptyUrl", "url": ""},
              {"key": "2", "label": "TooLong", "url": "http://192.168.1.50/a", "body": ")" +
      longBody +
      R"("},
              {
                "key": "3",
                "label": "ValidCT",
                "url": "http://192.168.1.50/ok",
                "content_type": "text/plain",
                "body": "hi",
                "headers": {
                  "X-1": "1",
                  "X-Null": null,
                  "X-2": "2",
                  "X-3": "3",
                  "X-4": "4",
                  "X-5": "5"
                }
              },
              {
                "key": "4",
                "label": "BadCT",
                "url": "http://192.168.1.50/ct",
                "content_type": "text/plain\r\nBad: 1"
              }
            ]
          },
          {
            "name": "EdgeMacro",
            "mode": "macro",
            "commands": [
              {"key": "m", "label": "ManySteps", "steps": )" +
      stepsArr +
      R"(}
            ]
          }
        ]
      })";

  LoadedConfig cfg;
  TEST_ASSERT_TRUE(parseConfigJsonText(json.c_str(), &cfg));
  TEST_ASSERT_EQUAL_UINT32(3, cfg.devices.size());

  const Device& tv = cfg.devices[0];
  TEST_ASSERT_EQUAL_STRING("EdgeTV", tv.name.c_str());
  TEST_ASSERT_NOT_NULL(findCmdByLabel(tv, "SpaceOk"));
  TEST_ASSERT_EQUAL_UINT64(123, findCmdByLabel(tv, "SpaceOk")->code);
  TEST_ASSERT_NOT_NULL(findCmdByLabel(tv, "PosInt"));
  TEST_ASSERT_EQUAL_UINT64(42, findCmdByLabel(tv, "PosInt")->code);
  TEST_ASSERT_EQUAL_UINT64(0, findCmdByLabel(tv, "NegInt")->code);
  TEST_ASSERT_EQUAL_UINT64(0, findCmdByLabel(tv, "NegStr")->code);
  TEST_ASSERT_EQUAL_UINT64(0, findCmdByLabel(tv, "TrailJunk")->code);
  TEST_ASSERT_EQUAL_UINT64(0, findCmdByLabel(tv, "NonDigit")->code);
  TEST_ASSERT_NOT_NULL(findCmdByLabel(tv, "LongRaw"));
  TEST_ASSERT_EQUAL_UINT32(512, findCmdByLabel(tv, "LongRaw")->rawData.size());

  const Device& wh = cfg.devices[1];
  TEST_ASSERT_NULL(findCmdByLabel(wh, "EmptyUrl"));
  TEST_ASSERT_NULL(findCmdByLabel(wh, "TooLong"));
  const IrCommand* validCt = findCmdByLabel(wh, "ValidCT");
  TEST_ASSERT_NOT_NULL(validCt);
  TEST_ASSERT_EQUAL_STRING("text/plain", validCt->webhook.contentType.c_str());
  TEST_ASSERT_EQUAL_UINT32(MAX_WEBHOOK_HEADERS, validCt->webhook.headers.size());
  const IrCommand* badCt = findCmdByLabel(wh, "BadCT");
  TEST_ASSERT_NOT_NULL(badCt);
  TEST_ASSERT_TRUE(badCt->webhook.contentType.empty());

  const Device& macro = cfg.devices[2];
  TEST_ASSERT_EQUAL_UINT32(MAX_MACRO_STEPS, macro.commands[0].macroSteps.size());
}

void test_home_assistant_shorthand_and_nvs_fallback() {
  const std::string longJwt = "testjwt." + std::string(240, 'z');
  const std::string json = R"({
        "include_defaults": false,
        "ha_url": "http://192.168.1.50:8123/",
        "ha_state_poll": true,
        "devices": [
          {
            "name": "Lights",
            "mode": "ha",
            "domain": "light",
            "service": "toggle",
            "commands": [
              { "key": "1", "label": "Living", "entity_id": "light.living_room" },
              {
                "key": "2",
                "label": "Dim Desk",
                "service": "turn_on",
                "entity_id": "light.desk",
                "data": { "brightness_pct": 30 }
              },
              { "key": "3", "label": "Fan", "entity_id": "switch.fan", "domain": "switch" },
              {
                "key": "4",
                "label": "Raw Hook",
                "url": "http://192.168.1.50:8123/api/webhook/custom",
                "entity_id": "light.kitchen"
              },
              { "key": "5", "label": "Bad Entity", "entity_id": "not_an_entity" }
            ]
          },
          {
            "name": "Scenes",
            "mode": "home_assistant",
            "state_poll": false,
            "commands": [
              { "key": "1", "label": "Movie", "entity_id": "script.movie_night", "service": "turn_on" },
              { "key": "2", "label": "Missing Svc", "entity_id": "light.hall" }
            ]
          },
          {
            "name": "Routines",
            "mode": "macro",
            "commands": [
              {
                "key": "1",
                "label": "Evening",
                "steps": [
                  { "label": "Lamp On", "entity_id": "light.lamp", "service": "turn_on", "delay_ms": 200 },
                  { "label": "Invalid Step", "entity_id": "light.hall" }
                ]
              }
            ]
          }
        ]
      })";

  // Token provided via NVS fallback instead of JSON
  HaCredentials fallbackHa;
  fallbackHa.url = "http://10.0.0.5:8123";
  fallbackHa.token = longJwt;

  LoadedConfig cfg;
  TEST_ASSERT_TRUE(parseConfigJsonText(json.c_str(), &cfg, fallbackHa));
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50:8123", cfg.haUrl.c_str());
  TEST_ASSERT_TRUE(cfg.haToken.empty());
  TEST_ASSERT_TRUE(cfg.haStatePoll);
  TEST_ASSERT_EQUAL_UINT32(3, cfg.devices.size());

  const Device& lights = cfg.devices[0];
  TEST_ASSERT_EQUAL(DeviceMode::WEBHOOK, lights.mode);
  TEST_ASSERT_EQUAL_STRING("Home Assistant", lights.subtitle.c_str());
  TEST_ASSERT_TRUE(lights.haStatePoll);
  TEST_ASSERT_EQUAL_UINT32(4, lights.commands.size());

  const IrCommand* living = findCmdByLabel(lights, "Living");
  TEST_ASSERT_NOT_NULL(living);
  TEST_ASSERT_TRUE(living->isWebhook());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50:8123/api/services/light/toggle",
                           living->webhook.url.c_str());
  TEST_ASSERT_EQUAL_STRING("light.living_room", living->haEntityId.c_str());
  TEST_ASSERT_EQUAL_STRING("{\"entity_id\":\"light.living_room\"}", living->webhook.body.c_str());
  TEST_ASSERT_EQUAL_UINT32(1, living->webhook.headers.size());
  TEST_ASSERT_EQUAL_STRING((std::string("Bearer ") + longJwt).c_str(),
                           living->webhook.headers[0].value.c_str());

  const IrCommand* dimDesk = findCmdByLabel(lights, "Dim Desk");
  TEST_ASSERT_NOT_NULL(dimDesk);
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50:8123/api/services/light/turn_on",
                           dimDesk->webhook.url.c_str());
  JsonDocument dimBody;
  TEST_ASSERT_FALSE(deserializeJson(dimBody, dimDesk->webhook.body));
  TEST_ASSERT_EQUAL_INT(30, dimBody["brightness_pct"].as<int>());
  TEST_ASSERT_EQUAL_STRING("light.desk", dimBody["entity_id"].as<const char*>());

  const IrCommand* fan = findCmdByLabel(lights, "Fan");
  TEST_ASSERT_NOT_NULL(fan);
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50:8123/api/services/switch/toggle",
                           fan->webhook.url.c_str());

  const IrCommand* rawHook = findCmdByLabel(lights, "Raw Hook");
  TEST_ASSERT_NOT_NULL(rawHook);
  TEST_ASSERT_EQUAL_STRING("light.kitchen", rawHook->haEntityId.c_str());

  const Device& scenes = cfg.devices[1];
  TEST_ASSERT_FALSE(scenes.haStatePoll);
  TEST_ASSERT_EQUAL_UINT32(1, scenes.commands.size());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50:8123/api/services/script/turn_on",
                           scenes.commands[0].webhook.url.c_str());

  const Device& routines = cfg.devices[2];
  TEST_ASSERT_EQUAL_UINT32(1, routines.commands[0].macroSteps.size());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50:8123/api/services/light/turn_on",
                           routines.commands[0].macroSteps[0].webhook.url.c_str());

  // Missing ha_url with no fallback must reject HA shorthand
  const char* noUrlJson = R"({
        "include_defaults": false,
        "devices": [
          {
            "name": "NoHaUrl",
            "mode": "ha",
            "commands": [
              { "key": "1", "label": "Lamp", "domain": "light", "service": "toggle", "entity_id": "light.lamp" }
            ]
          }
        ]
      })";
  LoadedConfig noUrlCfg;
  TEST_ASSERT_TRUE(parseConfigJsonText(noUrlJson, &noUrlCfg));
  TEST_ASSERT_TRUE(noUrlCfg.devices[0].commands.empty());
}

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_json_full_config_and_hybrid_ref);
  RUN_TEST(test_json_include_defaults_merges_without_duplicates);
  RUN_TEST(test_json_malformed_and_invalid_protocol);
  RUN_TEST(test_flipper_ir_lg_tv_nec_and_key_overrides);
  RUN_TEST(test_flipper_ir_all_protocols);
  RUN_TEST(test_flipper_ir_raw_and_errors);
  RUN_TEST(test_flipper_ir_key_override_reserves_before_auto);
  RUN_TEST(test_startup_device_resolution);
  RUN_TEST(test_wave4_protocols_json_and_flipper);
  RUN_TEST(test_wave6_macro_hold_text_parsing);
  RUN_TEST(test_wave6_apple_tv_learned_preset);
  RUN_TEST(test_wave7_multi_host_ble_slots_json);
  RUN_TEST(test_wave8_webhooks_now_playing_and_stt_json);
  RUN_TEST(test_enum_labels_and_native_storage_stubs);
  RUN_TEST(test_flipper_ir_auto_keys_and_edge_cases);
  RUN_TEST(test_json_validation_limits_and_edge_cases);
  RUN_TEST(test_home_assistant_shorthand_and_nvs_fallback);
  return UNITY_END();
}
