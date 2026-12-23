#include "VaultUI.h"
#include "VaultArt.h"
#include "SettingsStore.h"
#include "config.h"
#include "shared.h"
#include "utils.h"

extern const char *menu_items[];
extern bool sdCardPresent;

VaultPalette g_vaultPalette = VAULT_GREEN;

void vaultSetAmber(bool amber) {
  g_vaultPalette = amber ? VAULT_AMBER : VAULT_GREEN;
  applyThemeToPalette(Theme::Vault);
}

// Theme-aware colors behind the macros in ThemeColors.h. The literals are the
// stock values.
uint16_t uiWhite()     { return vaultActive() ? V_BRIGHT : 0xFFFF; }
uint16_t uiGray()      { return vaultActive() ? V_MID    : 0x8410; }
uint16_t uiDarkGray()  { return vaultActive() ? V_DIM    : 0x4208; }
uint16_t uiLightGray() { return vaultActive() ? V_MID    : 0xC618; }
uint16_t uiTint(uint16_t stock) { return vaultActive() ? V_MID : stock; }
uint16_t uiOnAccent()  { return vaultActive() ? V_BG     : 0xFFFF; }
uint16_t uiGreen()     { return vaultActive() ? V_BRIGHT : 0xB721; }

void vaultBar(int x, int y, int w, int h, uint8_t pct) {
  const int SEG = 5;
  const int GAP = 1;
  if (pct > 100) pct = 100;

  int count = (w + GAP) / (SEG + GAP);
  int filled = (count * pct + 50) / 100;

  for (int i = 0; i < count; ++i) {
    tft.fillRect(x + i * (SEG + GAP), y, SEG, h, i < filled ? V_BRIGHT : V_DIM);
  }
}

