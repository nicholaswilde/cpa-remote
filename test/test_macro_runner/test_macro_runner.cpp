#include <unity.h>

#include <vector>

#include "macro_runner.h"

namespace {

void test_macro_runner_sequence_and_delays() {
  MacroRunner runner;
  MacroStep step;
  size_t num = 0;
  size_t total = 0;

  TEST_ASSERT_FALSE(runner.isActive());
  TEST_ASSERT_EQUAL(MacroTickResult::IDLE, runner.tick(0, &step, &num, &total));

  MacroStep s1;
  s1.device = "LG TV";
  s1.label = "POWER";
  s1.delayMs = 2000;

  MacroStep sDelay;
  sDelay.delayMs = 500;

  MacroStep s2;
  s2.device = "Apple TV";
  s2.key = '\n';

  runner.start("Watch ATV", "Activities", {s1, sDelay, s2}, 1000);
  TEST_ASSERT_TRUE(runner.isActive());
  TEST_ASSERT_EQUAL_STRING("Watch ATV", runner.label().c_str());
  TEST_ASSERT_EQUAL_STRING("Activities", runner.ownerDevice().c_str());

  TEST_ASSERT_EQUAL(MacroTickResult::RUN_STEP, runner.tick(1000, &step, &num, &total));
  TEST_ASSERT_EQUAL_STRING("LG TV", step.device.c_str());
  TEST_ASSERT_EQUAL_STRING("POWER", step.label.c_str());
  TEST_ASSERT_EQUAL_UINT(1, num);
  TEST_ASSERT_EQUAL_UINT(3, total);

  TEST_ASSERT_EQUAL(MacroTickResult::WAITING, runner.tick(2999, &step, &num, &total));

  // Standalone delay step
  TEST_ASSERT_EQUAL(MacroTickResult::WAITING, runner.tick(3000, &step, &num, &total));
  TEST_ASSERT_EQUAL(MacroTickResult::WAITING, runner.tick(3499, &step, &num, &total));

  // Action step with default gap
  TEST_ASSERT_EQUAL(MacroTickResult::RUN_STEP, runner.tick(3500, &step, &num, &total));
  TEST_ASSERT_EQUAL_STRING("Apple TV", step.device.c_str());
  TEST_ASSERT_EQUAL_CHAR('\n', step.key);
  TEST_ASSERT_EQUAL_UINT(3, num);

  TEST_ASSERT_EQUAL(MacroTickResult::WAITING,
                    runner.tick(3500 + MACRO_DEFAULT_STEP_GAP_MS - 1, &step, &num, &total));
  TEST_ASSERT_EQUAL(MacroTickResult::COMPLETED,
                    runner.tick(3500 + MACRO_DEFAULT_STEP_GAP_MS, &step, &num, &total));
  TEST_ASSERT_FALSE(runner.isActive());
}

void test_macro_runner_wraparound_and_abort() {
  MacroRunner runner;
  MacroStep s1;
  s1.device = "LG TV";
  s1.label = "POWER";
  s1.delayMs = 500;

  MacroStep s2;
  s2.device = "LG TV";
  s2.label = "INPUT";

  const uint32_t startMs = 0xFFFFFF00U;
  runner.start("WrapTest", "Activities", {s1, s2}, startMs);
  MacroStep out;
  size_t num = 0;
  size_t total = 0;

  TEST_ASSERT_EQUAL(MacroTickResult::RUN_STEP, runner.tick(startMs, &out, &num, &total));
  TEST_ASSERT_EQUAL(MacroTickResult::WAITING, runner.tick(startMs + 499U, &out, &num, &total));
  runner.abort();
  TEST_ASSERT_FALSE(runner.isActive());
  TEST_ASSERT_EQUAL(MacroTickResult::IDLE, runner.tick(startMs + 500U, &out, &num, &total));
}

void test_macro_runner_empty_and_cap() {
  MacroRunner runner;
  runner.start("Empty", "Act", {}, 0);
  TEST_ASSERT_FALSE(runner.isActive());

  std::vector<MacroStep> many;
  for (size_t i = 0; i < MAX_MACRO_STEPS + 5; ++i) {
    MacroStep s;
    s.device = "TV";
    s.key = 'p';
    many.push_back(s);
  }
  runner.start("Many", "Act", many, 0);
  MacroStep out;
  size_t num = 0;
  size_t total = 0;
  TEST_ASSERT_EQUAL(MacroTickResult::RUN_STEP, runner.tick(0, &out, &num, &total));
  TEST_ASSERT_EQUAL_UINT(MAX_MACRO_STEPS, total);
}

void test_wave6_macro_hold_and_text() {
  MacroRunner runner;
  MacroStep hold;
  hold.device = "BLE Remote";
  hold.label = "HOME";
  hold.holdMs = 1200;
  hold.delayMs = 400;

  MacroStep typed;
  typed.text = "abc";
  typed.holdMs = 900;  // ignored for text steps

  MacroStep last;
  last.device = "LG TV";
  last.label = "POWER";

  MacroStep out;
  size_t num = 0;
  size_t total = 0;
  runner.start("Sleep", "Activities", {hold, typed, last}, 0);

  TEST_ASSERT_EQUAL(MacroTickResult::HOLD_START, runner.tick(0, &out, &num, &total));
  TEST_ASSERT_EQUAL_STRING("HOME", out.label.c_str());
  TEST_ASSERT_EQUAL_UINT(1, num);
  TEST_ASSERT_TRUE(runner.isHolding());
  TEST_ASSERT_EQUAL(MacroTickResult::WAITING, runner.tick(1199, &out, &num, &total));

  TEST_ASSERT_EQUAL(MacroTickResult::HOLD_RELEASE, runner.tick(1200, &out, &num, &total));
  TEST_ASSERT_EQUAL_STRING("HOME", out.label.c_str());
  TEST_ASSERT_EQUAL_UINT(1, num);
  TEST_ASSERT_FALSE(runner.isHolding());

  // Post-hold delay_ms applies before next step
  TEST_ASSERT_EQUAL(MacroTickResult::WAITING, runner.tick(1599, &out, &num, &total));
  TEST_ASSERT_EQUAL(MacroTickResult::RUN_STEP, runner.tick(1600, &out, &num, &total));
  TEST_ASSERT_TRUE(out.hasTextAction());
  TEST_ASSERT_EQUAL_STRING("abc", out.text.c_str());
  TEST_ASSERT_FALSE(runner.isHolding());

  // Text typing finished later: caller reschedules from completion time
  runner.delayNextStepFrom(5000, 0);
  TEST_ASSERT_EQUAL(MacroTickResult::WAITING,
                    runner.tick(5000 + MACRO_DEFAULT_STEP_GAP_MS - 1, &out, &num, &total));
  TEST_ASSERT_EQUAL(MacroTickResult::RUN_STEP,
                    runner.tick(5000 + MACRO_DEFAULT_STEP_GAP_MS, &out, &num, &total));
  TEST_ASSERT_EQUAL_STRING("POWER", out.label.c_str());
  TEST_ASSERT_EQUAL(MacroTickResult::COMPLETED, runner.tick(10000, &out, &num, &total));
}

void test_wave6_macro_hold_cap_and_abort() {
  MacroRunner runner;
  MacroStep hold;
  hold.key = 'h';
  hold.holdMs = MAX_MACRO_HOLD_MS + 5000;
  MacroStep out;
  size_t num = 0;
  size_t total = 0;
  runner.start("Cap", "Act", {hold}, 0);
  TEST_ASSERT_EQUAL(MacroTickResult::HOLD_START, runner.tick(0, &out, &num, &total));
  TEST_ASSERT_EQUAL(MacroTickResult::WAITING,
                    runner.tick(MAX_MACRO_HOLD_MS - 1, &out, &num, &total));
  TEST_ASSERT_EQUAL(MacroTickResult::HOLD_RELEASE,
                    runner.tick(MAX_MACRO_HOLD_MS, &out, &num, &total));

  runner.start("Abort", "Act", {hold}, 0);
  TEST_ASSERT_EQUAL(MacroTickResult::HOLD_START, runner.tick(0, &out, &num, &total));
  TEST_ASSERT_TRUE(runner.isHolding());
  runner.abort();
  TEST_ASSERT_FALSE(runner.isHolding());
  TEST_ASSERT_FALSE(runner.isActive());
  // delayNextStepFrom is a no-op when idle
  runner.delayNextStepFrom(100, 100);
  TEST_ASSERT_EQUAL(MacroTickResult::IDLE, runner.tick(500, &out, &num, &total));
}

void test_wave8_macro_webhook_step() {
  MacroStep wh;
  wh.label = "Dim Lights";
  wh.webhook.url = "http://192.168.1.50:8123/api/webhook/dim";
  wh.webhook.method = "POST";
  wh.holdMs = 500;
  wh.delayMs = 300;

  MacroRunner runner;
  runner.start("Movie", "Activities", {wh}, 0);
  MacroStep out;
  size_t num = 0;
  size_t total = 0;

  TEST_ASSERT_EQUAL(MacroTickResult::RUN_STEP, runner.tick(0, &out, &num, &total));
  TEST_ASSERT_TRUE(out.hasWebhookAction());
  TEST_ASSERT_EQUAL_UINT32(1, num);
  TEST_ASSERT_EQUAL_UINT32(1, total);
  TEST_ASSERT_FALSE(runner.isHolding());
  TEST_ASSERT_EQUAL(MacroTickResult::WAITING, runner.tick(100, &out, &num, &total));
  TEST_ASSERT_EQUAL(MacroTickResult::COMPLETED, runner.tick(300, &out, &num, &total));
}

void test_noop_step_and_null_output_pointers() {
  MacroStep noop;
  MacroStep hold;
  hold.key = 'h';
  hold.holdMs = 100;

  MacroRunner runner;
  runner.start("Noop", "Act", {noop, hold}, 0);
  TEST_ASSERT_EQUAL(MacroTickResult::HOLD_START, runner.tick(0, nullptr, nullptr, nullptr));
  TEST_ASSERT_EQUAL(MacroTickResult::HOLD_RELEASE, runner.tick(100, nullptr, nullptr, nullptr));
  TEST_ASSERT_EQUAL(MacroTickResult::COMPLETED, runner.tick(500, nullptr, nullptr, nullptr));

  MacroStep tap;
  tap.key = 'p';
  runner.start("Tap", "Act", {tap}, 0);
  TEST_ASSERT_EQUAL(MacroTickResult::RUN_STEP, runner.tick(0, nullptr, nullptr, nullptr));
  TEST_ASSERT_EQUAL(MacroTickResult::COMPLETED, runner.tick(500, nullptr, nullptr, nullptr));
}

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_macro_runner_sequence_and_delays);
  RUN_TEST(test_macro_runner_wraparound_and_abort);
  RUN_TEST(test_macro_runner_empty_and_cap);
  RUN_TEST(test_wave6_macro_hold_and_text);
  RUN_TEST(test_wave6_macro_hold_cap_and_abort);
  RUN_TEST(test_wave8_macro_webhook_step);
  RUN_TEST(test_noop_step_and_null_output_pointers);
  return UNITY_END();
}
