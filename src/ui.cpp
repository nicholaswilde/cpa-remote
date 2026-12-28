#include "ui.h"

#include <M5Cardputer.h>
#include <stdio.h>
#include <string.h>

#include "ble_profile_utils.h"
#include "config.h"
#include "menu_order_utils.h"
#include "power_policy.h"

namespace {

constexpr size_t COMMANDS_PER_PAGE = 8;

M5Canvas canvas(&M5Cardputer.Display);

const char* formatKeyName(char key, char* buf, size_t bufLen) {
  switch (key) {
    case '\n':
      return "Ent";
    case ' ':
      return "Spc";
    case '\b':
      return "Del";
    default:
      snprintf(buf, bufLen, "%c", key);
      return buf;
  }
}

void drawWifiFan(WifiState wifiState, int16_t leftX, int16_t topY) {
  uint16_t color = Theme::WIFI_OFF;
  if (wifiState == WifiState::CONNECTED) {
    color = Theme::WIFI_CONNECTED;
  } else if (wifiState == WifiState::CONNECTING) {
    color = Theme::WIFI_CONNECTING;
  } else if (wifiState == WifiState::AP_MODE) {
    color = Theme::WIFI_AP;
  } else if (wifiState == WifiState::DISCONNECTED) {
    color = Theme::WIFI_ERROR;
  }

  // Symmetric 10x9 Wi-Fi fan (3 concentric arcs + centered 2x2 dot).
  static constexpr uint16_t kWifiFanRows[9] = {
      0x0FC,  // ..######..
      0x186,  // .##....##.
      0x201,  // #........#
      0x078,  // ...####...
      0x084,  // ..#....#..
      0x030,  // ....##....
      0x048,  // ...#..#...
      0x030,  // ....##....
      0x030,  // ....##....
  };
  for (int16_t r = 0; r < 9; ++r) {
    const uint16_t rowBits = kWifiFanRows[r];
    for (int16_t c = 0; c < 10; ++c) {
      if ((rowBits & (1U << (9 - c))) != 0) {
        canvas.drawPixel(leftX + c, topY + r, color);
      }
    }
  }
}

void drawStatusBar(const char* title, int batteryPct, WifiState wifiState) {
  constexpr int16_t marginX = 4;
  constexpr int16_t marginY = 3;
  constexpr int16_t barW = SCREEN_WIDTH - (marginX * 2);
  constexpr int16_t barH = STATUS_BAR_HEIGHT - (marginY * 2);
  constexpr int16_t radius = barH / 2;

  canvas.fillRoundRect(marginX, marginY, barW, barH, radius, Theme::SURFACE);

  // Left: screen or device title
  canvas.setFont(&fonts::Font2);
  canvas.setTextSize(1);
  canvas.setTextColor(Theme::TEXT, Theme::SURFACE);
  canvas.setTextDatum(middle_left);
  canvas.drawString(title, marginX + 9, marginY + (barH / 2) + 1);

  // Right: live battery percentage + compact battery icon
  const int clamped = batteryPct < 0 ? 0 : (batteryPct > 100 ? 100 : batteryPct);
  const uint16_t batColor =
      clamped <= BATTERY_LOW_THRESHOLD ? Theme::BATTERY_LOW : Theme::BATTERY_OK;

  char batBuf[8];
  snprintf(batBuf, sizeof(batBuf), "%d%%", clamped);

  constexpr int16_t wifiW = 10;
  constexpr int16_t wifiH = 9;
  const int16_t wifiX = marginX + barW - wifiW - 7;
  const int16_t wifiY = marginY + (barH - wifiH) / 2;

  constexpr int16_t iconW = 16;
  constexpr int16_t iconH = 9;
  const int16_t iconX = wifiX - 4 - (iconW + 2);
  const int16_t iconY = marginY + (barH - iconH) / 2;

  // Battery shell + terminal nub
  canvas.drawRoundRect(iconX, iconY, iconW, iconH, 2, batColor);
  canvas.fillRect(iconX + iconW, iconY + 2, 2, iconH - 4, batColor);

  const int16_t fillMaxW = iconW - 4;
  const int16_t fillW = (fillMaxW * clamped) / 100;
  if (fillW > 0) {
    canvas.fillRect(iconX + 2, iconY + 2, fillW, iconH - 4, batColor);
  }

  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(batColor, Theme::SURFACE);
  canvas.setTextDatum(middle_right);
  canvas.drawString(batBuf, iconX - 4, marginY + (barH / 2));

  // Wi-Fi fan status indicator placed right of battery icon
  drawWifiFan(wifiState, wifiX, wifiY);
}

void drawCommandGrid(const Device& device, size_t page,
                     const std::vector<HaEntityState>* commandStates = nullptr) {
  constexpr int16_t gridTop = 55;
  constexpr int16_t rowH = 15;
  constexpr int16_t colWidth = (SCREEN_WIDTH - 16) / 2;

  const size_t start = page * COMMANDS_PER_PAGE;
  if (start >= device.commands.size()) {
    return;
  }
  const size_t end = (start + COMMANDS_PER_PAGE) < device.commands.size()
                         ? (start + COMMANDS_PER_PAGE)
                         : device.commands.size();

  char keyBuf[4];
  char lineBuf[24];
  canvas.setFont(&fonts::Font0);

  for (size_t i = start; i < end; ++i) {
    const size_t slot = i - start;
    const IrCommand& cmd = device.commands[i];
    const int16_t col = static_cast<int16_t>(slot % 2);
    const int16_t row = static_cast<int16_t>(slot / 2);
    const int16_t x = 10 + (col * colWidth);
    const int16_t y = gridTop + (row * rowH) + (rowH / 2);

    const char* keyText = formatKeyName(cmd.key, keyBuf, sizeof(keyBuf));
    snprintf(lineBuf, sizeof(lineBuf), "%s", keyText);

    const HaEntityState haState =
        (commandStates != nullptr && i < commandStates->size()) ? (*commandStates)[i]
                                                                : HaEntityState::UNKNOWN;
    uint16_t badgeFill = Theme::MANTLE;
    uint16_t badgeBorder = device.accentColor;
    uint16_t badgeText = device.accentColor;
    uint16_t labelText = cmd.hasSignal() ? Theme::TEXT : Theme::SUBTEXT;
    if (haState == HaEntityState::ON) {
      badgeFill = Theme::HA_ON;
      badgeBorder = Theme::HA_ON;
      badgeText = Theme::CRUST;
      labelText = Theme::TEXT;
    } else if (haState == HaEntityState::OFF) {
      badgeFill = Theme::MANTLE;
      badgeBorder = Theme::WIFI_OFF;
      badgeText = Theme::WIFI_OFF;
      labelText = Theme::SUBTEXT;
    } else if (haState == HaEntityState::UNAVAILABLE) {
      badgeFill = Theme::MANTLE;
      badgeBorder = Theme::BATTERY_LOW;
      badgeText = Theme::BATTERY_LOW;
      labelText = Theme::SUBTEXT;
    }

    // Mini key badge
    constexpr int16_t badgeW = 24;
    constexpr int16_t badgeH = 11;
    canvas.fillRoundRect(x, y - (badgeH / 2), badgeW, badgeH, 2, badgeFill);
    canvas.drawRoundRect(x, y - (badgeH / 2), badgeW, badgeH, 2, badgeBorder);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(badgeText, badgeFill);
    canvas.drawString(lineBuf, x + (badgeW / 2), y);

    // Command label
    canvas.setTextDatum(middle_left);
    canvas.setTextColor(labelText, Theme::BG);
    canvas.drawString(cmd.label.c_str(), x + badgeW + 5, y);
  }
}

void drawStatusPill(const char* statusText, uint16_t borderColor, uint16_t textColor) {
  constexpr int16_t pillX = 8;
  constexpr int16_t pillY = 26;
  constexpr int16_t pillW = SCREEN_WIDTH - 16;
  constexpr int16_t pillH = 22;
  canvas.fillRoundRect(pillX, pillY, pillW, pillH, 6, Theme::SURFACE);
  canvas.drawRoundRect(pillX, pillY, pillW, pillH, 6, borderColor);

  canvas.setFont(&fonts::Font2);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(textColor, Theme::SURFACE);
  canvas.drawString(statusText, SCREEN_WIDTH / 2, pillY + (pillH / 2) + 1);
}

void drawVersionCorner() {
  char verBuf[20];
  snprintf(verBuf, sizeof(verBuf), "v%s", FW_VERSION);
  canvas.setFont(&fonts::TomThumb);
  canvas.setTextDatum(bottom_right);
  canvas.setTextColor(Theme::OVERLAY1, Theme::BG);
  canvas.drawString(verBuf, SCREEN_WIDTH - 4, SCREEN_HEIGHT - 3);
}

}  // namespace

