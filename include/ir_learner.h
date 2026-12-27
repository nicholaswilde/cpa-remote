#pragma once

#include <stdint.h>

#include "ir_learn_utils.h"

// Keep IRrecv/IRutils headers isolated inside src/ir_learner.cpp.

void irLearnBegin(uint8_t rxPin);
void irLearnEnd();
bool irLearnIsActive();
bool irLearnPoll(CapturedIrSignal* out);
