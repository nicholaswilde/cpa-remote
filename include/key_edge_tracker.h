#pragma once

#include <stdint.h>

#include <algorithm>
#include <vector>

// Non-printable HID usages pushed into M5Cardputer KeysState::hid_keys alongside printable keys.
constexpr uint8_t KEY_EDGE_HID_ENTER = 0x28;
constexpr uint8_t KEY_EDGE_HID_BACKSPACE = 0x2a;
constexpr uint8_t KEY_EDGE_HID_TAB = 0x2b;

struct KeyEdgeSnapshot {
  bool tab = false;
  bool del = false;
  bool enter = false;
  std::vector<uint8_t> hidKeys;
  std::vector<char> word;
};

struct KeyEdgeDelta {
  bool tabPressed = false;
  bool delPressed = false;
  bool enterPressed = false;
  std::vector<char> newlyPressedWord;

  bool hasAnyNewPress() const {
    return tabPressed || delPressed || enterPressed || !newlyPressedWord.empty();
  }
};

class KeyEdgeTracker {
 public:
  void reset() {
    prevTab_ = false;
    prevDel_ = false;
    prevEnter_ = false;
    prevPrintableHid_.clear();
    prevWord_.clear();
  }

  KeyEdgeDelta update(const KeyEdgeSnapshot& curr) {
    KeyEdgeDelta delta;
    delta.tabPressed = curr.tab && !prevTab_;
    delta.delPressed = curr.del && !prevDel_;
    delta.enterPressed = curr.enter && !prevEnter_;

    std::vector<uint8_t> printableHid;
    printableHid.reserve(curr.hidKeys.size());
    for (uint8_t code : curr.hidKeys) {
      if (code != KEY_EDGE_HID_ENTER && code != KEY_EDGE_HID_BACKSPACE &&
          code != KEY_EDGE_HID_TAB) {
        printableHid.push_back(code);
      }
    }

    if (printableHid.size() == curr.word.size()) {
      for (size_t i = 0; i < curr.word.size(); ++i) {
        const uint8_t code = printableHid[i];
        if (std::find(prevPrintableHid_.begin(), prevPrintableHid_.end(), code) ==
            prevPrintableHid_.end()) {
          delta.newlyPressedWord.push_back(curr.word[i]);
        }
      }
    } else {
      for (char c : curr.word) {
        if (std::find(prevWord_.begin(), prevWord_.end(), c) == prevWord_.end()) {
          delta.newlyPressedWord.push_back(c);
        }
      }
    }

    prevTab_ = curr.tab;
    prevDel_ = curr.del;
    prevEnter_ = curr.enter;
    prevPrintableHid_ = std::move(printableHid);
    prevWord_ = curr.word;
    return delta;
  }

 private:
  bool prevTab_ = false;
  bool prevDel_ = false;
  bool prevEnter_ = false;
  std::vector<uint8_t> prevPrintableHid_;
  std::vector<char> prevWord_;
};

inline bool hasElapsedMs(uint32_t nowMs, uint32_t startMs, uint32_t durationMs) {
  return static_cast<int32_t>(nowMs - startMs) >= static_cast<int32_t>(durationMs);
}