void uiInit() {
  canvas.setColorDepth(16);
  canvas.createSprite(SCREEN_WIDTH, SCREEN_HEIGHT);
  canvas.setTextWrap(false);
}

void uiReadRowRGB(int16_t y, uint8_t* rgbBuf) {
  if (rgbBuf == nullptr || y < 0 || y >= SCREEN_HEIGHT) {
    return;
  }
  canvas.readRectRGB(0, y, SCREEN_WIDTH, 1, rgbBuf);
}

void uiDrawLauncher(const std::vector<Device>& devices, size_t selected, int batteryPct,
                    const char* sourceLabel, WifiState wifiState) {
  canvas.fillScreen(Theme::BG);
  drawStatusBar("Cardputer Adv Remote", batteryPct, wifiState);

  const std::vector<size_t> visible = visibleDeviceIndices(devices);
  const size_t count = visible.size();
  if (count == 0) {
    canvas.setFont(&fonts::Font2);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
    canvas.drawString("No devices", SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2);
    drawVersionCorner();
    canvas.pushSprite(0, 0);
    return;
  }

  size_t visPos = 0;
  for (size_t i = 0; i < count; ++i) {
    if (visible[i] == selected) {
      visPos = i;
      break;
    }
  }

  const Device& current = devices[visible[visPos]];

  // Center card geometry
  constexpr int16_t cardW = 148;
  constexpr int16_t cardH = 68;
  constexpr int16_t cardX = (SCREEN_WIDTH - cardW) / 2;
  constexpr int16_t cardY = 32;
  constexpr int16_t sideW = 30;
  constexpr int16_t sideH = 52;
  constexpr int16_t sideY = cardY + (cardH - sideH) / 2;
  constexpr int16_t sideGap = 10;

  // Left side-peek card + chevron
  if (visPos > 0) {
    const Device& prev = devices[visible[visPos - 1]];
    canvas.fillRoundRect(cardX - sideGap - sideW, sideY, sideW, sideH, 8, Theme::MANTLE);
    canvas.drawRoundRect(cardX - sideGap - sideW, sideY, sideW, sideH, 8, prev.accentColor);

    canvas.setFont(&fonts::Font2);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
    canvas.drawString("<", 24, cardY + (cardH / 2));
  }

  // Right side-peek card + chevron
  if (visPos + 1 < count) {
    const Device& next = devices[visible[visPos + 1]];
    canvas.fillRoundRect(cardX + cardW + sideGap, sideY, sideW, sideH, 8, Theme::MANTLE);
    canvas.drawRoundRect(cardX + cardW + sideGap, sideY, sideW, sideH, 8, next.accentColor);

    canvas.setFont(&fonts::Font2);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
    canvas.drawString(">", SCREEN_WIDTH - 24, cardY + (cardH / 2));
  }

  // Selected center card
  canvas.fillRoundRect(cardX, cardY, cardW, cardH, 10, Theme::SURFACE);
  canvas.drawRoundRect(cardX, cardY, cardW, cardH, 10, current.accentColor);
  canvas.drawRoundRect(cardX + 1, cardY + 1, cardW - 2, cardH - 2, 9, current.accentColor);

  // Accent bar inside top of card
  canvas.fillRoundRect(cardX + 24, cardY + 9, cardW - 48, 3, 1, current.accentColor);

  // Device title + subtitle
  canvas.setFont(&fonts::Font4);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(Theme::TEXT, Theme::SURFACE);
  canvas.drawString(current.name.c_str(), SCREEN_WIDTH / 2, cardY + 33);

  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(Theme::SUBTEXT, Theme::SURFACE);
  canvas.drawString(current.subtitle.c_str(), SCREEN_WIDTH / 2, cardY + 54);

  // Page indicator dots (cap spacing so many devices still fit 240px width)
  const size_t dotCount = count <= 16 ? count : 16;
  const int16_t dotSpacing = count <= 8 ? 12 : 8;
  const int16_t totalDotW = static_cast<int16_t>((dotCount - 1) * dotSpacing);
  const int16_t dotStartX = (SCREEN_WIDTH - totalDotW) / 2;
  constexpr int16_t dotY = 110;
  const size_t activeDot = visPos < dotCount ? visPos : dotCount - 1;
  for (size_t i = 0; i < dotCount; ++i) {
    const int16_t dx = dotStartX + static_cast<int16_t>(i * dotSpacing);
    if (i == activeDot) {
      canvas.fillCircle(dx, dotY, 3, current.accentColor);
    } else {
      canvas.fillCircle(dx, dotY, 2, Theme::SURFACE);
    }
  }

  // Footer hint
  char footer[40];
  if (sourceLabel != nullptr && sourceLabel[0] != '\0') {
    snprintf(footer, sizeof(footer), ",/ Move | Ent | w:WiFi | %s", sourceLabel);
  } else {
    snprintf(footer, sizeof(footer), ",/ Move | Ent Open | w:WiFi");
  }
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(bottom_left);
  canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
  canvas.drawString(footer, 8, SCREEN_HEIGHT - 3);
  drawVersionCorner();

  canvas.pushSprite(0, 0);
}

void uiDrawRemote(const Device& device, const char* statusText, int batteryPct, size_t page,
                  WifiState wifiState, const std::vector<HaEntityState>* commandStates) {
  canvas.fillScreen(Theme::BG);
  drawStatusBar(device.name.c_str(), batteryPct, wifiState);
  drawStatusPill(statusText, device.accentColor, Theme::TEXT);

  const size_t totalPages =
      device.commands.empty() ? 1 : (device.commands.size() + COMMANDS_PER_PAGE - 1) / COMMANDS_PER_PAGE;
  const size_t clampedPage = page < totalPages ? page : 0;
  drawCommandGrid(device, clampedPage, commandStates);

  // Footer hint
  char footer[32];
  if (totalPages > 1) {
    snprintf(footer, sizeof(footer), "Tab:Pg %u/%u | `:Devices",
             static_cast<unsigned>(clampedPage + 1), static_cast<unsigned>(totalPages));
  } else {
    snprintf(footer, sizeof(footer), "` (Esc) : Devices");
  }
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(bottom_center);
  canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
  canvas.drawString(footer, SCREEN_WIDTH / 2, SCREEN_HEIGHT - 3);
  drawVersionCorner();

  canvas.pushSprite(0, 0);
}

