#include "Clock.h"

#include <Arduino.h>
#include <sys/time.h>
#include <time.h>

#include "SettingsStore.h"
#include "Touchscreen.h"
#include "VaultTFT.h"
#include "VaultUI.h"
#include "shared.h"
#include "utils.h"

extern VaultTFT tft;
extern unsigned long last_interaction_time;

namespace ClockUI {

namespace {

// Anything before this is the power-up default, not a time someone set.
constexpr time_t kEarliestSetTime = 1700000000;  // November 2023

// Seven-segment digits, drawn from rectangles so the scanline effect applies
// (the library's large fonts bypass it).
constexpr int DIGIT_W = 42;
constexpr int DIGIT_H = 76;
constexpr int SEG_T   = 9;
constexpr int DIGIT_GAP = 7;
constexpr int COLON_W = 14;
constexpr int TIME_W  = 4 * DIGIT_W + 4 * DIGIT_GAP + COLON_W;

// Segments a..g as bits 0..6.
constexpr uint8_t kDigitSegments[10] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
constexpr uint8_t kDashSegments = 0x40;

enum Field { FIELD_NONE = -1, FIELD_HOUR, FIELD_MINUTE, FIELD_MONTH, FIELD_DAY, FIELD_YEAR, FIELD_COUNT };

struct Layout {
  int timeX, timeY;
  int dateY;
  int dayY;
};

Layout layout() {
  Layout l;
  const int top = 34;                            // under the status bar and title
  const int bottom = tft.height() - FeatureUI::FOOTER_H;
  const int blockH = DIGIT_H + 18 + 24 + 12 + 16;  // digits, date, weekday
  l.timeX = (tft.width() - TIME_W) / 2;
  l.timeY = top + (bottom - top - blockH) / 2;
  l.dateY = l.timeY + DIGIT_H + 18;
  l.dayY  = l.dateY + 24 + 12;
  return l;
}

int digitX(const Layout& l, int position) {
  int x = l.timeX + position * (DIGIT_W + DIGIT_GAP);
  if (position >= 2) x += COLON_W + DIGIT_GAP;
  return x;
}

// The bars run the full width and the uprights the full height of their half,
// so lit segments join into solid block digits. They overlap at the corners:
// the cell is cleared and only the lit ones are painted.
void drawSegments(int x, int y, uint8_t segments, uint16_t ink) {
  const int half = (DIGIT_H - 3 * SEG_T) / 2;  // gap between two bars
  const int upper = y;
  const int middle = y + SEG_T + half;
  const int lower = y + DIGIT_H - SEG_T;
  const int right = x + DIGIT_W - SEG_T;
  const int upright = half + 2 * SEG_T;
  tft.fillRect(x, y, DIGIT_W, DIGIT_H, V_BG);
  if (segments & 0x01) tft.fillRect(x, upper, DIGIT_W, SEG_T, ink);      // a: top
  if (segments & 0x02) tft.fillRect(right, upper, SEG_T, upright, ink);  // b: upper right
  if (segments & 0x04) tft.fillRect(right, middle, SEG_T, upright, ink); // c: lower right
  if (segments & 0x08) tft.fillRect(x, lower, DIGIT_W, SEG_T, ink);      // d: bottom
  if (segments & 0x10) tft.fillRect(x, middle, SEG_T, upright, ink);     // e: lower left
  if (segments & 0x20) tft.fillRect(x, upper, SEG_T, upright, ink);      // f: upper left
  if (segments & 0x40) tft.fillRect(x, middle, DIGIT_W, SEG_T, ink);     // g: middle
}

void drawColon(const Layout& l, uint16_t ink) {
  const int x = digitX(l, 1) + DIGIT_W + DIGIT_GAP + (COLON_W - SEG_T) / 2;
  tft.fillRect(x, l.timeY + DIGIT_H / 3 - SEG_T / 2, SEG_T, SEG_T, ink);
  tft.fillRect(x, l.timeY + 2 * DIGIT_H / 3 - SEG_T / 2, SEG_T, SEG_T, ink);
}

void centredLine(const char* text, int y, uint8_t size, uint16_t ink) {
  tft.setTextFont(1);
  tft.setTextSize(size);
  tft.fillRect(0, y, tft.width(), 8 * size, V_BG);
  tft.setTextColor(ink, V_BG);
  tft.setCursor((tft.width() - tft.textWidth(text)) / 2, y);
  tft.print(text);
  tft.setTextSize(1);
}

bool readClock(struct tm& out) {
  const time_t now = time(nullptr);
  gmtime_r(&now, &out);
  return now >= kEarliestSetTime;
}

int daysInMonth(int year, int month) {  // month 1..12
  static const uint8_t kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
  return (month == 2 && leap) ? 29 : kDays[month - 1];
}

// Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm).
long daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const long era = (y >= 0 ? y : y - 399) / 400;
  const long yoe = y - era * 400;
  const long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

void writeClock(const struct tm& t) {
  const long days = daysFromCivil(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
  struct timeval tv = {};
  tv.tv_sec = (time_t)days * 86400 + t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
  settimeofday(&tv, nullptr);
}

// What is on screen, so a refresh repaints only what changed.
struct Shown {
  int8_t digits[4] = {-2, -2, -2, -2};  // -1 is a dash
  int8_t field = -2;
  int yday = -2;
  int8_t pm = -2;  // 0 AM, 1 PM, -1 hidden
  bool colon = false;
};

void drawTime(const Layout& l, Shown& shown, const struct tm& t, bool valid, int field) {
  int hour = t.tm_hour;
  int8_t pm = -1;
  if (settings().clock12h) {
    pm = hour >= 12;
    hour %= 12;
    if (hour == 0) hour = 12;
  }
  int8_t digits[4] = {(int8_t)(hour / 10), (int8_t)(hour % 10),
                      (int8_t)(t.tm_min / 10), (int8_t)(t.tm_min % 10)};
  if (!valid) {
    digits[0] = digits[1] = digits[2] = digits[3] = -1;
    pm = -1;
  }

  const bool fieldChanged = (field != shown.field);
  for (int i = 0; i < 4; ++i) {
    if (digits[i] == shown.digits[i] && !fieldChanged) continue;
    // While setting, the pair being changed is bright and the other is mid.
    const bool active = (field == FIELD_NONE) || (field == (i < 2 ? FIELD_HOUR : FIELD_MINUTE));
    uint8_t segments = digits[i] < 0 ? kDashSegments : kDigitSegments[digits[i]];
    // A 12 hour clock has no leading zero.
    if (i == 0 && settings().clock12h && digits[0] == 0) segments = 0;
    drawSegments(digitX(l, i), l.timeY, segments, active ? V_BRIGHT : V_MID);
    shown.digits[i] = digits[i];
  }
  if (!shown.colon || fieldChanged) {
    drawColon(l, field == FIELD_NONE ? V_BRIGHT : V_MID);
    shown.colon = true;
  }

  if (pm != shown.pm) {
    const int x = l.timeX + TIME_W - 24;
    const int y = l.timeY - 20;
    tft.fillRect(x, y, 24, 16, V_BG);
    if (pm >= 0) {
      tft.setTextFont(1);
      tft.setTextSize(2);
      tft.setTextColor(V_MID, V_BG);
      tft.setCursor(x, y);
      tft.print(pm ? "PM" : "AM");
      tft.setTextSize(1);
    }
    shown.pm = pm;
  }
}

void drawDate(const Layout& l, Shown& shown, const struct tm& t, bool valid, int field) {
  if (t.tm_yday == shown.yday && field == shown.field) return;
  static const char* const kDays[7] = {"SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY",
                                       "THURSDAY", "FRIDAY", "SATURDAY"};
  if (!valid) {
    centredLine("--.--.--", l.dateY, 3, V_MID);
    centredLine("TIME NOT SET", l.dayY, 2, V_WARN);
    shown.yday = t.tm_yday;
    return;
  }

  // MM.DD.YY, one part at a time so the part being set can be bright.
  char parts[3][3];
  snprintf(parts[0], 3, "%02d", t.tm_mon + 1);
  snprintf(parts[1], 3, "%02d", t.tm_mday);
  snprintf(parts[2], 3, "%02d", (t.tm_year + 1900) % 100);
  const int charW = 6 * 3;
  int x = (tft.width() - 8 * charW) / 2;
  tft.fillRect(0, l.dateY, tft.width(), 24, V_BG);
  tft.setTextFont(1);
  tft.setTextSize(3);
  for (int i = 0; i < 3; ++i) {
    const bool active = (field == FIELD_MONTH + i);
    tft.setTextColor((field == FIELD_NONE || active) ? V_BRIGHT : V_MID, V_BG);
    tft.setCursor(x, l.dateY);
    tft.print(parts[i]);
    x += 2 * charW;
    if (i < 2) {
      tft.setTextColor(V_MID, V_BG);
      tft.setCursor(x, l.dateY);
      tft.print('.');
      x += charW;
    }
  }
  tft.setTextSize(1);
  centredLine(kDays[t.tm_wday % 7], l.dayY, 2, V_MID);
  shown.yday = t.tm_yday;
}

void adjust(struct tm& t, int field, int delta) {
  int year  = t.tm_year + 1900;
  int month = t.tm_mon + 1;
  switch (field) {
    case FIELD_HOUR:   t.tm_hour = (t.tm_hour + delta + 24) % 24; break;
    case FIELD_MINUTE: t.tm_min  = (t.tm_min + delta + 60) % 60;  break;
    case FIELD_MONTH:  month = (month - 1 + delta + 12) % 12 + 1; break;
    case FIELD_DAY: {
      const int n = daysInMonth(year, month);
      t.tm_mday = (t.tm_mday - 1 + delta + n) % n + 1;
      break;
    }
    case FIELD_YEAR:   year = constrain(year + delta, 2024, 2099); break;
  }
  t.tm_mon  = month - 1;
  t.tm_year = year - 1900;
  t.tm_mday = min(t.tm_mday, daysInMonth(year, month));
  // Weekday and day of year follow from the date.
  const long days = daysFromCivil(year, month, t.tm_mday);
  t.tm_wday = (int)(((days % 7) + 11) % 7);  // 1970-01-01 was a Thursday
  t.tm_yday = (int)(days - daysFromCivil(year, 1, 1));
}

void waitRelease() {
  const uint32_t start = millis();
  while (isTouchDownDismiss() && millis() - start < 800) delay(10);
}

}  // namespace

bool timeIsSet() { return time(nullptr) >= kEarliestSetTime; }

void run() {
  feature_active = true;
  feature_exit_requested = false;

  const Layout l = layout();
  Shown shown;
  int field = FIELD_NONE;
  struct tm edit = {};

  FeatureUI::Button viewBtns[2];
  FeatureUI::Button setBtns[4];
  using FeatureUI::ButtonStyle;

  auto drawChrome = [&]() {
    tft.fillScreen(V_BG);
    drawStatusBar(currentBatteryVoltage, true);
    vaultDrawHeader(field == FIELD_NONE ? "CLOCK" : "SET CLOCK");
    FeatureUI::drawFooterBg();
    if (field == FIELD_NONE) {
      FeatureUI::layoutFooter2(viewBtns, "Back", ButtonStyle::Secondary, "Set", ButtonStyle::Primary);
      for (auto& b : viewBtns) FeatureUI::drawButton(b);
    } else {
      FeatureUI::layoutFooter4(setBtns, "-", ButtonStyle::Secondary, "+", ButtonStyle::Secondary,
                               "Next", ButtonStyle::Secondary, "Done", ButtonStyle::Primary);
      for (auto& b : setBtns) FeatureUI::drawButton(b);
    }
    shown = Shown();
  };

  auto beginSet = [&]() {
    if (!readClock(edit)) {
      // Nothing set yet: start from a recent date instead of 1970.
      edit = {};
      edit.tm_year = 2026 - 1900;
      edit.tm_mon  = 0;
      edit.tm_mday = 1;
      edit.tm_hour = 12;
      adjust(edit, FIELD_HOUR, 0);
    }
    edit.tm_sec = 0;
    field = FIELD_HOUR;
    drawChrome();
  };

  auto endSet = [&]() {
    writeClock(edit);
    field = FIELD_NONE;
    drawChrome();
  };

  drawChrome();
  waitRelease();

  uint32_t lastTick = 0;
  uint32_t lastRepeat = 0;
  bool exitNow = false;

  while (!exitNow && !feature_exit_requested) {
    // Paint.
    if (field == FIELD_NONE) {
      if (millis() - lastTick >= 250 || shown.field != field) {
        lastTick = millis();
        struct tm now;
        const bool valid = readClock(now);
        drawTime(l, shown, now, valid, field);
        drawDate(l, shown, now, valid, field);
        shown.field = field;
        updateStatusBar();
      }
    } else {
      drawTime(l, shown, edit, true, field);
      drawDate(l, shown, edit, true, field);
      shown.field = field;
    }

    // Buttons. View: SELECT or LEFT leaves, RIGHT sets. Set: UP and DOWN
    // change the field, LEFT and RIGHT move between fields, SELECT is done.
    int step = 0;
    int move = 0;
    bool done = false;
    if (millis() - lastRepeat > 160) {
      if (field == FIELD_NONE) {
        if (isButtonPressed(BTN_SELECT) || isButtonPressed(BTN_LEFT)) exitNow = true;
        else if (isButtonPressed(BTN_RIGHT)) { beginSet(); waitButtonRelease(); lastRepeat = millis(); }
      } else {
        if (isButtonPressed(BTN_UP)) step = 1;
        else if (isButtonPressed(BTN_DOWN)) step = -1;
        else if (isButtonPressed(BTN_LEFT)) move = -1;
        else if (isButtonPressed(BTN_RIGHT)) move = 1;
        else if (isButtonPressed(BTN_SELECT)) done = true;
      }
    }

    // Touch.
    int tx, ty;
    if (!exitNow && readTouchXY(tx, ty)) {
      last_interaction_time = millis();
      if (field == FIELD_NONE) {
        const int hit = FeatureUI::hit(viewBtns, 2, tx, ty);
        if (hit == 0) {
          exitNow = true;
        } else if (hit == 1 || (ty >= l.timeY && ty < l.timeY + DIGIT_H)) {
          beginSet();
          waitRelease();
        }
      } else if (millis() - lastRepeat > 160) {
        const int hit = FeatureUI::hit(setBtns, 4, tx, ty);
        if (hit == 0) step = -1;       // holding the button repeats
        else if (hit == 1) step = 1;
        else if (hit == 2) { move = 1; waitRelease(); }
        else if (hit == 3) { done = true; waitRelease(); }
        else if (ty >= l.timeY && ty < l.timeY + DIGIT_H) {
          field = (tx < tft.width() / 2) ? FIELD_HOUR : FIELD_MINUTE;
          waitRelease();
        } else if (ty >= l.dateY - 6 && ty < l.dateY + 30) {
          const int third = (tx - (tft.width() - 144) / 2) / 54;
          field = FIELD_MONTH + constrain(third, 0, 2);
          waitRelease();
        }
      }
    }

    if (step) {
      adjust(edit, field, step);
      lastRepeat = millis();
    }
    if (move) {
      field = (field + move + FIELD_COUNT) % FIELD_COUNT;
      lastRepeat = millis();
    }
    if (done) {
      endSet();
      lastRepeat = millis();
      while (isButtonPressed(BTN_SELECT)) delay(10);
    }

    delay(15);
  }

  waitRelease();
  while (isButtonPressed(BTN_SELECT) || isButtonPressed(BTN_LEFT)) delay(10);
  feature_active = false;
  feature_exit_requested = false;
}

}  // namespace ClockUI
