#include "VaultUI.h"
#include "VaultArt.h"
#include "SettingsStore.h"
#include "Touchscreen.h"
#include "config.h"
#include "shared.h"
#include "utils.h"

extern bool sdCardPresent;

VaultPalette g_vaultPalette = VAULT_GREEN;

void vaultSetAmber(bool amber) {
  g_vaultPalette = amber ? VAULT_AMBER : VAULT_GREEN;
  applyThemeToPalette(Theme::Vault);
}

// Palette colors behind the macros in ThemeColors.h.
uint16_t uiWhite()     { return V_BRIGHT; }
uint16_t uiGray()      { return V_MID; }
uint16_t uiDarkGray()  { return V_DIM; }
uint16_t uiLightGray() { return V_MID; }
uint16_t uiTint()      { return V_MID; }
uint16_t uiOnAccent()  { return V_BG; }
uint16_t uiGreen()     { return V_BRIGHT; }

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

constexpr int TAB_COUNT = VAULT_HOME_TABS;
constexpr int TAB_COLS  = VAULT_HOME_COLS;
constexpr int TAB_W     = 240 / TAB_COLS;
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

// Where each condition bar's label starts, by VaultHomeBar.
struct BarSpot { int16_t x, y; };
constexpr BarSpot BAR_SPOTS[] = {
    {BAR_MID, 72},     // WIFI
    {BAR_LEFT, 116},   // BLE
    {BAR_RIGHT, 116},  // 2.4G
    {BAR_RIGHT, 164},  // SUBG
    {BAR_LEFT, 164},   // SD
    {BAR_MID, 212},    // PWR
};
// The touch area around a bar: its ink is 51 x 20.
constexpr int BAR_HIT_PAD_X = 12;
constexpr int BAR_HIT_PAD_Y = 8;
constexpr int BAR_INK_H     = BAR_H + 12;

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
  centredText(home_tab_labels[i], x, w, y + 6, selected ? V_BG : V_MID, bg);
}

void drawRule(int selected) {
  tft.drawFastHLine(0, RULE_Y, tft.width(), V_DIM);
  tft.drawFastHLine((selected % TAB_COLS) * TAB_W, RULE_Y, TAB_W, V_BG);
}