void uiDrawBleRemote(const Device& device, bool connected, bool typeMode, const char* statusText,
                     int batteryPct, WifiState wifiState, const char* nowPlayingText,
                     const BleVoiceOverlay* voice, bool voiceEnabled) {
  canvas.fillScreen(Theme::BG);
  if (device.bleSlot > 0) {
    char badge[4];
    char title[24];
    formatBleSlotBadge(device.bleSlot, badge, sizeof(badge));
    snprintf(title, sizeof(title), "BLE %s · %s", badge, typeMode ? "TYPE" : "NAV");
    drawStatusBar(title, batteryPct, wifiState);
  } else {
    drawStatusBar(typeMode ? "BLE · TYPE" : "BLE · NAV", batteryPct, wifiState);
  }

  const bool showRecording = voice != nullptr && voice->recording;
  const bool showTranscribing = voice != nullptr && !voice->recording && voice->transcribing;
  const bool showNowPlaying = !showRecording && !showTranscribing && connected &&
                              nowPlayingText != nullptr && nowPlayingText[0] != '\0' &&
                              strcmp(statusText, "BLE Connected") == 0;

  if (showRecording) {
    constexpr int16_t pillX = 8;
    constexpr int16_t pillY = 26;
    constexpr int16_t pillW = SCREEN_WIDTH - 16;
    constexpr int16_t pillH = 22;
    canvas.fillRoundRect(pillX, pillY, pillW, pillH, 6, Theme::SURFACE);
    canvas.drawRoundRect(pillX, pillY, pillW, pillH, 6, Theme::BATTERY_LOW);

    canvas.setFont(&fonts::Font2);
    canvas.setTextDatum(middle_left);
    canvas.setTextColor(Theme::BATTERY_LOW, Theme::SURFACE);
    canvas.drawString(statusText, pillX + 8, pillY + (pillH / 2) + 1);

    constexpr int16_t vuW = 92;
    constexpr int16_t vuH = 8;
    const int16_t vuX = pillX + pillW - vuW - 8;
    const int16_t vuY = pillY + (pillH - vuH) / 2;
    canvas.fillRoundRect(vuX, vuY, vuW, vuH, 3, Theme::MANTLE);
    canvas.drawRoundRect(vuX, vuY, vuW, vuH, 3, Theme::BATTERY_LOW);
    const uint8_t pct = voice->levelPct > 100 ? 100 : voice->levelPct;
    const int16_t fillW = static_cast<int16_t>(((vuW - 2) * pct) / 100);
    if (fillW > 0) {
      canvas.fillRoundRect(vuX + 1, vuY + 1, fillW, vuH - 2, 2, Theme::BATTERY_LOW);
    }
  } else if (showTranscribing) {
    drawStatusPill("Transcribing...", Theme::BLE_WAIT, Theme::BLE_WAIT);
  } else if (showNowPlaying) {
    char npBuf[48];
    snprintf(npBuf, sizeof(npBuf), "NP: %.40s", nowPlayingText);
    constexpr int16_t pillX = 8;
    constexpr int16_t pillY = 26;
    constexpr int16_t pillW = SCREEN_WIDTH - 16;
    constexpr int16_t pillH = 22;
    canvas.fillRoundRect(pillX, pillY, pillW, pillH, 6, Theme::SURFACE);
    canvas.drawRoundRect(pillX, pillY, pillW, pillH, 6, Theme::ACCENT_BLE);
    canvas.setFont(strlen(npBuf) > 22 ? static_cast<const lgfx::IFont*>(&fonts::Font0)
                                      : static_cast<const lgfx::IFont*>(&fonts::Font2));
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(Theme::TEXT, Theme::SURFACE);
    canvas.drawString(npBuf, SCREEN_WIDTH / 2, pillY + (pillH / 2) + (strlen(npBuf) > 22 ? 0 : 1));
  } else {
    const uint16_t borderColor = connected ? Theme::BATTERY_OK : Theme::BLE_WAIT;
    const uint16_t textColor = connected ? Theme::TEXT : Theme::BLE_WAIT;
    drawStatusPill(statusText, borderColor, textColor);
  }

  if (!typeMode) {
    drawCommandGrid(device, 0);
    canvas.setFont(&fonts::Font0);
    canvas.setTextDatum(bottom_center);
    canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
    canvas.drawString(voiceEnabled ? "Tab:Type v/G0:Voice r:Rec s:Srch"
                                   : "Tab:Type r:Rec x:Stp [/]:Trk s:Srch",
                      SCREEN_WIDTH / 2, SCREEN_HEIGHT - 3);
  } else {
    constexpr int16_t boxX = 8;
    constexpr int16_t boxY = 56;
    constexpr int16_t boxW = SCREEN_WIDTH - 16;
    constexpr int16_t boxH = 60;
    canvas.fillRoundRect(boxX, boxY, boxW, boxH, 6, Theme::MANTLE);
    canvas.drawRoundRect(boxX, boxY, boxW, boxH, 6, device.accentColor);

    canvas.setFont(&fonts::Font0);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(Theme::TEXT, Theme::MANTLE);
    canvas.drawString("QWERTY -> Apple TV", SCREEN_WIDTH / 2, boxY + 15);

    canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
    canvas.drawString("Fn+;.,/ Arr | Fn+Del Esc", SCREEN_WIDTH / 2, boxY + 31);
    canvas.drawString("Ctrl+Del Clr | Opt+Del Unpair", SCREEN_WIDTH / 2, boxY + 47);

    canvas.setTextDatum(bottom_center);
    canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
    canvas.drawString(voiceEnabled ? "Tab:Nav | Hold G0:Voice | `:Dev" : "Tab:Nav | `:Devices",
                      SCREEN_WIDTH / 2, SCREEN_HEIGHT - 3);
  }

  canvas.pushSprite(0, 0);
}

void uiDrawWifiScreen(const WifiSnapshot& wifi, int batteryPct) {
  canvas.fillScreen(Theme::BG);
  drawStatusBar("Wi-Fi", batteryPct, wifi.state);

  const char* pillLabel = "Wi-Fi Off";
  uint16_t accent = Theme::ACCENT_WIFI;
  uint16_t pillText = Theme::SUBTEXT;
  char line1[40] = {};
  char line2[40] = {};
  char line3[40] = {};
  const char* footer = "a:AP | `:Devices";

  switch (wifi.state) {
    case WifiState::AP_MODE:
      pillLabel = "AP Setup Mode";
      accent = Theme::WIFI_AP;
      pillText = Theme::WIFI_AP;
      snprintf(line1, sizeof(line1), "AP: %.28s", wifi.apSsid.c_str());
      snprintf(line2, sizeof(line2), "Portal: http://%.18s", wifi.ip.c_str());
      snprintf(line3, sizeof(line3), "Or http://%.20s.local", wifi.hostname.c_str());
      footer = "o:Off | r:Connect | `:Back";
      break;

    case WifiState::CONNECTED:
      pillLabel = "Wi-Fi Connected";
      accent = Theme::WIFI_CONNECTED;
      pillText = Theme::TEXT;
      snprintf(line1, sizeof(line1), "SSID: %.26s", wifi.ssid.c_str());
      snprintf(line2, sizeof(line2), "IP: %.18s (%d dBm)", wifi.ip.c_str(),
               static_cast<int>(wifi.rssi));
      snprintf(line3, sizeof(line3), "http://%.22s.local", wifi.hostname.c_str());
      footer = "a:AP o:Off x:Forget `:Back";
      break;

    case WifiState::CONNECTING:
      pillLabel = "Connecting...";
      accent = Theme::WIFI_CONNECTING;
      pillText = Theme::WIFI_CONNECTING;
      snprintf(line1, sizeof(line1), "SSID: %.26s", wifi.ssid.c_str());
      snprintf(line2, sizeof(line2), "Waiting for DHCP / router...");
      snprintf(line3, sizeof(line3), "Press a to start AP setup");
      footer = "a:AP | o:Off | `:Back";
      break;

    case WifiState::DISCONNECTED:
      pillLabel = "Disconnected";
      accent = Theme::WIFI_ERROR;
      pillText = Theme::WIFI_ERROR;
      snprintf(line1, sizeof(line1), "SSID: %.26s", wifi.ssid.c_str());
      if (!wifi.lastError.empty()) {
        snprintf(line2, sizeof(line2), "Err: %.27s", wifi.lastError.c_str());
      } else {
        snprintf(line2, sizeof(line2), "Retrying in background...");
      }
      snprintf(line3, sizeof(line3), "Press a for AP setup portal");
      footer = "a:AP r:Retry x:Forget `:Back";
      break;

    case WifiState::IDLE:
      pillLabel = wifi.hasCredentials ? "Wi-Fi Off (Saved)" : "Wi-Fi Off";
      accent = Theme::ACCENT_WIFI;
      pillText = Theme::SUBTEXT;
      if (wifi.hasCredentials) {
        snprintf(line1, sizeof(line1), "Saved: %.25s", wifi.ssid.c_str());
        snprintf(line2, sizeof(line2), "r: Connect  |  a: AP Setup");
        snprintf(line3, sizeof(line3), "x: Forget saved network");
        footer = "r:Conn a:AP x:Forget `:Back";
      } else {
        snprintf(line1, sizeof(line1), "Radio idle to save battery");
        snprintf(line2, sizeof(line2), "Press a to start AP portal");
        snprintf(line3, sizeof(line3), "AP: %.28s", wifi.apSsid.c_str());
        footer = "a:Start AP | `:Devices";
      }
      break;
  }

  drawStatusPill(pillLabel, accent, pillText);

  constexpr int16_t boxX = 8;
  constexpr int16_t boxY = 56;
  constexpr int16_t boxW = SCREEN_WIDTH - 16;
  constexpr int16_t boxH = 60;
  canvas.fillRoundRect(boxX, boxY, boxW, boxH, 6, Theme::MANTLE);
  canvas.drawRoundRect(boxX, boxY, boxW, boxH, 6, accent);

  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(Theme::TEXT, Theme::MANTLE);
  canvas.drawString(line1, SCREEN_WIDTH / 2, boxY + 15);
  canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
  canvas.drawString(line2, SCREEN_WIDTH / 2, boxY + 31);
  canvas.drawString(line3, SCREEN_WIDTH / 2, boxY + 47);

  canvas.setTextDatum(bottom_center);
  canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
  canvas.drawString(footer, SCREEN_WIDTH / 2, SCREEN_HEIGHT - 3);

  canvas.pushSprite(0, 0);
}

