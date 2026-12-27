#pragma once

#include <stddef.h>

void bleInit(int batteryPct, const char* deviceName = nullptr);
bool bleIsStarted();
bool bleIsConnected();
void bleSetBatteryLevel(int batteryPct);
void bleClearBonds();
bool bleSendNavKey(char key, char* labelOut, size_t labelLen);
bool bleSendTypeKey(char key, bool fnHeld, char* labelOut, size_t labelLen);
