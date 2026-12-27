#include <unity.h>

#include "key_edge_tracker.h"

namespace {

constexpr uint8_t HID_A = 0x04;
constexpr uint8_t HID_COMMA = 0x36;
constexpr uint8_t HID_DOT = 0x37;

void test_fn_arrow_release_does_not_refire() {
  KeyEdgeTracker tracker;

  // 0 -> 1 [Fn]
  KeyEdgeDelta d1 = tracker.update(KeyEdgeSnapshot{false, false, false, {}, {}});
  TEST_ASSERT_FALSE(d1.hasAnyNewPress());

  // 1 -> 2 [Fn + ,]
  KeyEdgeDelta d2 = tracker.update(KeyEdgeSnapshot{false, false, false, {HID_COMMA}, {','}});
  TEST_ASSERT_TRUE(d2.hasAnyNewPress());
  TEST_ASSERT_EQUAL_UINT(1, d2.newlyPressedWord.size());
  TEST_ASSERT_EQUAL_CHAR(',', d2.newlyPressedWord[0]);

  // 2 -> 1 [,] (Fn released before arrow)
  KeyEdgeDelta d3 = tracker.update(KeyEdgeSnapshot{false, false, false, {HID_COMMA}, {','}});
  TEST_ASSERT_FALSE(d3.hasAnyNewPress());

  // 1 -> 0
  tracker.reset();
}

void test_fn_held_repeated_taps() {
  KeyEdgeTracker tracker;

  // Fn pressed
  TEST_ASSERT_FALSE(tracker.update(KeyEdgeSnapshot{false, false, false, {}, {}}).hasAnyNewPress());

  // Tap ,
  KeyEdgeDelta d1 = tracker.update(KeyEdgeSnapshot{false, false, false, {HID_COMMA}, {','}});
  TEST_ASSERT_EQUAL_UINT(1, d1.newlyPressedWord.size());
  TEST_ASSERT_EQUAL_CHAR(',', d1.newlyPressedWord[0]);

  // Release , while Fn stays held
  TEST_ASSERT_FALSE(tracker.update(KeyEdgeSnapshot{false, false, false, {}, {}}).hasAnyNewPress());

  // Tap , again
  KeyEdgeDelta d2 = tracker.update(KeyEdgeSnapshot{false, false, false, {HID_COMMA}, {','}});
  TEST_ASSERT_EQUAL_UINT(1, d2.newlyPressedWord.size());
  TEST_ASSERT_EQUAL_CHAR(',', d2.newlyPressedWord[0]);

  // Release , then tap .
  TEST_ASSERT_FALSE(tracker.update(KeyEdgeSnapshot{false, false, false, {}, {}}).hasAnyNewPress());
  KeyEdgeDelta d3 = tracker.update(KeyEdgeSnapshot{false, false, false, {HID_DOT}, {'.'}});
  TEST_ASSERT_EQUAL_UINT(1, d3.newlyPressedWord.size());
  TEST_ASSERT_EQUAL_CHAR('.', d3.newlyPressedWord[0]);
}

void test_arrow_rollover_no_refire() {
  KeyEdgeTracker tracker;

  // Press ,
  KeyEdgeDelta d1 = tracker.update(KeyEdgeSnapshot{false, false, false, {HID_COMMA}, {','}});
  TEST_ASSERT_EQUAL_UINT(1, d1.newlyPressedWord.size());
  TEST_ASSERT_EQUAL_CHAR(',', d1.newlyPressedWord[0]);

  // Press . while , still held
  KeyEdgeDelta d2 =
      tracker.update(KeyEdgeSnapshot{false, false, false, {HID_COMMA, HID_DOT}, {',', '.'}});
  TEST_ASSERT_EQUAL_UINT(1, d2.newlyPressedWord.size());
  TEST_ASSERT_EQUAL_CHAR('.', d2.newlyPressedWord[0]);

  // Release , while . still held
  KeyEdgeDelta d3 = tracker.update(KeyEdgeSnapshot{false, false, false, {HID_DOT}, {'.'}});
  TEST_ASSERT_FALSE(d3.hasAnyNewPress());
}

void test_shift_release_does_not_emit_lowercase() {
  KeyEdgeTracker tracker;

  // Shift + a -> 'A' with physical HID_A
  KeyEdgeDelta d1 = tracker.update(KeyEdgeSnapshot{false, false, false, {HID_A}, {'A'}});
  TEST_ASSERT_EQUAL_UINT(1, d1.newlyPressedWord.size());
  TEST_ASSERT_EQUAL_CHAR('A', d1.newlyPressedWord[0]);

  // Release Shift before releasing 'a' -> 'a' with same physical HID_A
  KeyEdgeDelta d2 = tracker.update(KeyEdgeSnapshot{false, false, false, {HID_A}, {'a'}});
  TEST_ASSERT_FALSE(d2.hasAnyNewPress());
}

void test_modifier_del_chord_release_does_not_refire_del() {
  KeyEdgeTracker tracker;

  // Ctrl + Del / Opt + Del
  KeyEdgeDelta d1 =
      tracker.update(KeyEdgeSnapshot{false, true, false, {KEY_EDGE_HID_BACKSPACE}, {}});
  TEST_ASSERT_TRUE(d1.delPressed);
  TEST_ASSERT_FALSE(d1.tabPressed);
  TEST_ASSERT_FALSE(d1.enterPressed);

  // Release modifier while Del stays held
  KeyEdgeDelta d2 =
      tracker.update(KeyEdgeSnapshot{false, true, false, {KEY_EDGE_HID_BACKSPACE}, {}});
  TEST_ASSERT_FALSE(d2.hasAnyNewPress());
}

void test_special_keys_and_mixed_hid_filter_and_reset() {
  KeyEdgeTracker tracker;

  // Enter + , together: non-printable HID filtered so printable index aligns with word
  KeyEdgeDelta d1 = tracker.update(
      KeyEdgeSnapshot{true, true, true, {KEY_EDGE_HID_TAB, KEY_EDGE_HID_BACKSPACE,
                                         KEY_EDGE_HID_ENTER, HID_COMMA},
                      {','}});
  TEST_ASSERT_TRUE(d1.tabPressed);
  TEST_ASSERT_TRUE(d1.delPressed);
  TEST_ASSERT_TRUE(d1.enterPressed);
  TEST_ASSERT_EQUAL_UINT(1, d1.newlyPressedWord.size());
  TEST_ASSERT_EQUAL_CHAR(',', d1.newlyPressedWord[0]);

  // Staying held emits nothing
  KeyEdgeDelta d2 = tracker.update(
      KeyEdgeSnapshot{true, true, true, {KEY_EDGE_HID_TAB, KEY_EDGE_HID_BACKSPACE,
                                         KEY_EDGE_HID_ENTER, HID_COMMA},
                      {','}});
  TEST_ASSERT_FALSE(d2.hasAnyNewPress());

  // After reset, pressing again emits edges
  tracker.reset();
  KeyEdgeDelta d3 = tracker.update(KeyEdgeSnapshot{true, false, true, {KEY_EDGE_HID_TAB, KEY_EDGE_HID_ENTER}, {}});
  TEST_ASSERT_TRUE(d3.tabPressed);
  TEST_ASSERT_FALSE(d3.delPressed);
  TEST_ASSERT_TRUE(d3.enterPressed);
}

void test_has_elapsed_ms_underflow_and_wraparound() {
  // Stale `now` behind `startMs` must not underflow to a huge elapsed duration.
  TEST_ASSERT_FALSE(hasElapsedMs(10000U, 10024U, 400U));
  TEST_ASSERT_FALSE(hasElapsedMs(10399U, 10000U, 400U));
  TEST_ASSERT_TRUE(hasElapsedMs(10400U, 10000U, 400U));

  // Wraparound across uint32_t max (0xFFFFFFFF -> 0).
  TEST_ASSERT_FALSE(hasElapsedMs(0x0000008FU, 0xFFFFFF00U, 400U));
  TEST_ASSERT_TRUE(hasElapsedMs(0x00000090U, 0xFFFFFF00U, 400U));
}

void test_mismatched_hid_size_falls_back_to_word_diff() {
  KeyEdgeTracker tracker;
  KeyEdgeDelta d1 = tracker.update(KeyEdgeSnapshot{false, false, false, {}, {'a'}});
  TEST_ASSERT_EQUAL_UINT(1, d1.newlyPressedWord.size());
  TEST_ASSERT_EQUAL_CHAR('a', d1.newlyPressedWord[0]);

  KeyEdgeDelta d2 = tracker.update(KeyEdgeSnapshot{false, false, false, {}, {'a', 'b'}});
  TEST_ASSERT_EQUAL_UINT(1, d2.newlyPressedWord.size());
  TEST_ASSERT_EQUAL_CHAR('b', d2.newlyPressedWord[0]);
}

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_fn_arrow_release_does_not_refire);
  RUN_TEST(test_fn_held_repeated_taps);
  RUN_TEST(test_arrow_rollover_no_refire);
  RUN_TEST(test_shift_release_does_not_emit_lowercase);
  RUN_TEST(test_modifier_del_chord_release_does_not_refire_del);
  RUN_TEST(test_special_keys_and_mixed_hid_filter_and_reset);
  RUN_TEST(test_has_elapsed_ms_underflow_and_wraparound);
  RUN_TEST(test_mismatched_hid_size_falls_back_to_word_diff);
  return UNITY_END();
}