void uiDrawSettings(size_t selected, const WifiSnapshot& wifi, int batteryPct,
                    const AppPrefs& prefs, bool bleConnected, const char* configReloadLabel,
                    bool imuAvailable, const char* sttSourceLabel, const char* haSourceLabel,
                    bool haTokenSet, size_t hiddenMenuCount) {
  canvas.fillScreen(Theme::BG);
  drawStatusBar("Settings", batteryPct, wifi.state);

  const char* wifiVal = "OFF";
  uint16_t wifiColor = Theme::SUBTEXT;
  switch (wifi.state) {
    case WifiState::CONNECTED:
      wifiVal = "ON (Connected)";
      wifiColor = Theme::WIFI_CONNECTED;
      break;
    case WifiState::AP_MODE:
      wifiVal = "ON (AP)";
      wifiColor = Theme::WIFI_AP;
      break;
    case WifiState::CONNECTING:
      wifiVal = "ON (Conn...)";
      wifiColor = Theme::WIFI_CONNECTING;
      break;
    case WifiState::DISCONNECTED:
      wifiVal = "ON (Retry)";
      wifiColor = Theme::WIFI_ERROR;
      break;
    case WifiState::IDLE:
      break;
  }

  const char* statusVal = "Open >";
  uint16_t statusColor = Theme::SUBTEXT;
  if (wifi.state == WifiState::CONNECTED) {
    statusVal = wifi.ip.c_str();
    statusColor = Theme::ACCENT_WIFI;
  } else if (wifi.state == WifiState::AP_MODE) {
    statusVal = "192.168.4.1";
    statusColor = Theme::WIFI_AP;
  }

  const char* apVal = wifi.state == WifiState::AP_MODE ? "Active" : wifi.apSsid.c_str();
  const uint16_t apColor = wifi.state == WifiState::AP_MODE ? Theme::WIFI_AP : Theme::SUBTEXT;

  const char* forgetVal = wifi.hasCredentials ? "Saved" : "None";
  const uint16_t forgetColor = wifi.hasCredentials ? Theme::WIFI_ERROR : Theme::WIFI_OFF;

  const bool alwaysOn = isWifiAlwaysOn(prefs.wifiTimeoutSec);
  const char* alwaysOnVal = alwaysOn ? "ON" : "OFF";
  const uint16_t alwaysOnColor = alwaysOn ? Theme::WIFI_CONNECTED : Theme::SUBTEXT;

  char wifiToBuf[12];
  formatWifiTimeoutLabel(prefs.wifiTimeoutSec, wifiToBuf, sizeof(wifiToBuf));
  const uint16_t wifiToColor = alwaysOn ? Theme::WIFI_CONNECTED : Theme::ACCENT_WIFI;

  const char* bleVal = "OFF";
  uint16_t bleColor = Theme::SUBTEXT;
  if (prefs.bleEnabled) {
    if (bleConnected) {
      bleVal = "ON (Conn)";
      bleColor = Theme::BATTERY_OK;
    } else {
      bleVal = "ON (Auto)";
      bleColor = Theme::ACCENT_BLE;
    }
  }

  char brightBuf[8];
  formatBrightnessLabel(prefs.brightness, brightBuf, sizeof(brightBuf));

  char dimBuf[8];
  formatTimeoutLabel(prefs.dimTimeoutSec, dimBuf, sizeof(dimBuf));
  const uint16_t dimColor = prefs.dimTimeoutSec > 0 ? Theme::ACCENT_SETTINGS : Theme::SUBTEXT;

  char offBuf[8];
  formatTimeoutLabel(prefs.offTimeoutSec, offBuf, sizeof(offBuf));
  const uint16_t offColor = prefs.offTimeoutSec > 0 ? Theme::ACCENT_SETTINGS : Theme::SUBTEXT;

  const bool isReloaded =
      configReloadLabel != nullptr && strcmp(configReloadLabel, "Reloaded!") == 0;
  const char* reloadVal =
      (configReloadLabel != nullptr && configReloadLabel[0] != '\0') ? configReloadLabel : "Run >";
  const uint16_t reloadColor = isReloaded ? Theme::BATTERY_OK : Theme::ACCENT_SETTINGS;

  const char* irRxVal = prefs.irRxPin == GROVE_PIN_G2 ? "G2" : "G1";
  const char* imuWakeVal = !imuAvailable ? "N/A" : (prefs.imuWakeEnabled ? "ON" : "OFF");
  const uint16_t imuWakeColor =
      (imuAvailable && prefs.imuWakeEnabled) ? Theme::BATTERY_OK : Theme::SUBTEXT;
  const char* flipMuteVal = !imuAvailable ? "N/A" : (prefs.flipMuteEnabled ? "ON" : "OFF");
  const uint16_t flipMuteColor =
      (imuAvailable && prefs.flipMuteEnabled) ? Theme::BATTERY_OK : Theme::SUBTEXT;

  const char* sttSrc =
      (sttSourceLabel != nullptr && sttSourceLabel[0] != '\0') ? sttSourceLabel : "None";
  const char* sttVal = "OFF";
  uint16_t sttColor = Theme::SUBTEXT;
  if (prefs.voiceSttEnabled) {
    if (strcmp(sttSrc, "JSON") == 0) {
      sttVal = "ON (JSON)";
      sttColor = Theme::BATTERY_OK;
    } else if (strcmp(sttSrc, "Saved") == 0) {
      sttVal = "ON (Saved)";
      sttColor = Theme::BATTERY_OK;
    } else {
      sttVal = "ON (No URL)";
      sttColor = Theme::BLE_WAIT;
    }
  }

  const char* haSrc =
      (haSourceLabel != nullptr && haSourceLabel[0] != '\0') ? haSourceLabel : "None";
  const char* haVal = "Setup >";
  uint16_t haColor = Theme::SUBTEXT;
  if (strcmp(haSrc, "JSON") == 0) {
    haVal = haTokenSet ? "JSON (Tok)" : "JSON";
    haColor = haTokenSet ? Theme::BATTERY_OK : Theme::BLE_WAIT;
  } else if (strcmp(haSrc, "Saved") == 0) {
    haVal = haTokenSet ? "Saved (Tok)" : "Saved";
    haColor = haTokenSet ? Theme::BATTERY_OK : Theme::BLE_WAIT;
  }
  const char* haPollVal = prefs.haStatePollEnabled ? "ON" : "OFF";
  const uint16_t haPollColor = prefs.haStatePollEnabled ? Theme::BATTERY_OK : Theme::SUBTEXT;
  char menuOrderBuf[16];
  const char* menuOrderVal = "Default >";
  uint16_t menuOrderColor = Theme::SUBTEXT;
  if (hiddenMenuCount > 0) {
    snprintf(menuOrderBuf, sizeof(menuOrderBuf), "%u hid >",
             static_cast<unsigned>(hiddenMenuCount));
    menuOrderVal = menuOrderBuf;
    menuOrderColor = Theme::ACCENT_SETTINGS;
  } else if (!prefs.menuOrder.empty()) {
    menuOrderVal = "Custom >";
    menuOrderColor = Theme::ACCENT_SETTINGS;
  }

  struct SettingsRow {
    const char* label;
    const char* value;
    uint16_t valueColor;
  };
  const SettingsRow rows[] = {
      {"Wi-Fi", wifiVal, wifiColor},
      {"Wi-Fi Always On", alwaysOnVal, alwaysOnColor},
      {"Home Assistant", haVal, haColor},
      {"HA State Poll", haPollVal, haPollColor},
      {"Wi-Fi Timeout", wifiToBuf, wifiToColor},
      {"Manual Wi-Fi", "SSID/Pass >", Theme::SUBTEXT},
      {"Start AP Portal", apVal, apColor},
      {"Wi-Fi Status", statusVal, statusColor},
      {"Forget Wi-Fi", forgetVal, forgetColor},
      {"BLE Radio", bleVal, bleColor},
      {"Brightness", brightBuf, Theme::ACCENT_SETTINGS},
      {"Auto-Dim", dimBuf, dimColor},
      {"Screen Off", offBuf, offColor},
      {"IMU Wake", imuWakeVal, imuWakeColor},
      {"Flip Mute", flipMuteVal, flipMuteColor},
      {"Sound", prefs.soundEnabled ? "ON" : "OFF",
       prefs.soundEnabled ? Theme::BATTERY_OK : Theme::SUBTEXT},
      {"IR Learn", "Start >", Theme::ACCENT_TV},
      {"IR RX Pin", irRxVal, Theme::ACCENT_TV},
      {"Voice STT", sttVal, sttColor},
      {"Remote Menus", menuOrderVal, menuOrderColor},
      {"Reload Config", reloadVal, reloadColor},
      {"About", "v" FW_VERSION " >", Theme::SUBTEXT},
  };
  static_assert(sizeof(rows) / sizeof(rows[0]) == SETTINGS_ITEM_COUNT,
                "Settings rows must match SettingsItem enum");

  constexpr int16_t rowX = 8;
  constexpr int16_t rowW = SCREEN_WIDTH - 16;
  constexpr int16_t rowH = 17;
  constexpr int16_t rowGap = 2;
  constexpr int16_t startY = 25;
  constexpr size_t rowCount = sizeof(rows) / sizeof(rows[0]);
  constexpr size_t visibleRows = 5;

  size_t windowStart =
      (rowCount > visibleRows && selected >= visibleRows) ? (selected - visibleRows + 1) : 0;
  if (rowCount > visibleRows && windowStart > rowCount - visibleRows) {
    windowStart = rowCount - visibleRows;
  }
  const size_t renderCount = rowCount < visibleRows ? rowCount : visibleRows;

  char labelBuf[24];
  canvas.setFont(&fonts::Font0);

  for (size_t slot = 0; slot < renderCount; ++slot) {
    const size_t i = windowStart + slot;
    const bool isSelected = (i == selected);
    const int16_t y = startY + static_cast<int16_t>(slot) * (rowH + rowGap);
    const int16_t midY = y + (rowH / 2);
    const uint16_t bg = isSelected ? Theme::SURFACE : Theme::MANTLE;
    const uint16_t border = isSelected ? Theme::ACCENT_SETTINGS : Theme::SURFACE;
    const uint16_t labelColor = isSelected ? Theme::TEXT : Theme::SUBTEXT;

    canvas.fillRoundRect(rowX, y, rowW, rowH, 4, bg);
    canvas.drawRoundRect(rowX, y, rowW, rowH, 4, border);

    snprintf(labelBuf, sizeof(labelBuf), "%s%s", isSelected ? "> " : "  ", rows[i].label);
    canvas.setTextDatum(middle_left);
    canvas.setTextColor(labelColor, bg);
    canvas.drawString(labelBuf, rowX + 6, midY);

    canvas.setTextDatum(middle_right);
    canvas.setTextColor(rows[i].valueColor, bg);
    canvas.drawString(rows[i].value, rowX + rowW - 8, midY);
  }

  if (rowCount > visibleRows) {
    constexpr int16_t trackX = SCREEN_WIDTH - 4;
    constexpr int16_t trackY = startY;
    constexpr int16_t trackH = static_cast<int16_t>(visibleRows * rowH + (visibleRows - 1) * rowGap);
    const int16_t thumbH = static_cast<int16_t>((trackH * visibleRows) / rowCount);
    const int16_t maxThumbOffset = trackH - thumbH;
    const int16_t thumbY =
        trackY + static_cast<int16_t>((maxThumbOffset * windowStart) / (rowCount - visibleRows));
    canvas.fillRoundRect(trackX, trackY, 2, trackH, 1, Theme::MANTLE);
    canvas.fillRoundRect(trackX, thumbY, 2, thumbH, 1, Theme::ACCENT_SETTINGS);
  }

  canvas.setTextDatum(bottom_center);
  canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
  canvas.drawString(";/. Nav | ,/ Ent Edit | `:Back", SCREEN_WIDTH / 2, SCREEN_HEIGHT - 3);

  canvas.pushSprite(0, 0);
}

