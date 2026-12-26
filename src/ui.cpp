#include "ui.h"

#include <M5Cardputer.h>
#include <stdio.h>

#include "config.h"

namespace {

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

void drawStatusBar(const char* title, int batteryPct) {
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

  constexpr int16_t iconW = 16;
  constexpr int16_t iconH = 9;
  const int16_t iconX = marginX + barW - iconW - 9;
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
}

}  // namespace

void uiInit() {
  canvas.setColorDepth(16);
  canvas.createSprite(SCREEN_WIDTH, SCREEN_HEIGHT);
  canvas.setTextWrap(false);
}

void uiDrawLauncher(const Device* devices, size_t count, size_t selected, int batteryPct) {
  canvas.fillScreen(Theme::BG);
  drawStatusBar("cpa-remote", batteryPct);

  if (count == 0) {
    canvas.setFont(&fonts::Font2);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
    canvas.drawString("No devices", SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2);
    canvas.pushSprite(0, 0);
    return;
  }

  const Device& current = devices[selected];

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
  if (selected > 0) {
    const Device& prev = devices[selected - 1];
    canvas.fillRoundRect(cardX - sideGap - sideW, sideY, sideW, sideH, 8, Theme::MANTLE);
    canvas.drawRoundRect(cardX - sideGap - sideW, sideY, sideW, sideH, 8, prev.accentColor);

    canvas.setFont(&fonts::Font2);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
    canvas.drawString("<", 24, cardY + (cardH / 2));
  }

  // Right side-peek card + chevron
  if (selected + 1 < count) {
    const Device& next = devices[selected + 1];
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
  canvas.drawString(current.name, SCREEN_WIDTH / 2, cardY + 33);

  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(Theme::SUBTEXT, Theme::SURFACE);
  canvas.drawString(current.subtitle, SCREEN_WIDTH / 2, cardY + 54);

  // Page indicator dots
  constexpr int16_t dotSpacing = 12;
  const int16_t totalDotW = static_cast<int16_t>((count - 1) * dotSpacing);
  const int16_t dotStartX = (SCREEN_WIDTH - totalDotW) / 2;
  constexpr int16_t dotY = 110;
  for (size_t i = 0; i < count; ++i) {
    const int16_t dx = dotStartX + static_cast<int16_t>(i * dotSpacing);
    if (i == selected) {
      canvas.fillCircle(dx, dotY, 3, current.accentColor);
    } else {
      canvas.fillCircle(dx, dotY, 2, Theme::SURFACE);
    }
  }

  // Footer hint
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(bottom_center);
  canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
  canvas.drawString(", / Move | Enter Open", SCREEN_WIDTH / 2, SCREEN_HEIGHT - 3);

  canvas.pushSprite(0, 0);
}

namespace {

void drawCommandGrid(const Device& device) {
  // Compact 2-column keybinding cheatsheet
  constexpr int16_t gridTop = 55;
  constexpr int16_t rowH = 15;
  constexpr int16_t colWidth = (SCREEN_WIDTH - 16) / 2;
  constexpr size_t maxVisible = 8;
  const size_t showCount = device.commandCount < maxVisible ? device.commandCount : maxVisible;

  char keyBuf[4];
  char lineBuf[24];
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(middle_left);

  for (size_t i = 0; i < showCount; ++i) {
    const IrCommand& cmd = device.commands[i];
    const int16_t col = static_cast<int16_t>(i % 2);
    const int16_t row = static_cast<int16_t>(i / 2);
    const int16_t x = 10 + (col * colWidth);
    const int16_t y = gridTop + (row * rowH) + (rowH / 2);

    const char* keyText = formatKeyName(cmd.key, keyBuf, sizeof(keyBuf));
    snprintf(lineBuf, sizeof(lineBuf), "%s", keyText);

    // Mini key badge
    constexpr int16_t badgeW = 24;
    constexpr int16_t badgeH = 11;
    canvas.fillRoundRect(x, y - (badgeH / 2), badgeW, badgeH, 2, Theme::MANTLE);
    canvas.drawRoundRect(x, y - (badgeH / 2), badgeW, badgeH, 2, device.accentColor);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(device.accentColor, Theme::MANTLE);
    canvas.drawString(lineBuf, x + (badgeW / 2), y);

    // Command label
    canvas.setTextDatum(middle_left);
    canvas.setTextColor(cmd.code == 0 ? Theme::SUBTEXT : Theme::TEXT, Theme::BG);
    canvas.drawString(cmd.label, x + badgeW + 5, y);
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

}  // namespace

void uiDrawRemote(const Device& device, const char* statusText, int batteryPct) {
  canvas.fillScreen(Theme::BG);
  drawStatusBar(device.name, batteryPct);
  drawStatusPill(statusText, device.accentColor, Theme::TEXT);
  drawCommandGrid(device);

  // Footer hint
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(bottom_center);
  canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
  canvas.drawString("` (Esc) : Devices", SCREEN_WIDTH / 2, SCREEN_HEIGHT - 3);

  canvas.pushSprite(0, 0);
}

void uiDrawBleRemote(const Device& device, bool connected, bool typeMode,
                     const char* statusText, int batteryPct) {
  canvas.fillScreen(Theme::BG);
  drawStatusBar(typeMode ? "BLE · TYPE" : "BLE · NAV", batteryPct);

  const uint16_t borderColor = connected ? Theme::BATTERY_OK : Theme::BLE_WAIT;
  const uint16_t textColor = connected ? Theme::TEXT : Theme::BLE_WAIT;
  drawStatusPill(statusText, borderColor, textColor);

  if (!typeMode) {
    drawCommandGrid(device);
    canvas.setFont(&fonts::Font0);
    canvas.setTextDatum(bottom_center);
    canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
    canvas.drawString("Tab:Type =/-:Vol m:Mute `:Back", SCREEN_WIDTH / 2, SCREEN_HEIGHT - 3);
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
    canvas.drawString("Fn+;.,/ Arrows | Fn+Del Esc", SCREEN_WIDTH / 2, boxY + 31);
    canvas.drawString("Opt+Del: Clear BLE Bonds", SCREEN_WIDTH / 2, boxY + 47);

    canvas.setTextDatum(bottom_center);
    canvas.setTextColor(Theme::SUBTEXT, Theme::BG);
    canvas.drawString("Tab:Nav | `:Devices", SCREEN_WIDTH / 2, SCREEN_HEIGHT - 3);
  }

  canvas.pushSprite(0, 0);
}
