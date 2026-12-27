#pragma once

#include <math.h>
#include <stdint.h>

constexpr uint32_t IMU_POLL_INTERVAL_MS = 100;
constexpr float IMU_PICKUP_DELTA_G = 0.25f;
constexpr float IMU_PICKUP_MAG_DEV_G = 0.22f;
constexpr uint8_t IMU_PICKUP_MIN_SAMPLES = 2;
constexpr uint32_t IMU_WAKE_COOLDOWN_MS = 1500;
constexpr float IMU_FACE_UP_Z_MIN_G = 0.35f;
constexpr float IMU_FACE_DOWN_Z_MAX_G = -0.75f;
constexpr float IMU_CALIBRATE_Z_MIN_G = 0.65f;
constexpr uint8_t IMU_FLIP_DOWN_SAMPLES = 4;
constexpr uint8_t IMU_FLIP_UP_SAMPLES = 2;
constexpr uint32_t IMU_FLIP_COOLDOWN_MS = 2000;

enum class ImuGestureEvent {
  NONE,
  PICKUP_WAKE,
  FLIP_MUTE,
};

class ImuGestureDetector {
 public:
  void reset() {
    hasBaseline_ = false;
    prevAx_ = 0.0f;
    prevAy_ = 0.0f;
    prevAz_ = 0.0f;
    pickupCount_ = 0;
    faceUpCount_ = 0;
    faceDownCount_ = 0;
    flipArmed_ = false;
    hasWakeCooldown_ = false;
    lastWakeMs_ = 0;
    hasFlipCooldown_ = false;
    lastFlipMs_ = 0;
  }

  void noteFaceUpSample(float az) {
    if (fabsf(az) >= IMU_CALIBRATE_Z_MIN_G) {
      faceUpZSign_ = az >= 0.0f ? 1.0f : -1.0f;
    }
  }

  float faceUpZSign() const { return faceUpZSign_; }

  ImuGestureEvent update(float ax, float ay, float az, uint32_t nowMs, bool screenSleepingOrDimmed,
                         bool wakeEnabled, bool flipMuteEnabled) {
    const float orientedZ = az * faceUpZSign_;
    if (!hasBaseline_) {
      prevAx_ = ax;
      prevAy_ = ay;
      prevAz_ = az;
      hasBaseline_ = true;
      if (orientedZ >= IMU_FACE_UP_Z_MIN_G) {
        flipArmed_ = true;
      }
      return ImuGestureEvent::NONE;
    }

    const float dx = ax - prevAx_;
    const float dy = ay - prevAy_;
    const float dz = az - prevAz_;
    const float delta = sqrtf(dx * dx + dy * dy + dz * dz);
    const float magDev = fabsf(sqrtf(ax * ax + ay * ay + az * az) - 1.0f);

    prevAx_ = ax;
    prevAy_ = ay;
    prevAz_ = az;

    if (wakeEnabled && screenSleepingOrDimmed) {
      if (delta >= IMU_PICKUP_DELTA_G || magDev >= IMU_PICKUP_MAG_DEV_G) {
        if (pickupCount_ < 255) {
          ++pickupCount_;
        }
      } else {
        pickupCount_ = 0;
      }
      if (pickupCount_ >= IMU_PICKUP_MIN_SAMPLES &&
          (!hasWakeCooldown_ ||
           static_cast<int32_t>(nowMs - lastWakeMs_) >= static_cast<int32_t>(IMU_WAKE_COOLDOWN_MS))) {
        pickupCount_ = 0;
        lastWakeMs_ = nowMs;
        hasWakeCooldown_ = true;
        return ImuGestureEvent::PICKUP_WAKE;
      }
    } else {
      pickupCount_ = 0;
    }

    if (orientedZ >= IMU_FACE_UP_Z_MIN_G) {
      faceDownCount_ = 0;
      if (faceUpCount_ < 255) {
        ++faceUpCount_;
      }
      if (faceUpCount_ >= IMU_FLIP_UP_SAMPLES) {
        flipArmed_ = true;
      }
    } else if (flipMuteEnabled && flipArmed_ && orientedZ <= IMU_FACE_DOWN_Z_MAX_G) {
      faceUpCount_ = 0;
      if (faceDownCount_ < 255) {
        ++faceDownCount_;
      }
      if (faceDownCount_ >= IMU_FLIP_DOWN_SAMPLES &&
          (!hasFlipCooldown_ ||
           static_cast<int32_t>(nowMs - lastFlipMs_) >= static_cast<int32_t>(IMU_FLIP_COOLDOWN_MS))) {
        flipArmed_ = false;
        faceDownCount_ = 0;
        lastFlipMs_ = nowMs;
        hasFlipCooldown_ = true;
        return ImuGestureEvent::FLIP_MUTE;
      }
    } else {
      faceDownCount_ = 0;
      faceUpCount_ = 0;
    }

    return ImuGestureEvent::NONE;
  }

 private:
  bool hasBaseline_ = false;
  float prevAx_ = 0.0f;
  float prevAy_ = 0.0f;
  float prevAz_ = 0.0f;
  float faceUpZSign_ = 1.0f;
  uint8_t pickupCount_ = 0;
  uint8_t faceUpCount_ = 0;
  uint8_t faceDownCount_ = 0;
  bool flipArmed_ = false;
  bool hasWakeCooldown_ = false;
  uint32_t lastWakeMs_ = 0;
  bool hasFlipCooldown_ = false;
  uint32_t lastFlipMs_ = 0;
};
