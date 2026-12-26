#pragma once

#include <stddef.h>

#include "ir_types.h"

void uiInit();
void uiDrawLauncher(const Device* devices, size_t count, size_t selected, int batteryPct);
void uiDrawRemote(const Device& device, const char* statusText, int batteryPct);
void uiDrawBleRemote(const Device& device, bool connected, bool typeMode,
                     const char* statusText, int batteryPct);