void uiDrawWifiManual(const WifiManualView& view, WifiState wifiState, int batteryPct) {
  canvas.fillScreen(Theme::BG);
  drawStatusBar("Manual Wi-Fi", batteryPct, wifiState);

  uint16_t borderColor = Theme::ACCENT_SETTINGS;
  switch (view.step) {
    case WifiManualStep::CONNECTING:
      borderColor = Theme::WIFI_CONNECTING;
      break;
    case WifiManualStep::SUCCESS:
      borderColor = Theme::WIFI_CONNECTED;
      break;
    case WifiManualStep::FAILED:
      borderColor = Theme::WIFI_ERROR;
      break;
    case WifiManualStep::WAIT_SSID:
    case WifiManualStep::WAIT_PASSWORD:
      break;
  }

  constexpr int16_t boxX = 8;
  constexpr int16_t boxY = 26;
  constexpr int16_t boxW = SCREEN_WIDTH - 16;
  constexpr int16_t boxH = 92;
  canvas.fillRoundRect(boxX, boxY, boxW, boxH, 6, Theme::MANTLE);
  canvas.drawRoundRect(boxX, boxY, boxW, boxH, 6, borderColor);

  auto drawInputField = [&](int16_t inputY, bool mask) {
    constexpr int16_t inX = boxX + 6;
    constexpr int16_t inW = boxW - 12;
    constexpr int16_t inH = 20;
    canvas.fillRoundRect(inX, inputY, inW, inH, 4, Theme::SURFACE);
    canvas.drawRoundRect(inX, inputY, inW, inH, 4, Theme::ACCENT_SETTINGS);

    // Show tail window (up to 28 chars) so long inputs never overflow the box.
    constexpr size_t maxVis = 28;
    const size_t len = view.inputBuffer.size();
    const size_t start = len > maxVis ? (len - maxVis) : 0;
    const size_t visLen = len - start;

    char fieldBuf[40];
    size_t pos = 0;
    fieldBuf[pos++] = '>';
    fieldBuf[pos++] = '>';
    fieldBuf[pos++] = '>';
    fieldBuf[pos++] = ' ';
    for (size_t i = 0; i < visLen && pos < sizeof(fieldBuf) - 2; ++i) {
      fieldBuf[pos++] = mask ? '*' : view.inputBuffer[start + i];
    }
    fieldBuf[pos++] = view.cursorVisible ? '_' : ' ';
    fieldBuf[pos] = '\0';

    canvas.setFont(&fonts::Font0);
    canvas.setTextDatum(middle_left);
    canvas.setTextColor(Theme::TEXT, Theme::SURFACE);
    canvas.drawString(fieldBuf, inX + 6, inputY + (inH / 2));
  };

  char lineBuf[42];
  const char* footer = "`:Back";

  switch (view.step) {
    case WifiManualStep::WAIT_SSID:
      canvas.setFont(&fonts::Font2);
      canvas.setTextDatum(middle_left);
      canvas.setTextColor(Theme::ACCENT_SETTINGS, Theme::MANTLE);
      canvas.drawString("WiFi SSID:", boxX + 8, boxY + 15);

      drawInputField(boxY + 29, false);

      canvas.setFont(&fonts::Font0);
      canvas.setTextDatum(middle_left);
      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      canvas.drawString("Type SSID, then press Enter", boxX + 8, boxY + 62);
      canvas.drawString("Del: Backspace | Fn+Del: Clear", boxX + 8, boxY + 76);
      footer = "Ent:Next | Fn+Del:Clr | `:Cancel";
      break;

    case WifiManualStep::WAIT_PASSWORD:
      canvas.setFont(&fonts::Font0);
      canvas.setTextDatum(middle_left);
      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      snprintf(lineBuf, sizeof(lineBuf), "SSID: %.28s", view.ssid.c_str());
      canvas.drawString(lineBuf, boxX + 8, boxY + 11);

      canvas.setFont(&fonts::Font2);
      canvas.setTextColor(Theme::ACCENT_SETTINGS, Theme::MANTLE);
      canvas.drawString("Password:", boxX + 8, boxY + 26);

      canvas.setFont(&fonts::Font0);
      canvas.setTextDatum(middle_right);
      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      canvas.drawString(view.maskPassword ? "[Mask]" : "[Show]", boxX + boxW - 8, boxY + 26);

      drawInputField(boxY + 39, view.maskPassword);

      canvas.setFont(&fonts::Font0);
      canvas.setTextDatum(middle_left);
      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      canvas.drawString("Leave blank for open network", boxX + 8, boxY + 71);
      canvas.drawString("Tab: Toggle mask | Fn+Del: Clear", boxX + 8, boxY + 82);
      footer = "Ent:Connect | Tab:Mask | `:Back";
      break;

    case WifiManualStep::CONNECTING:
      canvas.setFont(&fonts::Font2);
      canvas.setTextDatum(middle_center);
      canvas.setTextColor(Theme::WIFI_CONNECTING, Theme::MANTLE);
      canvas.drawString("Connecting...", SCREEN_WIDTH / 2, boxY + 26);

      canvas.setFont(&fonts::Font0);
      canvas.setTextColor(Theme::TEXT, Theme::MANTLE);
      snprintf(lineBuf, sizeof(lineBuf), "SSID: %.28s", view.ssid.c_str());
      canvas.drawString(lineBuf, SCREEN_WIDTH / 2, boxY + 50);

      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      canvas.drawString("Testing credentials (15s)...", SCREEN_WIDTH / 2, boxY + 68);
      footer = "`:Cancel";
      break;

    case WifiManualStep::SUCCESS:
      canvas.setFont(&fonts::Font2);
      canvas.setTextDatum(middle_center);
      canvas.setTextColor(Theme::WIFI_CONNECTED, Theme::MANTLE);
      canvas.drawString("Connected!", SCREEN_WIDTH / 2, boxY + 22);

      canvas.setFont(&fonts::Font0);
      canvas.setTextColor(Theme::TEXT, Theme::MANTLE);
      snprintf(lineBuf, sizeof(lineBuf), "SSID: %.28s", view.ssid.c_str());
      canvas.drawString(lineBuf, SCREEN_WIDTH / 2, boxY + 42);

      canvas.setTextColor(Theme::ACCENT_WIFI, Theme::MANTLE);
      snprintf(lineBuf, sizeof(lineBuf), "IP: %.24s", view.ip.c_str());
      canvas.drawString(lineBuf, SCREEN_WIDTH / 2, boxY + 57);

      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      canvas.drawString("Wi-Fi settings saved", SCREEN_WIDTH / 2, boxY + 73);
      footer = "Ent / `:Back to Settings";
      break;

    case WifiManualStep::FAILED:
      canvas.setFont(&fonts::Font2);
      canvas.setTextDatum(middle_center);
      canvas.setTextColor(Theme::WIFI_ERROR, Theme::MANTLE);
      canvas.drawString("Connection Failed", SCREEN_WIDTH / 2, boxY + 26);

      canvas.setFont(&fonts::Font0);
      canvas.setTextColor(Theme::TEXT, Theme::MANTLE);
      snprintf(lineBuf, sizeof(lineBuf), "SSID: %.28s", view.ssid.c_str());
      canvas.drawString(lineBuf, SCREEN_WIDTH / 2, boxY + 50);

      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      canvas.drawString("Check SSID or password", SCREEN_WIDTH / 2, boxY + 68);
      footer = "Enter:Retry | `:Back";
      break;
  }

  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(bottom_center);
  canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
  canvas.drawString(footer, SCREEN_WIDTH / 2, SCREEN_HEIGHT - 3);

  canvas.pushSprite(0, 0);
}

