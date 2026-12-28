#pragma once

#include <stddef.h>

#include <string>
#include <utility>
#include <vector>

#include "ir_types.h"

constexpr size_t MENU_ORDER_MAX_LEN = 512;

namespace menu_order_detail {

inline bool isAsciiSpace(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

inline char toLowerAscii(char c) {
  if (c >= 'A' && c <= 'Z') {
    return static_cast<char>(c - 'A' + 'a');
  }
  return c;
}

inline std::string trimAscii(const std::string& input) {
  size_t start = 0;
  while (start < input.size() && isAsciiSpace(input[start])) {
    ++start;
  }
  size_t end = input.size();
  while (end > start && isAsciiSpace(input[end - 1])) {
    --end;
  }
  return input.substr(start, end - start);
}

inline std::string toLowerCopy(const std::string& input) {
  std::string out;
  out.reserve(input.size());
  for (char c : input) {
    out.push_back(toLowerAscii(c));
  }
  return out;
}

inline std::string sanitizeEntryName(const std::string& input) {
  std::string out;
  out.reserve(input.size());
  for (char c : input) {
    out.push_back((c == '\r' || c == '\n') ? ' ' : c);
  }
  return trimAscii(out);
}

inline bool containsKey(const std::vector<std::string>& seen, const std::string& key) {
  for (const auto& existing : seen) {
    if (existing == key) {
      return true;
    }
  }
  return false;
}

}  // namespace menu_order_detail

inline std::vector<std::string> parseMenuOrder(const std::string& raw) {
  std::vector<std::string> out;
  std::vector<std::string> seen;
  size_t start = 0;
  while (start <= raw.size()) {
    const size_t nl = raw.find('\n', start);
    const std::string segment =
        (nl == std::string::npos) ? raw.substr(start) : raw.substr(start, nl - start);
    const std::string trimmed = menu_order_detail::trimAscii(segment);
    if (!trimmed.empty()) {
      const std::string key = menu_order_detail::toLowerCopy(trimmed);
      if (!menu_order_detail::containsKey(seen, key)) {
        seen.push_back(key);
        out.push_back(trimmed);
      }
    }
    if (nl == std::string::npos) {
      break;
    }
    start = nl + 1;
  }
  return out;
}

inline std::string serializeMenuOrder(const std::vector<std::string>& order) {
  std::string encoded;
  std::vector<std::string> seen;
  for (const auto& entry : order) {
    const std::string clean = menu_order_detail::sanitizeEntryName(entry);
    if (clean.empty()) {
      continue;
    }
    const std::string key = menu_order_detail::toLowerCopy(clean);
    if (menu_order_detail::containsKey(seen, key)) {
      continue;
    }
    const size_t addLen = clean.size() + (encoded.empty() ? 0 : 1);
    if (encoded.size() + addLen > MENU_ORDER_MAX_LEN) {
      break;
    }
    if (!encoded.empty()) {
      encoded.push_back('\n');
    }
    encoded += clean;
    seen.push_back(key);
  }
  return encoded;
}

inline size_t reorderableDeviceCount(const std::vector<Device>& devices) {
  size_t count = 0;
  for (const auto& dev : devices) {
    if (dev.mode != DeviceMode::SETTINGS) {
      ++count;
    }
  }
  return count;
}

inline void applyMenuOrder(std::vector<Device>* devices,
                           const std::vector<std::string>& savedOrder) {
  if (devices == nullptr || devices->empty()) {
    return;
  }

  std::vector<Device> remotes;
  std::vector<Device> settingsCards;
  remotes.reserve(devices->size());
  for (auto& dev : *devices) {
    if (dev.mode == DeviceMode::SETTINGS) {
      settingsCards.push_back(std::move(dev));
    } else {
      remotes.push_back(std::move(dev));
    }
  }

  std::vector<bool> placed(remotes.size(), false);
  std::vector<Device> ordered;
  ordered.reserve(remotes.size() + settingsCards.size());

  for (const auto& name : savedOrder) {
    const std::string needle =
        menu_order_detail::toLowerCopy(menu_order_detail::sanitizeEntryName(name));
    if (needle.empty()) {
      continue;
    }
    for (size_t i = 0; i < remotes.size(); ++i) {
      if (placed[i]) {
        continue;
      }
      const std::string cand =
          menu_order_detail::toLowerCopy(menu_order_detail::sanitizeEntryName(remotes[i].name));
      if (cand == needle) {
        ordered.push_back(std::move(remotes[i]));
        placed[i] = true;
        break;
      }
    }
  }

  for (size_t i = 0; i < remotes.size(); ++i) {
    if (!placed[i]) {
      ordered.push_back(std::move(remotes[i]));
    }
  }

  for (auto& card : settingsCards) {
    ordered.push_back(std::move(card));
  }

  *devices = std::move(ordered);
}

inline bool moveReorderableDevice(std::vector<Device>* devices, size_t fromIndex, int delta,
                                  size_t* newIndexOut = nullptr) {
  if (devices == nullptr || (delta != -1 && delta != 1) || fromIndex >= devices->size()) {
    return false;
  }
  if ((*devices)[fromIndex].mode == DeviceMode::SETTINGS) {
    return false;
  }
  if (fromIndex == 0 && delta < 0) {
    return false;
  }
  if (delta > 0 && fromIndex + 1 >= devices->size()) {
    return false;
  }
  const size_t targetIndex = delta < 0 ? (fromIndex - 1) : (fromIndex + 1);
  if ((*devices)[targetIndex].mode == DeviceMode::SETTINGS) {
    return false;
  }
  std::swap((*devices)[fromIndex], (*devices)[targetIndex]);
  if (newIndexOut != nullptr) {
    *newIndexOut = targetIndex;
  }
  return true;
}

inline std::vector<std::string> extractMenuOrder(const std::vector<Device>& devices) {
  std::vector<std::string> out;
  out.reserve(devices.size());
  for (const auto& dev : devices) {
    if (dev.mode != DeviceMode::SETTINGS) {
      out.push_back(dev.name);
    }
  }
  return out;
}

inline bool isDeviceVisibleInMenu(const Device& device) {
  return device.mode == DeviceMode::SETTINGS || !device.hidden;
}

inline void applyHiddenMenus(std::vector<Device>* devices,
                             const std::vector<std::string>& hiddenNames) {
  if (devices == nullptr) {
    return;
  }
  std::vector<std::string> keys;
  keys.reserve(hiddenNames.size());
  for (const auto& name : hiddenNames) {
    const std::string key =
        menu_order_detail::toLowerCopy(menu_order_detail::sanitizeEntryName(name));
    if (!key.empty()) {
      keys.push_back(key);
    }
  }
  for (auto& dev : *devices) {
    if (dev.mode == DeviceMode::SETTINGS) {
      dev.hidden = false;
      continue;
    }
    const std::string cand =
        menu_order_detail::toLowerCopy(menu_order_detail::sanitizeEntryName(dev.name));
    dev.hidden = !cand.empty() && menu_order_detail::containsKey(keys, cand);
  }
}

inline bool toggleDeviceHidden(std::vector<Device>* devices, size_t index) {
  if (devices == nullptr || index >= devices->size()) {
    return false;
  }
  if ((*devices)[index].mode == DeviceMode::SETTINGS) {
    return false;
  }
  (*devices)[index].hidden = !(*devices)[index].hidden;
  return true;
}

inline std::vector<std::string> extractHiddenMenus(const std::vector<Device>& devices) {
  std::vector<std::string> out;
  out.reserve(devices.size());
  for (const auto& dev : devices) {
    if (dev.mode != DeviceMode::SETTINGS && dev.hidden) {
      out.push_back(dev.name);
    }
  }
  return out;
}

inline size_t hiddenDeviceCount(const std::vector<Device>& devices) {
  size_t count = 0;
  for (const auto& dev : devices) {
    if (dev.mode != DeviceMode::SETTINGS && dev.hidden) {
      ++count;
    }
  }
  return count;
}

inline std::vector<size_t> visibleDeviceIndices(const std::vector<Device>& devices) {
  std::vector<size_t> out;
  out.reserve(devices.size());
  for (size_t i = 0; i < devices.size(); ++i) {
    if (isDeviceVisibleInMenu(devices[i])) {
      out.push_back(i);
    }
  }
  return out;
}

inline size_t ensureVisibleDeviceIndex(const std::vector<Device>& devices, size_t currentIndex) {
  if (currentIndex < devices.size() && isDeviceVisibleInMenu(devices[currentIndex])) {
    return currentIndex;
  }
  for (size_t i = 0; i < devices.size(); ++i) {
    if (isDeviceVisibleInMenu(devices[i])) {
      return i;
    }
  }
  return 0;
}

inline size_t stepVisibleDevice(const std::vector<Device>& devices, size_t currentIndex,
                                int delta) {
  const std::vector<size_t> visible = visibleDeviceIndices(devices);
  if (visible.empty()) {
    return 0;
  }
  size_t pos = visible.size();
  for (size_t i = 0; i < visible.size(); ++i) {
    if (visible[i] == currentIndex) {
      pos = i;
      break;
    }
  }
  if (pos >= visible.size()) {
    return visible[0];
  }
  if (delta < 0 && pos > 0) {
    return visible[pos - 1];
  }
  if (delta > 0 && pos + 1 < visible.size()) {
    return visible[pos + 1];
  }
  return visible[pos];
}