namespace {

constexpr int TAB_COUNT = 8;
constexpr int TAB_COLS  = 4;
constexpr int TAB_W     = 60;
constexpr int TAB_H     = 20;
constexpr int TAB_Y     = 22;
constexpr int RULE_Y    = 64;

constexpr int FIGURE_X = 88;
constexpr int FIGURE_Y = 100;
constexpr int FIGURE_W = 64;
constexpr int FIGURE_H = 96;

constexpr int BAR_W    = 50;
constexpr int BAR_H    = 8;
constexpr int BAR_INK  = 47;  // width vaultBar actually paints for BAR_W
constexpr int BAR_LEFT  = 14;
constexpr int BAR_MID   = 97;
constexpr int BAR_RIGHT = 179;

constexpr int FOOT_Y     = 272;
constexpr int FOOT_W     = 76;
constexpr int FOOT_H     = 40;
constexpr int FOOT_PWR_X = 2;
constexpr int FOOT_VER_X = 82;
constexpr int FOOT_SD_X  = 162;

void centredText(const char* text, int x, int w, int y, uint16_t fg, uint16_t bg = V_BG) {
  tft.setTextFont(1);
  tft.setTextSize(1);
  tft.setTextColor(fg, bg);
  tft.setCursor(x + (w - tft.textWidth(text)) / 2, y);
  tft.print(text);
}

void drawTab(int i, bool selected) {
  int16_t x, y, w, h;
  vaultTabRect(i, x, y, w, h);
  const uint16_t bg = selected ? V_BRIGHT : V_BG;
  tft.fillRect(x, y, w, h, bg);
  centredText(menu_items[i], x, w, y + 6, selected ? V_BG : V_MID, bg);
}

void drawRule(int selected) {
  tft.drawFastHLine(0, RULE_Y, tft.width(), V_DIM);
  tft.drawFastHLine((selected % TAB_COLS) * TAB_W, RULE_Y, TAB_W, V_BG);
}

// Label over a bar. warn marks a missing part: amber label and frame.
void drawCondition(const char* label, int x, int y, uint8_t pct, bool warn = false) {
  centredText(label, x, BAR_INK, y, warn ? V_WARN : V_MID);
  tft.fillRect(x - 2, y + 8, BAR_INK + 4, BAR_H + 4, V_BG);
  vaultBar(x, y + 10, BAR_W, BAR_H, pct);
  if (warn) {
    tft.drawRect(x - 2, y + 8, BAR_INK + 4, BAR_H + 4, V_WARN);
  }
}

void drawFooterBox(int x) {
  tft.fillRect(x, FOOT_Y, FOOT_W, FOOT_H, V_BG);
  tft.drawRect(x, FOOT_Y, FOOT_W, FOOT_H, V_DIM);
}

// Boards without a battery divider run on external power: no percentage.
constexpr bool HAS_BATTERY_ADC = (BATTERY_ADC_PIN >= 0);

void drawFooterPower(uint8_t pct) {
  char text[12];
  if (HAS_BATTERY_ADC) {
    snprintf(text, sizeof(text), "PWR %u%%", static_cast<unsigned>(pct));
  } else {
    snprintf(text, sizeof(text), "PWR EXT");
  }
  drawFooterBox(FOOT_PWR_X);
  centredText(text, FOOT_PWR_X, FOOT_W, FOOT_Y + 8, V_BRIGHT);
  vaultBar(FOOT_PWR_X + 8, FOOT_Y + 23, 60, BAR_H, pct);
}

// With a card-detect switch the state is "card present"; without one it is
// "filesystem mounted", which cannot tell a missing card from an idle slot.
bool sdReady() {
#ifdef SD_CD
  return sdCardPresent;
#else
  return sdFsMounted();
#endif
}

#ifdef SD_CD
constexpr bool     SD_HAS_DETECT = true;
#define SD_OFF_INK V_WARN
constexpr const char* SD_OFF_TEXT = "NO SD";
#else
constexpr bool     SD_HAS_DETECT = false;
#define SD_OFF_INK V_MID
constexpr const char* SD_OFF_TEXT = "SD --";
#endif

void drawFooterSd(bool present) {
  drawFooterBox(FOOT_SD_X);
  centredText(present ? "SD OK" : SD_OFF_TEXT, FOOT_SD_X, FOOT_W, FOOT_Y + 16,
              present ? V_BRIGHT : SD_OFF_INK);
}

// Same rule as the status bar: ignore ADC noise under 3 percent above 25.
bool batteryMeaningfulChange(int newPct, int oldPct) {
  if (oldPct < 0) return true;
  if (newPct <= 25 || oldPct <= 25) return newPct != oldPct;
  const int d = newPct - oldPct;
  return d >= 3 || d <= -3;
}

// Repaints only the values that changed since they were last painted.
void drawConditionValues(bool full) {
  static int lastPwr  = -1;
  static int lastSd   = -1;
  static int lastWifi = -1;
  static int lastBle  = -1;

  if (full) {
    lastPwr = lastSd = lastWifi = lastBle = -1;
  }

  // Same formula as drawStatusBar(). A full static bar on external power.
  int pwr = 100;
  if (HAS_BATTERY_ADC) {
    pwr = ::map(currentBatteryVoltage * 100, 300, 420, 0, 100);
    pwr = constrain(pwr, 0, 100);
  }
  const int sd   = sdReady() ? 1 : 0;
  const int wifi = constrain(WifiScan::getLastCount() * 5, 0, 100);
  const int ble  = constrain(BleScan::getLastCount() * 5, 0, 100);

  if (wifi != lastWifi) {
    drawCondition("WIFI", BAR_MID, 72, wifi);
    lastWifi = wifi;
  }
  if (ble != lastBle) {
    drawCondition("BLE", BAR_LEFT, 116, ble);
    lastBle = ble;
  }
  if (sd != lastSd) {
    drawCondition("SD", BAR_LEFT, 164, sd ? 100 : 0, SD_HAS_DETECT && !sd);
    drawFooterSd(sd);
    lastSd = sd;
  }
  if (batteryMeaningfulChange(pwr, lastPwr)) {
    drawCondition("PWR", BAR_MID, 212, pwr);
    drawFooterPower(pwr);
    lastPwr = pwr;
  }
}

}  // namespace