void uiDrawIrLearn(const IrLearnView& view, WifiState wifiState, int batteryPct) {
  canvas.fillScreen(Theme::BG);
  drawStatusBar("IR Learn", batteryPct, wifiState);

  uint16_t borderColor = Theme::ACCENT_TV;
  switch (view.step) {
    case IrLearnStep::WAIT_SIGNAL:
      borderColor = Theme::WIFI_CONNECTING;
      break;
    case IrLearnStep::SAVED:
      borderColor = Theme::BATTERY_OK;
      break;
    case IrLearnStep::SAVE_FAILED:
      borderColor = Theme::BATTERY_LOW;
      break;
    case IrLearnStep::ENTER_REMOTE_NAME:
    case IrLearnStep::NAME_BUTTON:
      break;
  }

  constexpr int16_t boxX = 8;
  constexpr int16_t boxY = 26;
  constexpr int16_t boxW = SCREEN_WIDTH - 16;
  constexpr int16_t boxH = 92;
  canvas.fillRoundRect(boxX, boxY, boxW, boxH, 6, Theme::MANTLE);
  canvas.drawRoundRect(boxX, boxY, boxW, boxH, 6, borderColor);

  auto drawInputField = [&](int16_t inputY) {
    constexpr int16_t inX = boxX + 6;
    constexpr int16_t inW = boxW - 12;
    constexpr int16_t inH = 20;
    canvas.fillRoundRect(inX, inputY, inW, inH, 4, Theme::SURFACE);
    canvas.drawRoundRect(inX, inputY, inW, inH, 4, Theme::ACCENT_TV);

    constexpr size_t maxVis = 28;
    const size_t len = view.inputBuffer.size();
    const size_t start = len > maxVis ? (len - maxVis) : 0;
    const size_t visLen = len - start;

    char fieldBuf[40];
    size_t pos = 0;
    fieldBuf[pos++] = '>';
    fieldBuf[pos++] = ' ';
    for (size_t i = 0; i < visLen && pos < sizeof(fieldBuf) - 2; ++i) {
      fieldBuf[pos++] = view.inputBuffer[start + i];
    }
    fieldBuf[pos++] = view.cursorVisible ? '_' : ' ';
    fieldBuf[pos] = '\0';

    canvas.setFont(&fonts::Font0);
    canvas.setTextDatum(middle_left);
    canvas.setTextColor(Theme::TEXT, Theme::SURFACE);
    canvas.drawString(fieldBuf, inX + 6, inputY + (inH / 2));
  };

  const char* pinLabel = view.rxPin == GROVE_PIN_G2 ? "G2" : "G1";
  char lineBuf[44];
  char footerBuf[44];
  snprintf(footerBuf, sizeof(footerBuf), "`:Back");

  switch (view.step) {
    case IrLearnStep::ENTER_REMOTE_NAME:
      canvas.setFont(&fonts::Font2);
      canvas.setTextDatum(middle_left);
      canvas.setTextColor(Theme::ACCENT_TV, Theme::MANTLE);
      canvas.drawString("Remote Name:", boxX + 8, boxY + 15);

      drawInputField(boxY + 29);

      canvas.setFont(&fonts::Font0);
      canvas.setTextDatum(middle_left);
      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      snprintf(lineBuf, sizeof(lineBuf), "Grove RX: %s (Tab: pin)", pinLabel);
      canvas.drawString(lineBuf, boxX + 8, boxY + 62);
      canvas.drawString("Saves to /remotes/<name>.ir", boxX + 8, boxY + 76);
      snprintf(footerBuf, sizeof(footerBuf), "Ent:Start | Tab:Pin | `:Back");
      break;

    case IrLearnStep::WAIT_SIGNAL:
      canvas.setFont(&fonts::Font2);
      canvas.setTextDatum(middle_center);
      canvas.setTextColor(Theme::WIFI_CONNECTING, Theme::MANTLE);
      snprintf(lineBuf, sizeof(lineBuf), "Listening on %s...", pinLabel);
      canvas.drawString(lineBuf, SCREEN_WIDTH / 2, boxY + 24);

      canvas.setFont(&fonts::Font0);
      canvas.setTextColor(Theme::TEXT, Theme::MANTLE);
      snprintf(lineBuf, sizeof(lineBuf), "Buttons captured: %u",
               static_cast<unsigned>(view.capturedCount));
      canvas.drawString(lineBuf, SCREEN_WIDTH / 2, boxY + 48);

      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      canvas.drawString("Point remote & press key", SCREEN_WIDTH / 2, boxY + 68);
      if (view.capturedCount > 0) {
        snprintf(footerBuf, sizeof(footerBuf), "s:Save(%u) | p:Pin | `:Cancel",
                 static_cast<unsigned>(view.capturedCount));
      } else {
        snprintf(footerBuf, sizeof(footerBuf), "p:Pin | `:Cancel");
      }
      break;

    case IrLearnStep::NAME_BUTTON:
      canvas.setFont(&fonts::Font0);
      canvas.setTextDatum(middle_left);
      canvas.setTextColor(Theme::BATTERY_OK, Theme::MANTLE);
      snprintf(lineBuf, sizeof(lineBuf), "%.32s", view.lastSummary.c_str());
      canvas.drawString(lineBuf, boxX + 8, boxY + 12);

      canvas.setFont(&fonts::Font2);
      canvas.setTextColor(Theme::ACCENT_TV, Theme::MANTLE);
      canvas.drawString("Button Name:", boxX + 8, boxY + 27);

      drawInputField(boxY + 41);

      canvas.setFont(&fonts::Font0);
      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      canvas.drawString("Tab: Test TX | Fn+Del: Clear", boxX + 8, boxY + 74);
      snprintf(footerBuf, sizeof(footerBuf), "Ent:Add | Tab:Test | `:Skip");
      break;

    case IrLearnStep::SAVED:
      canvas.setFont(&fonts::Font2);
      canvas.setTextDatum(middle_center);
      canvas.setTextColor(Theme::BATTERY_OK, Theme::MANTLE);
      canvas.drawString("Saved!", SCREEN_WIDTH / 2, boxY + 20);

      canvas.setFont(&fonts::Font0);
      canvas.setTextColor(Theme::TEXT, Theme::MANTLE);
      snprintf(lineBuf, sizeof(lineBuf), "%.32s", view.savedPath.c_str());
      canvas.drawString(lineBuf, SCREEN_WIDTH / 2, boxY + 42);

      canvas.setTextColor(Theme::ACCENT_TV, Theme::MANTLE);
      snprintf(lineBuf, sizeof(lineBuf), "%u buttons (%s)",
               static_cast<unsigned>(view.capturedCount), view.storageName.c_str());
      canvas.drawString(lineBuf, SCREEN_WIDTH / 2, boxY + 57);

      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      canvas.drawString("Config reloaded", SCREEN_WIDTH / 2, boxY + 73);
      snprintf(footerBuf, sizeof(footerBuf), "Ent / `:Back to Settings");
      break;

    case IrLearnStep::SAVE_FAILED:
      canvas.setFont(&fonts::Font2);
      canvas.setTextDatum(middle_center);
      canvas.setTextColor(Theme::BATTERY_LOW, Theme::MANTLE);
      canvas.drawString("Save Failed", SCREEN_WIDTH / 2, boxY + 26);

      canvas.setFont(&fonts::Font0);
      canvas.setTextColor(Theme::TEXT, Theme::MANTLE);
      snprintf(lineBuf, sizeof(lineBuf), "%.32s", view.errorText.c_str());
      canvas.drawString(lineBuf, SCREEN_WIDTH / 2, boxY + 52);

      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      canvas.drawString("Check SD card / storage", SCREEN_WIDTH / 2, boxY + 70);
      snprintf(footerBuf, sizeof(footerBuf), "Ent:Retry | `:Back");
      break;
  }

  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(bottom_center);
  canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
  canvas.drawString(footerBuf, SCREEN_WIDTH / 2, SCREEN_HEIGHT - 3);

  canvas.pushSprite(0, 0);
}

