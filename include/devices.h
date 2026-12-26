#pragma once

#include "config.h"
#include "ir_types.h"

// Apple TV — 32-bit NEC (Pair ID 0xC5)
constexpr IrCommand APPLE_TV_COMMANDS[] = {
    {';', "UP", IrProtocol::NEC, 0x77E150C5, 32},
    {'.', "DOWN", IrProtocol::NEC, 0x77E130C5, 32},
    {',', "LEFT", IrProtocol::NEC, 0x77E190C5, 32},
    {'/', "RIGHT", IrProtocol::NEC, 0x77E160C5, 32},
    {'\n', "OK", IrProtocol::NEC, 0x77E13AC5, 32},
    {' ', "PLAY/PAUSE", IrProtocol::NEC, 0x77E1FAC5, 32},
    {'\b', "MENU", IrProtocol::NEC, 0x77E1C0C5, 32},
};

// BLE HID Keyboard navigation hints — code = 1 keeps labels bright in UI grid
constexpr IrCommand BLE_REMOTE_HINTS[] = {
    {';', "UP", IrProtocol::NEC, 1, 0},
    {'.', "DOWN", IrProtocol::NEC, 1, 0},
    {',', "LEFT", IrProtocol::NEC, 1, 0},
    {'/', "RIGHT", IrProtocol::NEC, 1, 0},
    {'\n', "OK", IrProtocol::NEC, 1, 0},
    {' ', "PLAY", IrProtocol::NEC, 1, 0},
    {'\b', "MENU", IrProtocol::NEC, 1, 0},
    {'h', "HOME", IrProtocol::NEC, 1, 0},
};

// LG TV — standard 32-bit NEC codes (also used by BLE Remote hybrid volume/mute/power)
constexpr IrCommand LG_TV_COMMANDS[] = {
    {'p', "POWER", IrProtocol::NEC, 0x20DF10EF, 32},
    {'=', "VOL+", IrProtocol::NEC, 0x20DF40BF, 32},
    {'-', "VOL-", IrProtocol::NEC, 0x20DFC03F, 32},
    {'m', "MUTE", IrProtocol::NEC, 0x20DF906F, 32},
    {'i', "INPUT", IrProtocol::NEC, 0x20DFD02F, 32},
};
constexpr size_t LG_TV_COMMAND_COUNT = sizeof(LG_TV_COMMANDS) / sizeof(LG_TV_COMMANDS[0]);

constexpr Device DEVICES[] = {
    {
        "Apple TV",
        "IR · NEC 0xC5",
        Theme::ACCENT_APPLE_TV,
        APPLE_TV_COMMANDS,
        sizeof(APPLE_TV_COMMANDS) / sizeof(APPLE_TV_COMMANDS[0]),
        DeviceMode::IR,
    },
    {
        "BLE Remote",
        "BLE + LG IR",
        Theme::ACCENT_BLE,
        BLE_REMOTE_HINTS,
        sizeof(BLE_REMOTE_HINTS) / sizeof(BLE_REMOTE_HINTS[0]),
        DeviceMode::BLE_KEYBOARD,
    },
    {
        "LG TV",
        "IR · NEC",
        Theme::ACCENT_TV,
        LG_TV_COMMANDS,
        LG_TV_COMMAND_COUNT,
        DeviceMode::IR,
    },
};

constexpr size_t DEVICE_COUNT = sizeof(DEVICES) / sizeof(DEVICES[0]);
