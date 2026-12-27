#pragma once

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "ir_types.h"

constexpr size_t MAX_MACRO_STEPS = 16;
constexpr uint32_t MAX_MACRO_DELAY_MS = 30000;
constexpr uint32_t MAX_MACRO_HOLD_MS = 10000;
constexpr uint32_t MACRO_DEFAULT_STEP_GAP_MS = 120;

enum class MacroTickResult {
  IDLE,
  WAITING,
  RUN_STEP,
  HOLD_START,
  HOLD_RELEASE,
  COMPLETED,
};

class MacroRunner {
 public:
  void start(const std::string& label, const std::string& ownerDevice,
             const std::vector<MacroStep>& steps, uint32_t nowMs) {
    abort();
    if (steps.empty()) {
      return;
    }
    label_ = label;
    ownerDevice_ = ownerDevice;
    steps_.assign(steps.begin(),
                  steps.size() > MAX_MACRO_STEPS ? steps.begin() + MAX_MACRO_STEPS : steps.end());
    currentStep_ = 0;
    nextStepAtMs_ = nowMs;
    active_ = true;
  }

  void abort() {
    active_ = false;
    holding_ = false;
    holdStep_ = MacroStep{};
    holdStepNumber_ = 0;
    label_.clear();
    ownerDevice_.clear();
    steps_.clear();
    currentStep_ = 0;
    nextStepAtMs_ = 0;
  }

  bool isActive() const { return active_; }
  bool isHolding() const { return holding_; }
  const std::string& label() const { return label_; }
  const std::string& ownerDevice() const { return ownerDevice_; }

  void delayNextStepFrom(uint32_t nowMs, uint32_t delayMs) {
    if (!active_) {
      return;
    }
    nextStepAtMs_ = nowMs + (delayMs > 0 ? delayMs : MACRO_DEFAULT_STEP_GAP_MS);
  }

  MacroTickResult tick(uint32_t nowMs, MacroStep* stepOut, size_t* stepNumberOut,
                       size_t* totalStepsOut) {
    if (!active_) {
      return MacroTickResult::IDLE;
    }
    if (static_cast<int32_t>(nowMs - nextStepAtMs_) < 0) {
      return MacroTickResult::WAITING;
    }

    if (holding_) {
      holding_ = false;
      if (stepOut != nullptr) {
        *stepOut = holdStep_;
      }
      if (stepNumberOut != nullptr) {
        *stepNumberOut = holdStepNumber_;
      }
      if (totalStepsOut != nullptr) {
        *totalStepsOut = steps_.size();
      }
      const uint32_t gap =
          holdStep_.delayMs > 0 ? holdStep_.delayMs : MACRO_DEFAULT_STEP_GAP_MS;
      holdStep_ = MacroStep{};
      holdStepNumber_ = 0;
      nextStepAtMs_ = nowMs + gap;
      return MacroTickResult::HOLD_RELEASE;
    }

    while (currentStep_ < steps_.size()) {
      const MacroStep& step = steps_[currentStep_];
      if (step.hasAction()) {
        if (stepOut != nullptr) {
          *stepOut = step;
        }
        if (stepNumberOut != nullptr) {
          *stepNumberOut = currentStep_ + 1;
        }
        if (totalStepsOut != nullptr) {
          *totalStepsOut = steps_.size();
        }
        if (!step.hasTextAction() && !step.hasWebhookAction() && step.holdMs > 0) {
          const uint32_t cappedHold =
              step.holdMs > MAX_MACRO_HOLD_MS ? MAX_MACRO_HOLD_MS : step.holdMs;
          holding_ = true;
          holdStep_ = step;
          holdStepNumber_ = currentStep_ + 1;
          ++currentStep_;
          nextStepAtMs_ = nowMs + cappedHold;
          return MacroTickResult::HOLD_START;
        }
        const uint32_t gap = step.delayMs > 0 ? step.delayMs : MACRO_DEFAULT_STEP_GAP_MS;
        ++currentStep_;
        nextStepAtMs_ = nowMs + gap;
        return MacroTickResult::RUN_STEP;
      }

      if (step.delayMs > 0) {
        ++currentStep_;
        nextStepAtMs_ = nowMs + step.delayMs;
        return MacroTickResult::WAITING;
      }

      ++currentStep_;
    }

    active_ = false;
    return MacroTickResult::COMPLETED;
  }

 private:
  bool active_ = false;
  bool holding_ = false;
  MacroStep holdStep_;
  size_t holdStepNumber_ = 0;
  std::string label_;
  std::string ownerDevice_;
  std::vector<MacroStep> steps_;
  size_t currentStep_ = 0;
  uint32_t nextStepAtMs_ = 0;
};