void uiDrawHaSetup(const HaSetupView& view, WifiState wifiState, int batteryPct) {
  canvas.fillScreen(Theme::BG);
  drawStatusBar("Home Assistant", batteryPct, wifiState);

  uint16_t borderColor = Theme::ACCENT_WIFI;
  if (view.step == HaSetupStep::SAVED) {
    borderColor = Theme::BATTERY_OK;
  } else if (!view.errorText.empty()) {
    borderColor = Theme::BATTERY_LOW;
  }

  constexpr int16_t boxX = 8;
  constexpr int16_t boxY = 26;
  constexpr int16_t boxW = SCREEN_WIDTH - 16;
  constexpr int16_t boxH = 92;
  canvas.fillRoundRect(boxX, boxY, boxW, boxH, 6, Theme::MANTLE);
  canvas.drawRoundRect(boxX, boxY, boxW, boxH, 6, borderColor);

  auto drawInputField = [&](int16_t inputY, bool mask) {
    constexpr int16_t inX = boxX + 6;
    constexpr int16_t inW = boxW - 12;
    constexpr int16_t inH = 20;
    canvas.fillRoundRect(inX, inputY, inW, inH, 4, Theme::SURFACE);
    canvas.drawRoundRect(inX, inputY, inW, inH, 4, Theme::ACCENT_WIFI);

    constexpr size_t maxVis = 28;
    const size_t len = view.inputBuffer.size();
    const size_t start = len > maxVis ? (len - maxVis) : 0;
    const size_t visLen = len - start;

    char fieldBuf[40];
    size_t pos = 0;
    fieldBuf[pos++] = '>';
    fieldBuf[pos++] = ' ';
    for (size_t i = 0; i < visLen && pos < sizeof(fieldBuf) - 2; ++i) {
      fieldBuf[pos++] = mask ? '*' : view.inputBuffer[start + i];
    }
    fieldBuf[pos++] = view.cursorVisible ? '_' : ' ';
    fieldBuf[pos] = '\0';

    canvas.setFont(&fonts::Font0);
    canvas.setTextDatum(middle_left);
    canvas.setTextColor(Theme::TEXT, Theme::SURFACE);
    canvas.drawString(fieldBuf, inX + 6, inputY + (inH / 2));
  };

  char lineBuf[44];
  const char* footer = "`:Back";

  switch (view.step) {
    case HaSetupStep::WAIT_URL:
      canvas.setFont(&fonts::Font2);
      canvas.setTextDatum(middle_left);
      canvas.setTextColor(Theme::ACCENT_WIFI, Theme::MANTLE);
      canvas.drawString("HA Base URL:", boxX + 8, boxY + 15);

      drawInputField(boxY + 29, false);

      canvas.setFont(&fonts::Font0);
      canvas.setTextDatum(middle_left);
      if (!view.errorText.empty()) {
        canvas.setTextColor(Theme::BATTERY_LOW, Theme::MANTLE);
        snprintf(lineBuf, sizeof(lineBuf), "%.32s", view.errorText.c_str());
        canvas.drawString(lineBuf, boxX + 8, boxY + 62);
      } else {
        canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
        canvas.drawString("e.g. http://192.168.1.50:8123", boxX + 8, boxY + 62);
      }
      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      canvas.drawString("Blank clears | Fn+Del: Clear", boxX + 8, boxY + 76);
      footer = "Ent:Next | Fn+Del:Clr | `:Back";
      break;

    case HaSetupStep::WAIT_TOKEN:
      canvas.setFont(&fonts::Font0);
      canvas.setTextDatum(middle_left);
      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      if (view.url.empty()) {
        snprintf(lineBuf, sizeof(lineBuf), "URL: (Cleared)");
      } else {
        snprintf(lineBuf, sizeof(lineBuf), "URL: %.28s", view.url.c_str());
      }
      canvas.drawString(lineBuf, boxX + 8, boxY + 11);

      canvas.setFont(&fonts::Font2);
      canvas.setTextColor(Theme::ACCENT_WIFI, Theme::MANTLE);
      canvas.drawString("HA Token:", boxX + 8, boxY + 26);

      canvas.setFont(&fonts::Font0);
      canvas.setTextDatum(middle_right);
      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      canvas.drawString(view.maskToken ? "[Mask]" : "[Show]", boxX + boxW - 8, boxY + 26);

      drawInputField(boxY + 39, view.maskToken);

      canvas.setFont(&fonts::Font0);
      canvas.setTextDatum(middle_left);
      if (!view.errorText.empty()) {
        canvas.setTextColor(Theme::BATTERY_LOW, Theme::MANTLE);
        snprintf(lineBuf, sizeof(lineBuf), "%.32s", view.errorText.c_str());
        canvas.drawString(lineBuf, boxX + 8, boxY + 71);
      } else if (view.clearExistingToken) {
        canvas.setTextColor(Theme::BATTERY_LOW, Theme::MANTLE);
        canvas.drawString("Will clear saved token", boxX + 8, boxY + 71);
      } else if (view.hasExistingToken) {
        canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
        canvas.drawString("Blank keeps saved token", boxX + 8, boxY + 71);
      } else {
        canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
        canvas.drawString("Blank skips (or use Web UI)", boxX + 8, boxY + 71);
      }
      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      canvas.drawString("Tab:Mask | Fn+Del:Clr", boxX + 8, boxY + 82);
      footer = "Ent:Save | Tab:Mask | `:Cancel";
      break;

    case HaSetupStep::SAVED:
      canvas.setFont(&fonts::Font2);
      canvas.setTextDatum(middle_center);
      canvas.setTextColor(Theme::BATTERY_OK, Theme::MANTLE);
      canvas.drawString("Saved!", SCREEN_WIDTH / 2, boxY + 22);

      canvas.setFont(&fonts::Font0);
      canvas.setTextColor(Theme::TEXT, Theme::MANTLE);
      if (view.url.empty()) {
        snprintf(lineBuf, sizeof(lineBuf), "URL: (Cleared)");
      } else {
        snprintf(lineBuf, sizeof(lineBuf), "URL: %.28s", view.url.c_str());
      }
      canvas.drawString(lineBuf, SCREEN_WIDTH / 2, boxY + 42);

      canvas.setTextColor(Theme::ACCENT_WIFI, Theme::MANTLE);
      canvas.drawString(view.tokenSavedResult ? "Token: Saved" : "Token: None", SCREEN_WIDTH / 2,
                        boxY + 57);

      canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
      canvas.drawString("Config reloaded", SCREEN_WIDTH / 2, boxY + 73);
      footer = "Ent / `:Back to Settings";
      break;
  }

  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(bottom_center);
  canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
  canvas.drawString(footer, SCREEN_WIDTH / 2, SCREEN_HEIGHT - 3);

  canvas.pushSprite(0, 0);
}

