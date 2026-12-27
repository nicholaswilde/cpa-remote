#include <unity.h>

#include <stdio.h>

#include <string>
#include <vector>

#include "config.h"
#include "config_loader.h"
#include "devices.h"
#include "macro_runner.h"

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
  return UNITY_END();
}