// Label over a bar. warn marks a missing part: label and frame in warning ink.
void drawCondition(const char* label, int bar, uint8_t pct, bool warn = false) {
  const int x = BAR_SPOTS[bar].x;
  const int y = BAR_SPOTS[bar].y;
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
    drawCondition("WIFI", VAULT_BAR_WIFI, wifi);
    lastWifi = wifi;
  }
  if (ble != lastBle) {
    drawCondition("BLE", VAULT_BAR_BLE, ble);
    lastBle = ble;
  }
  if (sd != lastSd) {
    drawCondition("SD", VAULT_BAR_SD, sd ? 100 : 0, SD_HAS_DETECT && !sd);
    drawFooterSd(sd);
    lastSd = sd;
  }
  if (batteryMeaningfulChange(pwr, lastPwr)) {
    drawCondition("PWR", VAULT_BAR_PWR, pwr);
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

int vaultHomeBarAt(int x, int y) {
  for (int bar = VAULT_BAR_WIFI; bar < VAULT_BAR_PWR; ++bar) {
    const BarSpot& s = BAR_SPOTS[bar];
    if (x >= s.x - BAR_HIT_PAD_X && x < s.x + BAR_INK + BAR_HIT_PAD_X &&
        y >= s.y - BAR_HIT_PAD_Y && y < s.y + BAR_INK_H + BAR_HIT_PAD_Y) {
      return bar;
    }
  }
  return VAULT_BAR_NONE;
}

void vaultHomeBarPress(int bar) {
  if (bar < VAULT_BAR_WIFI || bar > VAULT_BAR_PWR) return;
  const BarSpot& s = BAR_SPOTS[bar];
  tft.drawRect(s.x - 5, s.y - 4, BAR_INK + 10, BAR_INK_H + 8, V_BRIGHT);
}

void vaultDrawHome(int selected, int lastSelected, bool full) {
  if (full) {
    tft.fillScreen(V_BG);
    for (int i = 0; i < TAB_COUNT; ++i) {
      drawTab(i, i == selected);
    }
    drawRule(selected);

    tft.drawBitmap(FIGURE_X, FIGURE_Y, VAULT_FIGURE, FIGURE_W, FIGURE_H, V_BRIGHT);
    drawCondition("2.4G", VAULT_BAR_NRF, 100);
    drawCondition("SUBG", VAULT_BAR_SUBGHZ, 100);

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

/*──────────────────────── Loading card and OK gate ────────────────────────*/

namespace {

constexpr int STRANGER_W = 120;
constexpr int STRANGER_H = 180;

// Top of the art, leaving room under it for the title and the status line.
int strangerY() { return (tft.height() - STRANGER_H - 44) / 2 + 6; }

}  // namespace

void vaultDrawStranger(const char* title) {
  tft.fillScreen(V_BG);
  const int y = strangerY();
  tft.drawBitmap((tft.width() - STRANGER_W) / 2, y, VAULT_STRANGER,
                 STRANGER_W, STRANGER_H, V_BRIGHT);
  tft.setTextFont(1);
  tft.setTextSize(2);
  tft.setTextColor(V_BRIGHT, V_BG);
  tft.setCursor((tft.width() - tft.textWidth(title)) / 2, y + STRANGER_H + 8);
  tft.print(title);
  tft.setTextSize(1);
}

void vaultStrangerStatus(const char* text) {
  const int y = strangerY() + STRANGER_H + 30;
  tft.fillRect(0, y, tft.width(), 8, V_BG);
  centredText(text, 0, tft.width(), y, V_MID);
}

void vaultOkGate(const char* title, const char* line1, const char* line2) {
  const int W = tft.width();
  const int H = tft.height();
  const int boxW = W - 24;
  const int boxH = 132;
  const int boxX = 12;
  const int boxY = (H - boxH) / 2;

  tft.fillScreen(V_BG);
  tft.drawRect(boxX, boxY, boxW, boxH, V_BRIGHT);
  tft.drawRect(boxX + 2, boxY + 2, boxW - 4, boxH - 4, V_DIM);

  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextColor(V_BRIGHT, V_BG);
  tft.setCursor(boxX + (boxW - tft.textWidth(title)) / 2, boxY + 12);
  tft.print(title);
  tft.drawFastHLine(boxX + 10, boxY + 32, boxW - 20, V_DIM);

  tft.setTextColor(V_MID, V_BG);
  tft.setCursor(boxX + (boxW - tft.textWidth(line1)) / 2, boxY + 42);
  tft.print(line1);
  if (line2) {
    tft.setCursor(boxX + (boxW - tft.textWidth(line2)) / 2, boxY + 60);
    tft.print(line2);
  }

  const int btnW = 80;
  const int btnH = 28;
  const int btnX = boxX + (boxW - btnW) / 2;
  const int btnY = boxY + boxH - btnH - 12;
  tft.fillRect(btnX, btnY, btnW, btnH, V_BRIGHT);
  tft.setTextColor(V_BG, V_BRIGHT);
  tft.setCursor(btnX + (btnW - tft.textWidth("OK")) / 2, btnY + 6);
  tft.print("OK");

  // The press that brought the prompt up must end before one can dismiss it.
  uint32_t start = millis();
  while ((isTouchDownDismiss() || isButtonPressed(BTN_SELECT)) && millis() - start < 1500) {
    delay(10);
  }
  for (;;) {
    int tx, ty;
    if (isButtonPressed(BTN_SELECT)) break;
    if (readTouchXY(tx, ty) && tx >= btnX - 12 && tx <= btnX + btnW + 12 &&
        ty >= btnY - 12 && ty <= btnY + btnH + 12) {
      break;
    }
    delay(15);
  }
  start = millis();
  while ((isTouchDownDismiss() || isButtonPressed(BTN_SELECT)) && millis() - start < 1500) {
    delay(10);
  }
}

/*──────────────────────── Radios screen ────────────────────────*/

namespace {

struct RadiosLayout {
  int titleY;
  int listX, listY, listW, rowH, rows;
  int detailX, detailY, detailW, detailH;
  int noteX, noteY, noteCols, noteRows;  // note text block, in 6x8 characters
  int iconX, iconY;
  int openX, openY;
  int tabY, tabH, tabW;
};

constexpr int RADIO_ICON = 48;  // a 16x16 icon at three times its size
constexpr int OPEN_W = 52;
constexpr int OPEN_H = 20;

// Portrait stacks the list over a wide detail strip, with OPEN under the
// figure so the note gets the strip's full height. Landscape puts the list on
// the left and the detail pane on the right, as on the Pip-Boy.
RadiosLayout radiosLayout() {
  RadiosLayout l;
  const int W = tft.width();
  const int H = tft.height();
  l.titleY = 22;
  l.tabH   = 30;
  l.tabY   = H - l.tabH;
  l.tabW   = W / (VAULT_RADIO_TABS + 1);
  l.listX  = 0;
  l.listY  = 44;
  l.rowH   = 21;
  if (W > H) {
    l.listW   = 168;
    l.rows    = (l.tabY - 6 - l.listY) / l.rowH;
    l.detailX = l.listW + 4;
    l.detailY = l.listY;
    l.detailW = W - l.detailX - 4;
    l.detailH = l.tabY - 6 - l.detailY;
    l.iconX   = l.detailX + (l.detailW - RADIO_ICON) / 2;
    l.iconY   = l.detailY + 8;
    l.noteX   = l.detailX + 8;
    l.noteY   = l.iconY + RADIO_ICON + 8;
    l.noteCols = (l.detailW - 16) / 6;
    l.openX   = l.detailX + l.detailW - OPEN_W - 6;
    l.openY   = l.detailY + l.detailH - OPEN_H - 6;
    l.noteRows = (l.openY - 4 - l.noteY) / 10;
  } else {
    l.listW   = W;
    l.rows    = 7;
    l.detailX = 4;
    l.detailY = l.listY + l.rows * l.rowH + 6;
    l.detailW = W - 8;
    l.detailH = l.tabY - 6 - l.detailY;
    l.iconX   = l.detailX + 10;
    l.iconY   = l.detailY + 6;
    l.openX   = l.iconX + (RADIO_ICON - OPEN_W) / 2;
    l.openY   = l.iconY + RADIO_ICON + 5;
    l.noteX   = l.iconX + RADIO_ICON + 12;
    l.noteY   = l.detailY + 8;
    l.noteCols = (l.detailX + l.detailW - 8 - l.noteX) / 6;
    l.noteRows = (l.detailH - 16) / 10;
  }
  return l;
}

// Prints text in the 6x8 font, wrapped at spaces to cols characters a line.
void wrappedText(const char* text, int x, int y, int cols, int maxRows, uint16_t fg) {
  tft.setTextFont(1);
  tft.setTextSize(1);
  tft.setTextColor(fg, V_BG);
  int row = 0;
  while (*text && row < maxRows) {
    while (*text == ' ') ++text;
    int len = strlen(text);
    if (len > cols) {
      len = cols;
      // Break at the last space that fits; a longer word is split.
      for (int i = cols; i > 0; --i) {
        if (text[i] == ' ') { len = i; break; }
      }
    }
    tft.setCursor(x, y + row * 10);
    for (int i = 0; i < len; ++i) tft.print(text[i]);
    text += len;
    ++row;
  }
}

void drawIconScaled(int x, int y, const unsigned char* icon, int scale, uint16_t fg) {
  for (int row = 0; row < 16; ++row) {
    for (int col = 0; col < 16; ++col) {
      const uint8_t bits = pgm_read_byte(icon + row * 2 + col / 8);
      if (bits & (0x80 >> (col % 8))) {
        tft.fillRect(x + col * scale, y + row * scale, scale, scale, fg);
      }
    }
  }
}

}  // namespace

int vaultRadiosVisibleRows() { return radiosLayout().rows; }

void vaultRadiosDrawFrame(const char* title) {
  const RadiosLayout l = radiosLayout();
  tft.fillScreen(V_BG);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextColor(V_BRIGHT, V_BG);
  tft.setCursor(8, l.titleY);
  tft.print(title);
  // The rule runs from the title to the right edge and turns down at the end.
  const int ruleX = 8 + tft.textWidth(title) + 8;
  const int ruleY = l.titleY + 8;
  tft.drawFastHLine(ruleX, ruleY, tft.width() - ruleX - 4, V_MID);
  tft.drawFastVLine(tft.width() - 5, ruleY, 6, V_MID);
}

void vaultRadiosDrawCount(int position, int count) {
  const RadiosLayout l = radiosLayout();
  char text[8];
  snprintf(text, sizeof(text), "%02d/%02d", position, count);
  // Sits in a gap in the rule, like the stat boxes on the Pip-Boy title line.
  const int w = 5 * 6 + 8;
  const int x = tft.width() - w - 16;
  tft.fillRect(x, l.titleY + 3, w, 11, V_BG);
  centredText(text, x, w, l.titleY + 5, V_MID);
}

void vaultRadiosDrawRow(int slot, const char* label, bool selected) {
  const RadiosLayout l = radiosLayout();
  if (slot < 0 || slot >= l.rows) return;
  const int y = l.listY + slot * l.rowH;
  const int w = l.listW - 8;  // leaves the scroll thumb's column clear
  tft.fillRect(l.listX, y, w, l.rowH, V_BG);
  if (!label) return;
  if (selected) {
    tft.drawRect(l.listX + 2, y, w - 2, l.rowH, V_BRIGHT);
  }
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextColor(selected ? V_BRIGHT : V_MID, V_BG);
  tft.setCursor(l.listX + 10, y + (l.rowH - 16) / 2);
  tft.print(label);
}

void vaultRadiosDrawScroll(int count, int top) {
  const RadiosLayout l = radiosLayout();
  const int x = l.listX + l.listW - 5;
  const int h = l.rows * l.rowH;
  tft.fillRect(x, l.listY, 3, h, V_BG);
  if (count <= l.rows) return;
  tft.drawFastVLine(x + 1, l.listY, h, V_DIM);
  const int thumbH = h * l.rows / count;
  const int thumbY = l.listY + (h - thumbH) * top / (count - l.rows);
  tft.fillRect(x, thumbY, 3, thumbH, V_MID);
}

void vaultRadiosDrawDetail(const unsigned char* icon, const char* note) {
  const RadiosLayout l = radiosLayout();
  tft.fillRect(l.detailX, l.detailY, l.detailW, l.detailH, V_BG);
  tft.drawRect(l.detailX, l.detailY, l.detailW, l.detailH, V_DIM);
  drawIconScaled(l.iconX, l.iconY, icon, RADIO_ICON / 16, V_BRIGHT);
  wrappedText(note, l.noteX, l.noteY, l.noteCols, l.noteRows, V_MID);

  tft.drawRect(l.openX, l.openY, OPEN_W, OPEN_H, V_BRIGHT);
  tft.drawRect(l.openX + 1, l.openY + 1, OPEN_W - 2, OPEN_H - 2, V_BRIGHT);
  centredText("OPEN", l.openX, OPEN_W, l.openY + 6, V_BRIGHT);
}

void vaultRadiosDrawTabs(const char* const* labels, int active) {
  const RadiosLayout l = radiosLayout();
  tft.fillRect(0, l.tabY - 2, tft.width(), l.tabH + 2, V_BG);
  tft.drawFastHLine(0, l.tabY + l.tabH / 2, tft.width(), V_DIM);
  tft.setTextFont(2);
  tft.setTextSize(1);
  for (int cell = 0; cell <= VAULT_RADIO_TABS; ++cell) {
    const char* label = (cell == 0) ? "<" : labels[cell - 1];
    const bool on = (cell - 1 == active);
    const int tw = tft.textWidth(label);
    const int x = cell * l.tabW + (l.tabW - tw) / 2;
    // Each label interrupts the rule; the active one sits in a box.
    tft.fillRect(x - 5, l.tabY + 3, tw + 10, l.tabH - 8, V_BG);
    if (on) {
      tft.drawRect(x - 5, l.tabY + 3, tw + 10, l.tabH - 8, V_BRIGHT);
    }
    tft.setTextColor(on ? V_BRIGHT : V_MID, V_BG);
    tft.setCursor(x, l.tabY + 6);
    tft.print(label);
  }
}

int vaultRadiosHitRow(int x, int y) {
  const RadiosLayout l = radiosLayout();
  if (x < l.listX || x >= l.listX + l.listW) return -1;
  if (y < l.listY || y >= l.listY + l.rows * l.rowH) return -1;
  return (y - l.listY) / l.rowH;
}

int vaultRadiosHitTab(int x, int y) {
  const RadiosLayout l = radiosLayout();
  if (y < l.tabY - 4) return -1;
  const int cell = x / l.tabW;
  return (cell >= 0 && cell <= VAULT_RADIO_TABS) ? cell : -1;
}

bool vaultRadiosHitOpen(int x, int y) {
  const RadiosLayout l = radiosLayout();
  const bool onButton = x >= l.openX - 8 && x <= l.openX + OPEN_W + 8 &&
                        y >= l.openY - 8 && y <= l.openY + OPEN_H + 8;
  const bool onIcon = x >= l.iconX && x < l.iconX + RADIO_ICON &&
                      y >= l.iconY && y < l.iconY + RADIO_ICON;
  return onButton || onIcon;
}