void vaultTabRect(int i, int16_t& x, int16_t& y, int16_t& w, int16_t& h) {
  x = (i % TAB_COLS) * TAB_W;
  y = TAB_Y + (i / TAB_COLS) * TAB_H;
  w = TAB_W;
  h = TAB_H;
}

void vaultDrawHome(int selected, int lastSelected, bool full) {
  if (full) {
    tft.fillScreen(V_BG);
    for (int i = 0; i < TAB_COUNT; ++i) {
      drawTab(i, i == selected);
    }
    drawRule(selected);

    tft.drawBitmap(FIGURE_X, FIGURE_Y, VAULT_FIGURE, FIGURE_W, FIGURE_H, V_BRIGHT);
    drawCondition("2.4G", BAR_RIGHT, 116, 100);
    drawCondition("SUBG", BAR_RIGHT, 164, 100);

    drawFooterBox(FOOT_VER_X);
    centredText(ESP32DIV_VERSION, FOOT_VER_X, FOOT_W, FOOT_Y + 16, V_MID);
  } else if (selected != lastSelected) {
    if (lastSelected >= 0 && lastSelected < TAB_COUNT) {
      drawTab(lastSelected, false);
    }
    drawTab(selected, true);
    drawRule(selected);
  }

  drawConditionValues(full);
}

void vaultDrawHeader(const char* title) {
  tft.fillRect(0, 20, tft.width(), 10, V_BG);
  tft.setTextFont(1);
  tft.setTextSize(1);
  tft.setTextColor(V_BRIGHT, V_BG);
  tft.setCursor(10, 21);
  tft.print(title);
}

void vaultDrawListRow(int y, const unsigned char* icon, const char* label, bool selected) {
  const uint16_t fg = selected ? V_BG : V_MID;
  const uint16_t bg = selected ? V_BRIGHT : V_BG;
  tft.fillRect(0, y, tft.width(), 28, bg);
  tft.drawBitmap(10, y + 6, icon, 16, 16, fg);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextColor(fg, bg);
  tft.setCursor(30, y + 6);
  tft.print(label);
}

void vaultDrawTile(int x, int y, int w, int h, const unsigned char* icon,
                   const char* label, bool selected) {
  const uint16_t fg = selected ? V_BG : V_MID;
  const uint16_t bg = selected ? V_BRIGHT : V_BG;
  tft.fillRect(x, y, w, h, bg);
  if (!selected) {
    tft.drawRect(x, y, w, h, V_DIM);
  }
  tft.drawBitmap(x + (w - 16) / 2, y + 10, icon, 16, 16, fg);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextColor(fg, bg);
  tft.setCursor(x + (w - tft.textWidth(label)) / 2, y + 30);
  tft.print(label);
}

void vaultDrawFooterButton(int x, int y, int w, int h, const unsigned char* icon,
                           const char* label, bool iconRight, bool focused) {
  const uint16_t fg = focused ? V_BG : V_BRIGHT;
  const uint16_t bg = focused ? V_BRIGHT : V_BG;
  tft.fillRect(x, y, w, h, bg);
  if (!focused) {
    tft.drawRect(x, y, w, h, V_DIM);
  }
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextColor(fg, bg);

  const int iconY = y + (h - 16) / 2;
  int iconX = x + 10;
  int textX = x + 30;
  if (iconRight) {
    iconX = x + w - 10 - 16;
    textX = iconX - 4 - tft.textWidth(label);
  }
  tft.drawBitmap(iconX, iconY, icon, 16, 16, fg);
  tft.setCursor(textX, iconY);
  tft.print(label);
}
