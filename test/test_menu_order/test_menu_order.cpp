#include <unity.h>

#include <string>
#include <vector>

#include "menu_order_utils.h"

namespace {

Device makeDevice(const char* name, DeviceMode mode = DeviceMode::IR) {
  Device d;
  d.name = name;
  d.mode = mode;
  return d;
}

void test_parse_and_serialize_menu_order() {
  TEST_ASSERT_TRUE(parseMenuOrder("").empty());
  TEST_ASSERT_TRUE(parseMenuOrder("  \r\n\t\n  ").empty());

  const std::vector<std::string> parsed =
      parseMenuOrder("  BLE Remote\r\n\napple tv\nApple TV\n  LG TV  \n");
  TEST_ASSERT_EQUAL_UINT32(3, parsed.size());
  TEST_ASSERT_EQUAL_STRING("BLE Remote", parsed[0].c_str());
  TEST_ASSERT_EQUAL_STRING("apple tv", parsed[1].c_str());
  TEST_ASSERT_EQUAL_STRING("LG TV", parsed[2].c_str());

  const std::string encoded = serializeMenuOrder({"  BLE\nRemote  ", "", "ble remote", "LG TV"});
  TEST_ASSERT_EQUAL_STRING("BLE Remote\nLG TV", encoded.c_str());

  std::vector<std::string> longNames;
  for (int i = 0; i < 40; ++i) {
    longNames.push_back(std::string("DeviceName_") + std::to_string(i) + "_ABCDEFGH");
  }
  const std::string capped = serializeMenuOrder(longNames);
  TEST_ASSERT_TRUE(capped.size() <= MENU_ORDER_MAX_LEN);
  const std::vector<std::string> roundTripped = parseMenuOrder(capped);
  TEST_ASSERT_TRUE(!roundTripped.empty());
  for (size_t i = 0; i < roundTripped.size(); ++i) {
    TEST_ASSERT_EQUAL_STRING(longNames[i].c_str(), roundTripped[i].c_str());
  }
}

void test_apply_menu_order_reorders_and_pins_settings_last() {
  std::vector<Device> devices = {
      makeDevice("Apple TV"),
      makeDevice("BLE Remote", DeviceMode::BLE_KEYBOARD),
      makeDevice("LG TV"),
      makeDevice("Settings", DeviceMode::SETTINGS),
  };

  applyMenuOrder(&devices, {"BLE Remote", "Apple TV", "LG TV"});
  TEST_ASSERT_EQUAL_UINT32(4, devices.size());
  TEST_ASSERT_EQUAL_STRING("BLE Remote", devices[0].name.c_str());
  TEST_ASSERT_EQUAL_STRING("Apple TV", devices[1].name.c_str());
  TEST_ASSERT_EQUAL_STRING("LG TV", devices[2].name.c_str());
  TEST_ASSERT_EQUAL_INT(static_cast<int>(DeviceMode::SETTINGS), static_cast<int>(devices[3].mode));
}

void test_apply_menu_order_settings_always_last_even_when_listed() {
  std::vector<Device> devices = {
      makeDevice("Settings", DeviceMode::SETTINGS),
      makeDevice("Apple TV"),
      makeDevice("LG TV"),
  };

  applyMenuOrder(&devices, {"Settings", "LG TV"});
  TEST_ASSERT_EQUAL_UINT32(3, devices.size());
  TEST_ASSERT_EQUAL_STRING("LG TV", devices[0].name.c_str());
  TEST_ASSERT_EQUAL_STRING("Apple TV", devices[1].name.c_str());
  TEST_ASSERT_EQUAL_INT(static_cast<int>(DeviceMode::SETTINGS), static_cast<int>(devices[2].mode));

  // Empty saved order still keeps Settings last
  devices = {
      makeDevice("Settings", DeviceMode::SETTINGS),
      makeDevice("Apple TV"),
      makeDevice("BLE Remote", DeviceMode::BLE_KEYBOARD),
  };
  applyMenuOrder(&devices, {});
  TEST_ASSERT_EQUAL_STRING("Apple TV", devices[0].name.c_str());
  TEST_ASSERT_EQUAL_STRING("BLE Remote", devices[1].name.c_str());
  TEST_ASSERT_EQUAL_INT(static_cast<int>(DeviceMode::SETTINGS), static_cast<int>(devices[2].mode));
}

void test_apply_menu_order_skips_unknown_and_appends_new_devices() {
  std::vector<Device> devices = {
      makeDevice("Apple TV"),
      makeDevice("Receiver"),
      makeDevice("LG TV"),
      makeDevice("Projector"),
      makeDevice("Settings", DeviceMode::SETTINGS),
  };

  applyMenuOrder(&devices, {"  lg tv  ", "Deleted Device", "APPLE TV"});
  TEST_ASSERT_EQUAL_UINT32(5, devices.size());
  TEST_ASSERT_EQUAL_STRING("LG TV", devices[0].name.c_str());
  TEST_ASSERT_EQUAL_STRING("Apple TV", devices[1].name.c_str());
  TEST_ASSERT_EQUAL_STRING("Receiver", devices[2].name.c_str());
  TEST_ASSERT_EQUAL_STRING("Projector", devices[3].name.c_str());
  TEST_ASSERT_EQUAL_INT(static_cast<int>(DeviceMode::SETTINGS), static_cast<int>(devices[4].mode));
}

void test_move_reorderable_device_and_bounds() {
  std::vector<Device> devices = {
      makeDevice("Apple TV"),
      makeDevice("BLE Remote", DeviceMode::BLE_KEYBOARD),
      makeDevice("LG TV"),
      makeDevice("Settings", DeviceMode::SETTINGS),
  };

  size_t newIdx = 99;
  TEST_ASSERT_FALSE(moveReorderableDevice(&devices, 0, -1, &newIdx));
  TEST_ASSERT_FALSE(moveReorderableDevice(&devices, 2, 1, &newIdx));  // Would swap with Settings
  TEST_ASSERT_FALSE(moveReorderableDevice(&devices, 3, -1, &newIdx)); // Source is Settings
  TEST_ASSERT_FALSE(moveReorderableDevice(&devices, 1, 0, &newIdx));
  TEST_ASSERT_FALSE(moveReorderableDevice(&devices, 1, 2, &newIdx));
  TEST_ASSERT_FALSE(moveReorderableDevice(nullptr, 0, 1, &newIdx));

  TEST_ASSERT_TRUE(moveReorderableDevice(&devices, 1, -1, &newIdx));
  TEST_ASSERT_EQUAL_UINT32(0, newIdx);
  TEST_ASSERT_EQUAL_STRING("BLE Remote", devices[0].name.c_str());
  TEST_ASSERT_EQUAL_STRING("Apple TV", devices[1].name.c_str());

  TEST_ASSERT_TRUE(moveReorderableDevice(&devices, 1, 1, &newIdx));
  TEST_ASSERT_EQUAL_UINT32(2, newIdx);
  TEST_ASSERT_EQUAL_STRING("LG TV", devices[1].name.c_str());
  TEST_ASSERT_EQUAL_STRING("Apple TV", devices[2].name.c_str());
  TEST_ASSERT_EQUAL_INT(static_cast<int>(DeviceMode::SETTINGS), static_cast<int>(devices[3].mode));

  std::vector<Device> empty;
  TEST_ASSERT_FALSE(moveReorderableDevice(&empty, 0, 1));
  std::vector<Device> single = {makeDevice("Only")};
  TEST_ASSERT_FALSE(moveReorderableDevice(&single, 0, 1));
  TEST_ASSERT_FALSE(moveReorderableDevice(&single, 0, -1));
}

void test_extract_and_roundtrip_excludes_settings() {
  std::vector<Device> devices = {
      makeDevice("BLE Remote", DeviceMode::BLE_KEYBOARD),
      makeDevice("Apple TV"),
      makeDevice("LG TV"),
      makeDevice("Settings", DeviceMode::SETTINGS),
  };

  TEST_ASSERT_EQUAL_UINT32(3, reorderableDeviceCount(devices));
  const std::vector<std::string> extracted = extractMenuOrder(devices);
  TEST_ASSERT_EQUAL_UINT32(3, extracted.size());
  TEST_ASSERT_EQUAL_STRING("BLE Remote", extracted[0].c_str());
  TEST_ASSERT_EQUAL_STRING("Apple TV", extracted[1].c_str());
  TEST_ASSERT_EQUAL_STRING("LG TV", extracted[2].c_str());

  const std::vector<std::string> roundTripped = parseMenuOrder(serializeMenuOrder(extracted));
  std::vector<Device> reloaded = {
      makeDevice("Apple TV"),
      makeDevice("LG TV"),
      makeDevice("BLE Remote", DeviceMode::BLE_KEYBOARD),
      makeDevice("Settings", DeviceMode::SETTINGS),
  };
  applyMenuOrder(&reloaded, roundTripped);
  TEST_ASSERT_EQUAL_STRING("BLE Remote", reloaded[0].name.c_str());
  TEST_ASSERT_EQUAL_STRING("Apple TV", reloaded[1].name.c_str());
  TEST_ASSERT_EQUAL_STRING("LG TV", reloaded[2].name.c_str());
  TEST_ASSERT_EQUAL_INT(static_cast<int>(DeviceMode::SETTINGS), static_cast<int>(reloaded[3].mode));
}

void test_apply_hidden_menus_and_settings_always_visible() {
  std::vector<Device> devices = {
      makeDevice("Apple TV"),
      makeDevice("BLE Remote", DeviceMode::BLE_KEYBOARD),
      makeDevice("LG TV"),
      makeDevice("Settings", DeviceMode::SETTINGS),
  };
  devices[3].hidden = true;  // Must be forced visible

  applyHiddenMenus(&devices, {"  lg tv  ", "Settings", "Unknown"});
  TEST_ASSERT_FALSE(devices[0].hidden);
  TEST_ASSERT_FALSE(devices[1].hidden);
  TEST_ASSERT_TRUE(devices[2].hidden);
  TEST_ASSERT_FALSE(devices[3].hidden);
  TEST_ASSERT_TRUE(isDeviceVisibleInMenu(devices[3]));
  TEST_ASSERT_EQUAL_UINT32(1, hiddenDeviceCount(devices));

  const std::vector<std::string> extracted = extractHiddenMenus(devices);
  TEST_ASSERT_EQUAL_UINT32(1, extracted.size());
  TEST_ASSERT_EQUAL_STRING("LG TV", extracted[0].c_str());

  const std::vector<std::string> roundTripped = parseMenuOrder(serializeMenuOrder(extracted));
  applyHiddenMenus(&devices, roundTripped);
  TEST_ASSERT_TRUE(devices[2].hidden);
  TEST_ASSERT_FALSE(devices[3].hidden);

  TEST_ASSERT_FALSE(toggleDeviceHidden(&devices, 3));  // Settings cannot be hidden
  TEST_ASSERT_FALSE(toggleDeviceHidden(&devices, 99));
  TEST_ASSERT_FALSE(toggleDeviceHidden(nullptr, 0));
  TEST_ASSERT_TRUE(toggleDeviceHidden(&devices, 0));
  TEST_ASSERT_TRUE(devices[0].hidden);
  TEST_ASSERT_TRUE(toggleDeviceHidden(&devices, 2));
  TEST_ASSERT_FALSE(devices[2].hidden);
  TEST_ASSERT_EQUAL_UINT32(1, hiddenDeviceCount(devices));
}

void test_visible_navigation_skips_hidden_and_handles_all_hidden() {
  std::vector<Device> devices = {
      makeDevice("Apple TV"),
      makeDevice("BLE Remote", DeviceMode::BLE_KEYBOARD),
      makeDevice("LG TV"),
      makeDevice("Settings", DeviceMode::SETTINGS),
  };
  devices[0].hidden = true;
  devices[2].hidden = true;

  const std::vector<size_t> visible = visibleDeviceIndices(devices);
  TEST_ASSERT_EQUAL_UINT32(2, visible.size());
  TEST_ASSERT_EQUAL_UINT32(1, visible[0]);
  TEST_ASSERT_EQUAL_UINT32(3, visible[1]);

  TEST_ASSERT_EQUAL_UINT32(1, ensureVisibleDeviceIndex(devices, 0));
  TEST_ASSERT_EQUAL_UINT32(1, ensureVisibleDeviceIndex(devices, 2));
  TEST_ASSERT_EQUAL_UINT32(3, ensureVisibleDeviceIndex(devices, 3));
  TEST_ASSERT_EQUAL_UINT32(1, ensureVisibleDeviceIndex(devices, 99));

  TEST_ASSERT_EQUAL_UINT32(1, stepVisibleDevice(devices, 1, -1));
  TEST_ASSERT_EQUAL_UINT32(3, stepVisibleDevice(devices, 1, 1));
  TEST_ASSERT_EQUAL_UINT32(1, stepVisibleDevice(devices, 3, -1));
  TEST_ASSERT_EQUAL_UINT32(3, stepVisibleDevice(devices, 3, 1));
  TEST_ASSERT_EQUAL_UINT32(1, stepVisibleDevice(devices, 0, 1));  // Snaps to first visible

  // Hide all remotes -> Settings remains visible and selectable
  devices[1].hidden = true;
  const std::vector<size_t> onlySettings = visibleDeviceIndices(devices);
  TEST_ASSERT_EQUAL_UINT32(1, onlySettings.size());
  TEST_ASSERT_EQUAL_UINT32(3, onlySettings[0]);
  TEST_ASSERT_EQUAL_UINT32(3, ensureVisibleDeviceIndex(devices, 0));
  TEST_ASSERT_EQUAL_UINT32(3, stepVisibleDevice(devices, 3, -1));
  TEST_ASSERT_EQUAL_UINT32(3, stepVisibleDevice(devices, 3, 1));
}

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_parse_and_serialize_menu_order);
  RUN_TEST(test_apply_menu_order_reorders_and_pins_settings_last);
  RUN_TEST(test_apply_menu_order_settings_always_last_even_when_listed);
  RUN_TEST(test_apply_menu_order_skips_unknown_and_appends_new_devices);
  RUN_TEST(test_move_reorderable_device_and_bounds);
  RUN_TEST(test_extract_and_roundtrip_excludes_settings);
  RUN_TEST(test_apply_hidden_menus_and_settings_always_visible);
  RUN_TEST(test_visible_navigation_skips_hidden_and_handles_all_hidden);
  return UNITY_END();
}
