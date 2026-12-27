#include <unity.h>

#include "imu_gesture.h"

namespace {

void test_stationary_noise_does_not_wake() {
  ImuGestureDetector det;
  // Seed baseline
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.0f, 0.0f, 1.0f, 0, true, true, false));
  // Small table vibrations below threshold
  for (uint32_t t = 100; t <= 1000; t += 100) {
    const float jitter = (t % 200 == 0) ? 0.03f : -0.03f;
    TEST_ASSERT_EQUAL(ImuGestureEvent::NONE,
                      det.update(jitter, -jitter, 1.0f + jitter, t, true, true, false));
  }
}

void test_pickup_wake_requires_sustained_motion_and_respects_cooldown_and_wrap() {
  ImuGestureDetector det;
  det.update(0.0f, 0.0f, 1.0f, 0, true, true, false);

  // Single bump must not trigger wake
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.4f, 0.0f, 1.0f, 100, true, true, false));
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.4f, 0.0f, 1.0f, 200, true, true, false));

  // Sustained pickup while sleeping triggers wake
  const uint32_t t0 = 0xFFFFFF00U;
  det.reset();
  det.update(0.0f, 0.0f, 1.0f, t0, true, true, false);
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE,
                    det.update(0.35f, 0.0f, 1.1f, t0 + 100U, true, true, false));
  TEST_ASSERT_EQUAL(ImuGestureEvent::PICKUP_WAKE,
                    det.update(0.75f, 0.1f, 0.9f, t0 + 200U, true, true, false));

  // Immediately suppressed by cooldown even across u32 wraparound
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE,
                    det.update(0.0f, 0.5f, 0.5f, t0 + 300U, true, true, false));
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE,
                    det.update(0.6f, 0.0f, 1.2f, t0 + 400U, true, true, false));

  // After cooldown elapsed, wakes again
  const uint32_t after = t0 + 200U + IMU_WAKE_COOLDOWN_MS;
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.0f, 0.0f, 1.0f, after - 100U, true, true, false));
  TEST_ASSERT_EQUAL(ImuGestureEvent::PICKUP_WAKE,
                    det.update(0.6f, 0.2f, 1.3f, after, true, true, false));

  // Suppressed when screen is active
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE,
                    det.update(0.0f, 0.0f, 0.2f, after + 2000U, false, true, false));
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE,
                    det.update(0.8f, 0.0f, 1.4f, after + 2100U, false, true, false));
}

void test_flip_mute_arm_trigger_disarm_and_rearm() {
  ImuGestureDetector det;
  // Arm face-up
  det.update(0.0f, 0.0f, 0.95f, 0, false, false, true);
  det.update(0.0f, 0.0f, 0.95f, 100, false, false, true);

  // Flip face-down for IMU_FLIP_DOWN_SAMPLES - 1 frames -> no trigger yet
  uint32_t t = 200;
  for (uint8_t i = 0; i < IMU_FLIP_DOWN_SAMPLES - 1; ++i) {
    TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.0f, 0.0f, -0.95f, t, false, false, true));
    t += 100;
  }
  // Final face-down sample triggers FLIP_MUTE
  TEST_ASSERT_EQUAL(ImuGestureEvent::FLIP_MUTE, det.update(0.0f, 0.0f, -0.95f, t, false, false, true));

  // Staying face-down must NOT re-trigger even after cooldown
  t += IMU_FLIP_COOLDOWN_MS + 500;
  for (uint8_t i = 0; i < IMU_FLIP_DOWN_SAMPLES + 2; ++i) {
    TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.0f, 0.0f, -0.95f, t, false, false, true));
    t += 100;
  }

  // Return face-up to re-arm, then flip face-down again
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.0f, 0.0f, 0.9f, t, false, false, true));
  t += 100;
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.0f, 0.0f, 0.9f, t, false, false, true));
  t += 100;
  for (uint8_t i = 0; i < IMU_FLIP_DOWN_SAMPLES - 1; ++i) {
    TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.0f, 0.0f, -0.95f, t, false, false, true));
    t += 100;
  }
  TEST_ASSERT_EQUAL(ImuGestureEvent::FLIP_MUTE, det.update(0.0f, 0.0f, -0.95f, t, false, false, true));
}

void test_flip_mute_inverted_z_auto_calibration() {
  ImuGestureDetector det;
  // Simulate PCB where resting face-up reports Z = -1.0g
  det.noteFaceUpSample(-0.98f);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -1.0f, det.faceUpZSign());

  det.update(0.0f, 0.0f, -0.98f, 0, false, false, true);
  det.update(0.0f, 0.0f, -0.98f, 100, false, false, true);

  uint32_t t = 200;
  for (uint8_t i = 0; i < IMU_FLIP_DOWN_SAMPLES - 1; ++i) {
    TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.0f, 0.0f, 0.98f, t, false, false, true));
    t += 100;
  }
  TEST_ASSERT_EQUAL(ImuGestureEvent::FLIP_MUTE, det.update(0.0f, 0.0f, 0.98f, t, false, false, true));
}

void test_calibration_threshold_and_flip_cooldown() {
  ImuGestureDetector det;
  // Below threshold does not alter sign
  det.noteFaceUpSample(0.2f);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, det.faceUpZSign());
  det.noteFaceUpSample(-0.9f);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -1.0f, det.faceUpZSign());
  det.noteFaceUpSample(0.9f);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, det.faceUpZSign());

  // Baseline starting face-down stays disarmed until face-up re-arms
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.0f, 0.0f, -0.95f, 0, true, false, true));
  for (uint32_t t = 100; t <= 500; t += 100) {
    TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.0f, 0.0f, -0.95f, t, true, false, true));
  }

  // Re-arm face-up, trigger first flip-mute, then re-arm & attempt second inside cooldown
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.0f, 0.0f, 0.95f, 600, false, false, true));
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.0f, 0.0f, 0.95f, 700, false, false, true));
  for (uint8_t i = 0; i < IMU_FLIP_DOWN_SAMPLES - 1; ++i) {
    TEST_ASSERT_EQUAL(ImuGestureEvent::NONE,
                      det.update(0.0f, 0.0f, -0.95f, 800 + i * 100, false, false, true));
  }
  TEST_ASSERT_EQUAL(ImuGestureEvent::FLIP_MUTE,
                    det.update(0.0f, 0.0f, -0.95f, 800 + (IMU_FLIP_DOWN_SAMPLES - 1) * 100,
                               false, false, true));

  // Re-arm and flip immediately -> suppressed by IMU_FLIP_COOLDOWN_MS
  uint32_t t = 1200;
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.0f, 0.0f, 0.95f, t, false, false, true));
  t += 100;
  TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.0f, 0.0f, 0.95f, t, false, false, true));
  t += 100;
  for (uint8_t i = 0; i < IMU_FLIP_DOWN_SAMPLES; ++i) {
    TEST_ASSERT_EQUAL(ImuGestureEvent::NONE, det.update(0.0f, 0.0f, -0.95f, t, false, false, true));
    t += 100;
  }
}

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  UNITY_BEGIN();
  RUN_TEST(test_stationary_noise_does_not_wake);
  RUN_TEST(test_pickup_wake_requires_sustained_motion_and_respects_cooldown_and_wrap);
  RUN_TEST(test_flip_mute_arm_trigger_disarm_and_rearm);
  RUN_TEST(test_flip_mute_inverted_z_auto_calibration);
  RUN_TEST(test_calibration_threshold_and_flip_cooldown);
  return UNITY_END();
}
