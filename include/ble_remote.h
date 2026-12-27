#pragma once

#include <stddef.h>
#include <stdint.h>

void bleInit(int batteryPct, const char* deviceName = nullptr, uint8_t slot = 0);
uint8_t bleGetActiveSlot();
bool bleIsStarted();
bool bleIsConnected();
bool bleIsAdvertising();
void bleSetAdvertising(bool allowed);
void bleDisable();
void bleSetBatteryLevel(int batteryPct);
void bleSyncConnectedPeer();
void bleClearSlotBond(uint8_t slot);
void bleClearBonds();
bool bleSendNavKey(char key, char* labelOut, size_t labelLen);
bool blePressNavKey(char key, char* labelOut, size_t labelLen);
void bleReleaseHeldKey();
bool bleHasHeldKey();
bool bleSendTypeKey(char key, bool fnHeld, char* labelOut, size_t labelLen);
bool bleClearTextField(char* labelOut = nullptr, size_t labelLen = 0);