void uiDrawAbout(WifiState wifiState, int batteryPct, const char* configSourceName,
                 size_t deviceCount) {
  canvas.fillScreen(Theme::BG);
  drawStatusBar("About", batteryPct, wifiState);
  drawStatusPill("cpa-remote v" FW_VERSION, Theme::ACCENT_TV, Theme::TEXT);

  constexpr int16_t boxX = 8;
  constexpr int16_t boxY = 54;
  constexpr int16_t boxW = SCREEN_WIDTH - 16;
  constexpr int16_t boxH = 64;
  canvas.fillRoundRect(boxX, boxY, boxW, boxH, 6, Theme::MANTLE);
  canvas.drawRoundRect(boxX, boxY, boxW, boxH, 6, Theme::ACCENT_TV);

  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(Theme::TEXT, Theme::MANTLE);
  canvas.drawString(DEVICE_DISPLAY_NAME, SCREEN_WIDTH / 2, boxY + 12);

  char lineBuf[44];
  const char* src =
      (configSourceName != nullptr && configSourceName[0] != '\0') ? configSourceName : "Built-in";
  snprintf(lineBuf, sizeof(lineBuf), "Config: %s (%u dev)", src,
           static_cast<unsigned>(deviceCount));
  canvas.setTextColor(Theme::SUBTEXT, Theme::MANTLE);
  canvas.drawString(lineBuf, SCREEN_WIDTH / 2, boxY + 26);

  canvas.drawString("Built: " __DATE__, SCREEN_WIDTH / 2, boxY + 40);

  canvas.setTextColor(Theme::ACCENT_WIFI, Theme::MANTLE);
  canvas.drawString("nicholaswilde/cpa-remote", SCREEN_WIDTH / 2, boxY + 54);

  canvas.setTextDatum(bottom_center);
  canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
  canvas.drawString("Ent / `:Back to Settings", SCREEN_WIDTH / 2, SCREEN_HEIGHT - 3);

  canvas.pushSprite(0, 0);
}

void uiDrawMenuOrder(const std::vector<Device>& devices, size_t selected, bool grabbed,
                     WifiState wifiState, int batteryPct) {
  canvas.fillScreen(Theme::BG);
  drawStatusBar("Remote Menus", batteryPct, wifiState);

  std::vector<size_t> remoteIndices;
  std::vector<size_t> visiblePos;
  remoteIndices.reserve(devices.size());
  visiblePos.reserve(devices.size());
  size_t nextVisPos = 1;
  for (size_t i = 0; i < devices.size(); ++i) {
    if (devices[i].mode != DeviceMode::SETTINGS) {
      remoteIndices.push_back(i);
      visiblePos.push_back(devices[i].hidden ? 0 : nextVisPos++);
    }
  }

  const size_t count = remoteIndices.size();
  if (count == 0) {
    canvas.setFont(&fonts::Font0);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
    canvas.drawString("No remotes to order", SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2);

    canvas.setTextDatum(bottom_center);
    canvas.drawString("`:Back to Settings", SCREEN_WIDTH / 2, SCREEN_HEIGHT - 3);
    canvas.pushSprite(0, 0);
    return;
  }

  if (selected >= count) {
    selected = count - 1;
  }

  constexpr int16_t rowX = 8;
  constexpr int16_t rowW = SCREEN_WIDTH - 16;
  constexpr int16_t rowH = 17;
  constexpr int16_t rowGap = 2;
  constexpr int16_t startY = 25;
  constexpr size_t visibleRows = 5;

  size_t windowStart =
      (count > visibleRows && selected >= visibleRows) ? (selected - visibleRows + 1) : 0;
  if (count > visibleRows && windowStart > count - visibleRows) {
    windowStart = count - visibleRows;
  }
  const size_t renderCount = count < visibleRows ? count : visibleRows;

  char labelBuf[32];
  canvas.setFont(&fonts::Font0);

  for (size_t slot = 0; slot < renderCount; ++slot) {
    const size_t i = windowStart + slot;
    const Device& dev = devices[remoteIndices[i]];
    const bool isSelected = (i == selected);
    const bool isGrabbed = isSelected && grabbed;
    const bool isHidden = dev.hidden;
    const int16_t y = startY + static_cast<int16_t>(slot) * (rowH + rowGap);
    const int16_t midY = y + (rowH / 2);
    const uint16_t accent = dev.accentColor != 0 ? dev.accentColor : Theme::ACCENT_SETTINGS;
    const uint16_t barColor = isHidden ? Theme::OVERLAY1 : accent;
    const uint16_t bg = isSelected ? Theme::SURFACE : Theme::MANTLE;
    const uint16_t border =
        isGrabbed ? Theme::HA_ON
                  : (isSelected ? (isHidden ? Theme::WIFI_ERROR : accent) : Theme::SURFACE);
    const uint16_t labelColor =
        isHidden ? (isSelected ? Theme::SUBTEXT : Theme::OVERLAY1)
                 : (isSelected ? Theme::TEXT : Theme::SUBTEXT);

    canvas.fillRoundRect(rowX, y, rowW, rowH, 4, bg);
    canvas.drawRoundRect(rowX, y, rowW, rowH, 4, border);
    canvas.fillRoundRect(rowX + 4, y + 3, 3, 11, 1, barColor);

    const char* prefix = isGrabbed ? "*" : (isSelected ? ">" : " ");
    if (isHidden) {
      snprintf(labelBuf, sizeof(labelBuf), "%s-  %.17s", prefix, dev.name.c_str());
    } else {
      snprintf(labelBuf, sizeof(labelBuf), "%s%u. %.17s", prefix,
               static_cast<unsigned>(visiblePos[i]), dev.name.c_str());
    }
    canvas.setTextDatum(middle_left);
    canvas.setTextColor(labelColor, bg);
    canvas.drawString(labelBuf, rowX + 10, midY);

    const char* rightText = "";
    uint16_t rightColor = Theme::SUBTEXT;
    if (isGrabbed) {
      rightText = "MOVE";
      rightColor = Theme::HA_ON;
    } else if (isHidden) {
      rightText = "HIDE";
      rightColor = isSelected ? Theme::WIFI_ERROR : Theme::OVERLAY1;
    } else if (isSelected) {
      if (count <= 1) {
        rightText = "1/1";
        rightColor = Theme::SUBTEXT;
      } else if (i == 0) {
        rightText = "  >";
        rightColor = Theme::ACCENT_SETTINGS;
      } else if (i + 1 == count) {
        rightText = "<  ";
        rightColor = Theme::ACCENT_SETTINGS;
      } else {
        rightText = "< >";
        rightColor = Theme::ACCENT_SETTINGS;
      }
    } else if (dev.mode == DeviceMode::BLE_KEYBOARD) {
      rightText = "BLE";
      rightColor = Theme::ACCENT_BLE;
    } else if (dev.mode == DeviceMode::WEBHOOK) {
      rightText = "WEB";
      rightColor = Theme::ACCENT_WIFI;
    } else {
      rightText = "IR";
      rightColor = Theme::SUBTEXT;
    }
    canvas.setTextDatum(middle_right);
    canvas.setTextColor(rightColor, bg);
    canvas.drawString(rightText, rowX + rowW - 8, midY);
  }

  if (count > visibleRows) {
    constexpr int16_t trackX = SCREEN_WIDTH - 4;
    constexpr int16_t trackY = startY;
    constexpr int16_t trackH = static_cast<int16_t>(visibleRows * rowH + (visibleRows - 1) * rowGap);
    const int16_t thumbH = static_cast<int16_t>((trackH * visibleRows) / count);
    const int16_t maxThumbOffset = trackH - thumbH;
    const int16_t thumbY =
        trackY + static_cast<int16_t>((maxThumbOffset * windowStart) / (count - visibleRows));
    canvas.fillRoundRect(trackX, trackY, 2, trackH, 1, Theme::MANTLE);
    canvas.fillRoundRect(trackX, thumbY, 2, thumbH, 1, Theme::ACCENT_SETTINGS);
  }

  const bool selectedHidden = devices[remoteIndices[selected]].hidden;
  canvas.setTextDatum(bottom_center);
  canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
  canvas.drawString(grabbed ? ";/. Move | Ent Drop | `:Back"
                            : (selectedHidden ? ";/. ,/ Mov | h:Show | r:Rst | `:Bk"
                                              : ";/. ,/ Mov | h:Hide | r:Rst | `:Bk"),
                    SCREEN_WIDTH / 2, SCREEN_HEIGHT - 3);

  canvas.pushSprite(0, 0);
}
