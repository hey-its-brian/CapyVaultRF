#include <Arduino.h>
#include <PCF8574.h>
#include <TFT_eSPI.h>
#include <Wire.h>
#include "SettingsStore.h"
#include "Touchscreen.h"
#include "VaultTFT.h"
#include "VaultUI.h"
#include "config.h"
#include "ducky.h"
#include "icon.h"
#include "VaultGearArt.h"
#include "Clock.h"
#include "ir.h"
#include "gps.h"
#include "rfid.h"
#include "shared.h"
#include "utils.h"

#if !BOARD_HAS_ESP32S3
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"
#endif

VaultTFT tft;

PCF8574 pcf(PCF8574_I2C_ADDR);

void setBrightness(uint8_t value) {
  ledcWrite(PWM_CHANNEL, value);
}

bool feature_exit_requested = false;

const int NUM_MENU_ITEMS = 8;
const char *menu_items[NUM_MENU_ITEMS] = {
    "WiFi",
    "2.4GHz",
    "More",
    "Settings",
    "Bluetooth",
    "SubGHz",
    "Tools",
    "About"};

const unsigned char *bitmap_icons[NUM_MENU_ITEMS] = {
    bitmap_icon_wifi,
    bitmap_icon_jammer,
    bitmap_icon_dialog,
    bitmap_icon_setting,
    bitmap_icon_spoofer,
    bitmap_icon_analyzer,
    bitmap_icon_stat,
    bitmap_icon_question};

// current_menu_index is the category whose menu is open. The numbers are the
// positions in menu_items, which the feature code tests directly.
constexpr int MENU_WIFI      = 0;
constexpr int MENU_NRF       = 1;
constexpr int MENU_OTHER     = 2;
constexpr int MENU_SETTINGS  = 3;
constexpr int MENU_BLUETOOTH = 4;
constexpr int MENU_SUBGHZ    = 5;
constexpr int MENU_TOOLS     = 6;
constexpr int MENU_ABOUT     = 7;

int current_menu_index = 0;
bool is_main_menu = false;

// Home screen tabs. Radios opens one screen for the four radio categories.
enum HomeTab {
    HOME_RADIOS = 0,
    HOME_MORE,
    HOME_TOOLS,
    HOME_CLOCK,
    HOME_SETTINGS,
    HOME_ABOUT
};
const char* const home_tab_labels[VAULT_HOME_TABS] = {
    "RADIOS", "MORE", "TOOLS", "CLOCK", "SETTINGS", "ABOUT"};
int home_tab_index = HOME_RADIOS;

static inline bool isRadioCategory(int category) {
    return category == MENU_WIFI || category == MENU_BLUETOOTH ||
           category == MENU_NRF || category == MENU_SUBGHZ;
}
static void radiosDrawAll();
static bool radios_launching = false;

// The Wi-Fi and Bluetooth launchers still number their features in two pages,
// from the menus they came from: the page, then the position on it.
static constexpr int WIFI_PAGE0_FEATURES = 8;
static constexpr int WIFI_PAGE1_FEATURES = 3;
static int wifi_submenu_page = 0;

static constexpr int BT_PAGE0_FEATURES = 8;
static constexpr int BT_PAGE1_FEATURES = 1;
static int bluetooth_submenu_page = 0;

// The SD firmware updater is hidden until there is a VaultRF image and update
// path for it (see TODO.md). Set VAULT_FW_UPDATE_MENU to 1 to bring it back.
#ifndef VAULT_FW_UPDATE_MENU
#define VAULT_FW_UPDATE_MENU 0
#endif

const int tools_NUM_SUBMENU_ITEMS = 4 + VAULT_FW_UPDATE_MENU;
const char *tools_submenu_items[tools_NUM_SUBMENU_ITEMS] = {
    "Serial Monitor",
#if VAULT_FW_UPDATE_MENU
    "Update Firmware",
#endif
    "Touch Calibrate",
    "SD File Manager",
    "Back to Main Menu"};

static constexpr uint8_t OTHER_LAYER_HOME = 0;
static constexpr uint8_t OTHER_LAYER_IR   = 1;
static constexpr uint8_t OTHER_LAYER_RFID = 2;
static constexpr uint8_t OTHER_LAYER_GPS  = 3;

const int other_NUM_SUBMENU_ITEMS = 4;
static constexpr int OTHER_GRID_COLS = 2;
const char *other_submenu_items[other_NUM_SUBMENU_ITEMS] = {
    "IR Remote",
    "RFID/NFC",
    "GPS",
    "Main Menu"};

const int rfid_NUM_SUBMENU_ITEMS = 9;
const char *rfid_submenu_items[rfid_NUM_SUBMENU_ITEMS] = {
    "Card Reader",
    "Card Clone",
    "Erase",
    "Dump",
    "Decode Access",
    "Jam Reader",
    "Tag Disrupt",
    "Disrupt Emulate",
    "Back to Main Menu"};

const int gps_NUM_SUBMENU_ITEMS = 3;
const char *gps_submenu_items[gps_NUM_SUBMENU_ITEMS] = {
    "Wardriver",
    "Satellite Scanner",
    "Back to Main Menu"};

const int ir_NUM_SUBMENU_ITEMS = 4;
const char *ir_submenu_items[ir_NUM_SUBMENU_ITEMS] = {
    "Record",
    "Saved Profile",
    "Universal Controller",
    "Back to Main Menu"};

const int about_NUM_SUBMENU_ITEMS = 1;
const char *about_submenu_items[about_NUM_SUBMENU_ITEMS] = {
    "Back to Main Menu"};

const int setting_NUM_SUBMENU_ITEMS = 1;
const char *setting_submenu_items[setting_NUM_SUBMENU_ITEMS] = {
    "Back to Main Menu"};

int current_submenu_index = 0;
bool in_sub_menu = false;
int last_submenu_index = -1;
bool submenu_initialized = false;
uint8_t other_layer = OTHER_LAYER_HOME;
int last_other_menu_index = -1;
bool other_menu_grid_initialized = false;

const char **active_submenu_items = nullptr;
int active_submenu_size = 0;

const unsigned char *tools_submenu_icons[tools_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_bash,
#if VAULT_FW_UPDATE_MENU
    bitmap_icon_follow,
#endif
    bitmap_icon_undo,
    bitmap_icon_sdcard,
    bitmap_icon_go_back
};

const unsigned char *other_submenu_icons[other_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_led,
    bitmap_icon_rfid_chip,
    bitmap_icon_satellite,
    bitmap_icon_go_back
};

const unsigned char *rfid_submenu_icons[rfid_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_magnifying_glass,
    bitmap_icon_follow,
    bitmap_icon_recycle,
    bitmap_icon_dot_matrix,
    bitmap_icon_key,
    vault_art_gear16,
    bitmap_icon_flash,
    bitmap_icon_devil,
    bitmap_icon_go_back
};

const unsigned char *gps_submenu_icons[gps_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_satellite,
    bitmap_icon_satellite_dish,
    bitmap_icon_go_back
};

const unsigned char *ir_submenu_icons[ir_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_led,
    bitmap_icon_list,
    bitmap_icon_remote_control,
    bitmap_icon_go_back
};

const unsigned char *about_submenu_icons[about_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_go_back
};

const unsigned char *setting_submenu_icons[setting_NUM_SUBMENU_ITEMS] = {
    bitmap_icon_go_back
};

const unsigned char **active_submenu_icons = nullptr;

void updateActiveSubmenu() {
    switch (current_menu_index) {
        case 2:
            if (other_layer == OTHER_LAYER_HOME) {
                active_submenu_items = other_submenu_items;
                active_submenu_size = other_NUM_SUBMENU_ITEMS;
                active_submenu_icons = other_submenu_icons;
            } else if (other_layer == OTHER_LAYER_IR) {
                active_submenu_items = ir_submenu_items;
                active_submenu_size = ir_NUM_SUBMENU_ITEMS;
                active_submenu_icons = ir_submenu_icons;
            } else if (other_layer == OTHER_LAYER_RFID) {
                active_submenu_items = rfid_submenu_items;
                active_submenu_size = rfid_NUM_SUBMENU_ITEMS;
                active_submenu_icons = rfid_submenu_icons;
            } else if (other_layer == OTHER_LAYER_GPS) {
                active_submenu_items = gps_submenu_items;
                active_submenu_size = gps_NUM_SUBMENU_ITEMS;
                active_submenu_icons = gps_submenu_icons;
            } else {
                active_submenu_items = other_submenu_items;
                active_submenu_size = other_NUM_SUBMENU_ITEMS;
                active_submenu_icons = other_submenu_icons;
            }
            break;
        case 3:
            active_submenu_items = nullptr;
            active_submenu_size = 0;
            active_submenu_icons = nullptr;
            break;
        case 6:
            active_submenu_items = tools_submenu_items;
            active_submenu_size = tools_NUM_SUBMENU_ITEMS;
            active_submenu_icons = tools_submenu_icons;
            break;
        case 7:
            active_submenu_items = nullptr;
            active_submenu_size = 0;
            active_submenu_icons = nullptr;
            break;

        default:
            active_submenu_items = nullptr;
            active_submenu_size = 0;
            active_submenu_icons = nullptr;
            break;
    }
}

static bool touchButtonInputEnabled = false;
static bool touchButtonCueDrawn = false;
static bool s_touchNavLabelsConfigured = false;
static bool s_touchNavHeld[5] = {false, false, false, false, false};
#if HAS_PCF8574_BUTTONS
static bool s_pcfButtonLastState[8] = {true, true, true, true, true, true, true, true};
#endif
#if HAS_GPIO_BUTTONS
static bool s_gpioButtonWasDown[8] = {false, false, false, false, false, false, false, false};

/** GPIO wired to a BTN_* id, or -1. Buttons connect their GPIO to GND. */
static int gpioForButton(int buttonPin) {
  switch (buttonPin) {
    case BTN_UP:     return BTN_GPIO_UP;
    case BTN_DOWN:   return BTN_GPIO_DOWN;
    case BTN_LEFT:   return BTN_GPIO_LEFT;
    case BTN_RIGHT:  return BTN_GPIO_RIGHT;
    case BTN_SELECT: return BTN_GPIO_SELECT;
    default:         return -1;
  }
}

static void initGpioButtons() {
  static const int ids[5] = {BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_SELECT};
  for (int i = 0; i < 5; ++i) {
    pinMode(gpioForButton(ids[i]), INPUT_PULLUP);
  }
}

static bool isGpioButtonDown(int buttonPin) {
  const int gpio = gpioForButton(buttonPin);
  return gpio >= 0 && digitalRead(gpio) == LOW;
}
#endif
static FeatureUI::Button s_touchNavBtns[5];
static const char* s_touchNavLabels[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
static constexpr int16_t TOUCH_NAV_BAR_H = (FeatureUI::FOOTER_H * 4) / 5;  // 20% shorter than footer

static int touchNavPinForIndex(int idx) {
  switch (idx) {
    case 0: return BTN_LEFT;
    case 1: return BTN_DOWN;
    case 2: return BTN_SELECT;
    case 3: return BTN_UP;
    case 4: return BTN_RIGHT;
    default: return -1;
  }
}

void setTouchButtonInputEnabled(bool enabled) {
  if (touchButtonInputEnabled != enabled) {
    touchButtonCueDrawn = false;
    if (!enabled) {
      for (int i = 0; i < 5; ++i) {
        s_touchNavLabels[i] = nullptr;
      }
      s_touchNavLabelsConfigured = false;
      for (int i = 0; i < 5; ++i) {
        s_touchNavHeld[i] = false;
      }
    }
  }
  touchButtonInputEnabled = enabled;
#if TOUCH_BUTTON_CUE_ENABLED
  if (enabled && feature_active) {
    drawTouchNavBar();
    touchButtonCueDrawn = true;
  }
#endif
}

bool featureHasTouchNavBar() {
#if TOUCH_BUTTON_CUE_ENABLED
  return touchButtonInputEnabled && feature_active;
#else
  return false;
#endif
}

void setTouchNavLabels(const char* left, const char* down, const char* center,
                       const char* up, const char* right) {
  s_touchNavLabels[0] = left;
  s_touchNavLabels[1] = down;
  s_touchNavLabels[2] = center;
  s_touchNavLabels[3] = up;
  s_touchNavLabels[4] = right;
  s_touchNavLabelsConfigured = true;
  invalidateTouchButtonCue();
}

void invalidateTouchButtonCue() {
  touchButtonCueDrawn = false;
}

void resetTouchNavHeldState() {
  for (int i = 0; i < 5; ++i) {
    s_touchNavHeld[i] = false;
  }
}

void redrawTouchButtonBar() {
  invalidateTouchButtonCue();
  drawTouchButtonCue();
}

static void layoutTouchNavBtns() {
  const int barY = tft.height() - TOUCH_NAV_BAR_H;
  const int barH = TOUCH_NAV_BAR_H;
  const int totalW = tft.width();
  const int cellW = totalW / 5;

  for (int i = 0; i < 5; ++i) {
    const int x = i * cellW;
    const int w = (i == 4) ? (totalW - x) : cellW;
    s_touchNavBtns[i] = {
      (int16_t)x, (int16_t)barY, (int16_t)w, (int16_t)barH,
      nullptr, FeatureUI::ButtonStyle::Secondary, false};
  }
}

static String fitTouchNavLabel(const char* label, int maxWidth) {
  if (!label || !label[0]) {
    return String();
  }
  String out = label;
  if (tft.textWidth(out) <= maxWidth) {
    return out;
  }
  while (out.length() > 1 && tft.textWidth(out + "...") > maxWidth) {
    out.remove(out.length() - 1);
  }
  return out + "...";
}

static void drawTouchNavBar() {
  static const unsigned char* kIcons[5] = {
    bitmap_icon_LEFT,
    bitmap_icon_DOWN,
    bitmap_icon_go_back,
    bitmap_icon_UP,
    bitmap_icon_RIGHT,
  };
  constexpr int kIconSize = 16;

  const int barY = tft.height() - TOUCH_NAV_BAR_H;
  const int barH = TOUCH_NAV_BAR_H;
  const int barW = tft.width();

  layoutTouchNavBtns();

  // Vault: square outline per slot, bright labels and icons.
  const bool vault = vaultActive();
  const uint16_t barBg    = vault ? V_BG     : UI_FG;
  const uint16_t lineCol  = vault ? V_DIM    : UI_LINE;
  const uint16_t textCol  = vault ? V_BRIGHT : UI_TEXT;
  const uint16_t backCol  = vault ? V_BRIGHT : UI_ICON;
  const uint16_t idleCol  = vault ? V_DIM    : LIGHT_GRAY;

  tft.fillRect(0, barY, barW, barH, barBg);
  tft.drawFastHLine(0, barY, barW, lineCol);

  for (int i = 0; i < 5; ++i) {
    const auto& b = s_touchNavBtns[i];
    if (vault) {
      tft.drawRect(b.x, b.y, b.w, b.h, lineCol);
    } else if (i > 0) {
      tft.drawFastVLine(b.x, barY + 3, barH - 6, lineCol);
    }

    if (s_touchNavLabels[i] && s_touchNavLabels[i][0]) {
      tft.setTextDatum(MC_DATUM);
      const uint16_t txtColor = (i == 2) ? backCol : textCol;
      tft.setTextColor(txtColor, barBg);
      const String fit = fitTouchNavLabel(s_touchNavLabels[i], b.w - 8);
      tft.drawString(fit, b.x + b.w / 2, b.y + b.h / 2, 1);
    } else {
      const int ix = b.x + (b.w - kIconSize) / 2;
      const int iy = b.y + (b.h - kIconSize) / 2;
      const bool inactiveSlot = s_touchNavLabelsConfigured && !s_touchNavLabels[i];
      const unsigned char* icon = inactiveSlot ? bitmap_icon_dots : kIcons[i];
      const uint16_t iconColor = inactiveSlot ? idleCol : ((i == 2) ? backCol : textCol);
      tft.drawBitmap(ix, iy, icon, kIconSize, kIconSize, iconColor);
    }
  }

  tft.setTextDatum(TL_DATUM);
  tft.setTextFont(1);
  tft.setTextSize(1);
  tft.setTextColor(UI_TEXT, FEATURE_BG);
}

void maintainTouchNavBar() {
#if TOUCH_BUTTON_CUE_ENABLED
  if (!touchButtonInputEnabled || !feature_active || touchButtonCueDrawn) {
    return;
  }
  drawTouchNavBar();
  touchButtonCueDrawn = true;
#endif
}

void featureClearContent(uint16_t color) {
  const int bottom = touchNavContentBottomY();
  if (bottom > 0) {
    tft.fillRect(0, 0, tft.width(), bottom, color);
  } else {
    tft.fillScreen(color);
  }
}

int16_t touchNavReservedHeight() {
#if TOUCH_BUTTON_CUE_ENABLED
  if (touchButtonInputEnabled && feature_active) {
    return TOUCH_NAV_BAR_H;
  }
#endif
  return 0;
}

int16_t touchNavContentBottomY() {
  return (int16_t)(tft.height() - touchNavReservedHeight());
}

void drawTouchButtonCue() {
#if TOUCH_BUTTON_CUE_ENABLED
  if (!touchButtonInputEnabled || !feature_active) {
    return;
  }
  drawTouchNavBar();
  touchButtonCueDrawn = true;
#endif
}

static int touchNavIndexForPin(int buttonPin) {
  for (int i = 0; i < 5; ++i) {
    if (touchNavPinForIndex(i) == buttonPin) {
      return i;
    }
  }
  return -1;
}

static bool isTouchNavSlotDown(int idx) {
  if (idx < 0 || !feature_active || !touchButtonInputEnabled) {
    return false;
  }

  int x = 0;
  int y = 0;
  if (!readTouchXYDismiss(x, y)) {
    return false;
  }

  layoutTouchNavBtns();

  const int stripTop = tft.height() - TOUCH_NAV_BAR_H;
  if (y < stripTop) {
    return false;
  }

  return FeatureUI::hit(s_touchNavBtns, 5, x, y) == idx;
}

bool isPhysicalButtonPressed(int buttonPin) {
#if HAS_PCF8574_BUTTONS
  if (getPcf8574Address() != 0) {
    return !pcf.digitalRead(buttonPin);
  }
#endif
#if HAS_GPIO_BUTTONS
  return isGpioButtonDown(buttonPin);
#endif
  return false;
}

bool isTouchNavButtonPressed(int buttonPin) {
  const int idx = touchNavIndexForPin(buttonPin);
  if (idx < 0) {
    return false;
  }
  return isTouchNavSlotDown(idx);
}

bool isButtonPressed(int buttonPin) {
  if (isPhysicalButtonPressed(buttonPin)) {
    return true;
  }
  return isTouchNavButtonPressed(buttonPin);
}

bool isTouchNavButtonPressedEdge(int buttonPin) {
  if (!feature_active || !touchButtonInputEnabled) {
    return false;
  }

  const int navIdx = touchNavIndexForPin(buttonPin);
  if (navIdx < 0) {
    return false;
  }

  const bool down = isTouchNavSlotDown(navIdx);
  const bool edge = down && !s_touchNavHeld[navIdx];
  s_touchNavHeld[navIdx] = down;
  return edge;
}

bool isButtonPressedEdge(int buttonPin) {
#if HAS_PCF8574_BUTTONS
  if (getPcf8574Address() != 0) {
    const int idx = buttonPin % 8;
    const bool cur = pcf.digitalRead(buttonPin);
    const bool edge = !cur && s_pcfButtonLastState[idx];
    s_pcfButtonLastState[idx] = cur;
    if (edge) {
      return true;
    }
  }
#endif
#if HAS_GPIO_BUTTONS
  {
    const int idx = buttonPin % 8;
    const bool down = isGpioButtonDown(buttonPin);
    const bool edge = down && !s_gpioButtonWasDown[idx];
    s_gpioButtonWasDown[idx] = down;
    if (edge) {
      return true;
    }
  }
#endif

  return isTouchNavButtonPressedEdge(buttonPin);
}

bool featureExitButtonPressed() {
  return isPhysicalButtonPressed(BTN_SELECT) || isTouchNavButtonPressed(BTN_SELECT);
}

static void showFeatureUnavailable(const char* featureName, const char* requirement) {
  feature_active = false;
  feature_exit_requested = false;
  showNotification(featureName, requirement);
  delay(250);
}

static void runBleDuckyFeature() {
#if FEATURE_BLE_DUCKY
  current_submenu_index = 5;
  in_sub_menu = true;
  feature_active = true;
  feature_exit_requested = false;
  Ducky::enter();
  while (current_submenu_index == 5 && !feature_exit_requested) {
      current_submenu_index = 5;
      in_sub_menu = true;
      Ducky::loop();
  }

  Ducky::exit();
  if (feature_exit_requested) {
      in_sub_menu = true;
      is_main_menu = false;
      submenu_initialized = false;
      feature_active = false;
      feature_exit_requested = false;
      displaySubmenu();
      delay(200);
  }
#else
  showFeatureUnavailable("BLE Rubber Ducky", "This feature requires ESP32-S3.");
#endif
}

float currentBatteryVoltage = readBatteryVoltage();
unsigned long last_interaction_time = 0;

int last_menu_index = -1;
bool menu_initialized = false;

const int COLUMN_WIDTH = 120;
const int X_OFFSET_LEFT = 10;
const int X_OFFSET_RIGHT = X_OFFSET_LEFT + COLUMN_WIDTH;
const int Y_START = 30;
const int Y_SPACING = 75;

void displayOtherMenuGrid();

// Last submenu item ("Back to Main Menu") is pinned to the bottom of the screen.
static int submenuItemY(int index) {
    if (active_submenu_size > 0 && index == active_submenu_size - 1) {
        return tft.height() - 30;
    }
    return 30 + index * 30;
}

void displaySubmenu() {
    setTouchButtonInputEnabled(false);

    if (isRadioCategory(current_menu_index)) {
        // A feature repaints its menu as it exits; the Radios screen does
        // that itself once the launcher has returned.
        if (!radios_launching) {
            radiosDrawAll();
        }
        return;
    }

    if (current_menu_index == 2 && other_layer == OTHER_LAYER_HOME) {
        displayOtherMenuGrid();
        return;
    }

    menu_initialized = false;
    last_menu_index = -1;

    tft.setTextFont(2);
    tft.setTextSize(1);

    const bool fullRedraw = !submenu_initialized;
    if (fullRedraw) {
        tft.fillScreen(vaultActive() ? V_BG : UI_BG);

        for (int i = 0; i < active_submenu_size; i++) {
            const int yPos = submenuItemY(i);
            const bool isBack = (i == active_submenu_size - 1);

            if (vaultActive()) {
                vaultDrawListRow(yPos, active_submenu_icons[i], active_submenu_items[i], false);
                continue;
            }

            tft.setTextColor(UI_TEXT, UI_BG);
            tft.drawBitmap(10, yPos, active_submenu_icons[i], 16, 16, UI_TEXT);
            tft.setCursor(30, yPos);
            if (!isBack) {
                tft.print("| ");
            }
            tft.print(active_submenu_items[i]);
        }

        submenu_initialized = true;
        last_submenu_index = -1;
    }

    if (last_submenu_index != current_submenu_index) {
        if (last_submenu_index >= 0) {
            const int prev_yPos = submenuItemY(last_submenu_index);
            const bool prevBack = (last_submenu_index == active_submenu_size - 1);

            if (vaultActive()) {
                vaultDrawListRow(prev_yPos, active_submenu_icons[last_submenu_index],
                                 active_submenu_items[last_submenu_index], false);
            } else {
                tft.fillRect(0, prev_yPos, tft.width(), 28, UI_BG);
                tft.setTextColor(UI_TEXT, UI_BG);
                tft.drawBitmap(10, prev_yPos, active_submenu_icons[last_submenu_index], 16, 16, UI_TEXT);
                tft.setCursor(30, prev_yPos);
                if (!prevBack) {
                    tft.print("| ");
                }
                tft.print(active_submenu_items[last_submenu_index]);
            }
        }

        const int new_yPos = submenuItemY(current_submenu_index);
        const bool newBack = (current_submenu_index == active_submenu_size - 1);

        if (vaultActive()) {
            vaultDrawListRow(new_yPos, active_submenu_icons[current_submenu_index],
                             active_submenu_items[current_submenu_index], true);
        } else {
            tft.fillRect(0, new_yPos, tft.width(), 28, UI_BG);
            tft.setTextColor(UI_ICON, UI_BG);
            tft.drawBitmap(10, new_yPos, active_submenu_icons[current_submenu_index], 16, 16, UI_ICON);
            tft.setCursor(30, new_yPos);
            if (!newBack) {
                tft.print("| ");
            }
            tft.print(active_submenu_items[current_submenu_index]);
        }

        last_submenu_index = current_submenu_index;
    }

    drawStatusBar(currentBatteryVoltage, true);
    if (fullRedraw) {
        vaultDrawHeader(menu_items[current_menu_index]);
    }
}

void displayOtherMenuGrid() {
    applyThemeToPalette(settings().theme);

    submenu_initialized = false;
    last_submenu_index = -1;
    menu_initialized = false;
    last_menu_index = -1;

    tft.setTextFont(2);

    if (!other_menu_grid_initialized) {
        tft.fillScreen(vaultActive() ? V_BG : UI_BG);

        for (int i = 0; i < other_NUM_SUBMENU_ITEMS; i++) {
            int column = i % OTHER_GRID_COLS;
            int row = i / OTHER_GRID_COLS;
            int x_position = (column == 0) ? X_OFFSET_LEFT : X_OFFSET_RIGHT;
            int y_position = Y_START + row * Y_SPACING;

            if (vaultActive()) {
                vaultDrawTile(x_position, y_position, 100, 60, other_submenu_icons[i],
                              other_submenu_items[i], false);
                continue;
            }

            tft.fillRoundRect(x_position, y_position, 100, 60, 5, UI_FG);
            tft.drawRoundRect(x_position, y_position, 100, 60, 5, UI_LINE);
            tft.drawBitmap(x_position + 42, y_position + 10, other_submenu_icons[i], 16, 16, UI_ICON);

            tft.setTextColor(UI_TEXT, UI_FG);
            int textWidth = tft.textWidth(other_submenu_items[i]);
            int textX = x_position + (100 - textWidth) / 2;
            int textY = y_position + 30;
            tft.setCursor(textX, textY);
            tft.print(other_submenu_items[i]);
        }

        other_menu_grid_initialized = true;
        last_other_menu_index = -1;
    }

    if (last_other_menu_index != current_submenu_index) {
        for (int i = 0; i < other_NUM_SUBMENU_ITEMS; i++) {
            int column = i % OTHER_GRID_COLS;
            int row = i / OTHER_GRID_COLS;
            int x_position = (column == 0) ? X_OFFSET_LEFT : X_OFFSET_RIGHT;
            int y_position = Y_START + row * Y_SPACING;

            if (i == last_other_menu_index) {
                if (vaultActive()) {
                    vaultDrawTile(x_position, y_position, 100, 60,
                                  other_submenu_icons[last_other_menu_index],
                                  other_submenu_items[last_other_menu_index], false);
                    continue;
                }
                tft.fillRoundRect(x_position, y_position, 100, 60, 5, UI_FG);
                tft.drawRoundRect(x_position, y_position, 100, 60, 5, UI_LINE);
                tft.setTextColor(UI_TEXT, UI_FG);
                tft.drawBitmap(x_position + 42, y_position + 10,
                               other_submenu_icons[last_other_menu_index], 16, 16, UI_ICON);
                int textWidth = tft.textWidth(other_submenu_items[last_other_menu_index]);
                int textX = x_position + (100 - textWidth) / 2;
                int textY = y_position + 30;
                tft.setCursor(textX, textY);
                tft.print(other_submenu_items[last_other_menu_index]);
            }
        }

        int column = current_submenu_index % OTHER_GRID_COLS;
        int row = current_submenu_index / OTHER_GRID_COLS;
        int x_position = (column == 0) ? X_OFFSET_LEFT : X_OFFSET_RIGHT;
        int y_position = Y_START + row * Y_SPACING;

        if (vaultActive()) {
            vaultDrawTile(x_position, y_position, 100, 60, other_submenu_icons[current_submenu_index],
                          other_submenu_items[current_submenu_index], true);
        } else {
            tft.fillRoundRect(x_position, y_position, 100, 60, 5, UI_FG);
            tft.drawRoundRect(x_position, y_position, 100, 60, 5, UI_ICON);

            tft.setTextColor(UI_ICON, UI_FG);
            tft.drawBitmap(x_position + 42, y_position + 10, other_submenu_icons[current_submenu_index],
                           16, 16, SELECTED_ICON_COLOR);
            int textWidth = tft.textWidth(other_submenu_items[current_submenu_index]);
            int textX = x_position + (100 - textWidth) / 2;
            int textY = y_position + 30;
            tft.setCursor(textX, textY);
            tft.print(other_submenu_items[current_submenu_index]);
        }

        last_other_menu_index = current_submenu_index;
    }

    drawStatusBar(currentBatteryVoltage, true);
}

/** Main menu "Other" tile (index 2): triple preview icons (LED / satellite / dots). */
static constexpr int MAIN_MENU_OTHER_IDX = 2;
static constexpr int MAIN_MENU_OTHER_ICON_GAP = 4;

static void drawMainMenuOtherTripleIcons(int x_position, int y_position, uint16_t iconColor) {
    const int tripleW = 16 * 3 + MAIN_MENU_OTHER_ICON_GAP * 2;
    int ix = x_position + (100 - tripleW) / 2;
    const int iy = y_position + 10;
    tft.drawBitmap(ix, iy, bitmap_icon_led, 16, 16, iconColor);
    tft.drawBitmap(ix + 16 + MAIN_MENU_OTHER_ICON_GAP, iy, bitmap_icon_satellite, 16, 16, iconColor);
    tft.drawBitmap(ix + 32 + MAIN_MENU_OTHER_ICON_GAP * 2, iy, bitmap_icon_down_dots, 16, 16, iconColor);
}

void displayMenu() {

  setTouchButtonInputEnabled(false);
  applyThemeToPalette(settings().theme);

const uint16_t icon_colors[NUM_MENU_ITEMS] = {
  UI_ICON,
  UI_ICON,
  UI_ICON,
  UI_ICON,
  UI_ICON,
  UI_ICON,
  UI_ICON,
  UI_ICON
};

    submenu_initialized = false;
    last_submenu_index = -1;
    other_menu_grid_initialized = false;
    last_other_menu_index = -1;

    if (vaultActive()) {
        vaultDrawHome(home_tab_index, last_menu_index, !menu_initialized);
        menu_initialized = true;
        last_menu_index = home_tab_index;
        drawStatusBar(currentBatteryVoltage, true);
        return;
    }

    tft.setTextFont(2);

    if (!menu_initialized) {
        tft.fillScreen(UI_BG);

        for (int i = 0; i < NUM_MENU_ITEMS; i++) {
            int column = i / 4;
            int row = i % 4;
            int x_position = (column == 0) ? X_OFFSET_LEFT : X_OFFSET_RIGHT;
            int y_position = Y_START + row * Y_SPACING;

            tft.fillRoundRect(x_position, y_position, 100, 60, 5, UI_FG);
            tft.drawRoundRect(x_position, y_position, 100, 60, 5, UI_LINE);
            if (i == MAIN_MENU_OTHER_IDX) {
                drawMainMenuOtherTripleIcons(x_position, y_position, icon_colors[i]);
            } else {
                tft.drawBitmap(x_position + 42, y_position + 10, bitmap_icons[i], 16, 16, icon_colors[i]);
            }

            tft.setTextColor(UI_TEXT, UI_FG);
            int textWidth = tft.textWidth(menu_items[i]);
            int textX = x_position + (100 - textWidth) / 2;
            int textY = y_position + 30;
            tft.setCursor(textX, textY);
            tft.print(menu_items[i]);
        }
        menu_initialized = true;
        last_menu_index = -1;
    }

    if (last_menu_index != current_menu_index) {
        for (int i = 0; i < NUM_MENU_ITEMS; i++) {
            int column = i / 4;
            int row = i % 4;
            int x_position = (column == 0) ? X_OFFSET_LEFT : X_OFFSET_RIGHT;
            int y_position = Y_START + row * Y_SPACING;

            if (i == last_menu_index) {
                tft.fillRoundRect(x_position, y_position, 100, 60, 5, UI_FG);
                tft.drawRoundRect(x_position, y_position, 100, 60, 5, UI_LINE);
                tft.setTextColor(UI_TEXT, UI_FG);
                if (last_menu_index == MAIN_MENU_OTHER_IDX) {
                    drawMainMenuOtherTripleIcons(x_position, y_position, icon_colors[last_menu_index]);
                } else {
                    tft.drawBitmap(x_position + 42, y_position + 10, bitmap_icons[last_menu_index], 16, 16, icon_colors[last_menu_index]);
                }
                int textWidth = tft.textWidth(menu_items[last_menu_index]);
                int textX = x_position + (100 - textWidth) / 2;
                int textY = y_position + 30;
                tft.setCursor(textX, textY);
                tft.print(menu_items[last_menu_index]);
            }
        }

        int column = current_menu_index / 4;
        int row = current_menu_index % 4;
        int x_position = (column == 0) ? X_OFFSET_LEFT : X_OFFSET_RIGHT;
        int y_position = Y_START + row * Y_SPACING;

        tft.fillRoundRect(x_position, y_position, 100, 60, 5, UI_FG);
        tft.drawRoundRect(x_position, y_position, 100, 60, 5, UI_ICON);

        tft.setTextColor(UI_ICON, UI_FG);
        if (current_menu_index == MAIN_MENU_OTHER_IDX) {
            drawMainMenuOtherTripleIcons(x_position, y_position, SELECTED_ICON_COLOR);
        } else {
            tft.drawBitmap(x_position + 42, y_position + 10, bitmap_icons[current_menu_index], 16, 16, SELECTED_ICON_COLOR);
        }
        int textWidth = tft.textWidth(menu_items[current_menu_index]);
        int textX = x_position + (100 - textWidth) / 2;
        int textY = y_position + 30;
        tft.setCursor(textX, textY);
        tft.print(menu_items[current_menu_index]);

        last_menu_index = current_menu_index;
    }
    drawStatusBar(currentBatteryVoltage, true);
}

// Each launcher runs the feature picked by current_submenu_index (and the
// page, where the radio has two) and returns when that feature exits.
static void launchWifiSelection() {
    last_interaction_time = millis();
    delay(70);

    if (wifi_submenu_page == 0 && current_submenu_index == 0) {
        current_submenu_index = 0;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        PacketMonitor::ptmSetup();
        while (current_submenu_index == 0 && !feature_exit_requested) {
            current_submenu_index = 0;
            in_sub_menu = true;
            PacketMonitor::ptmLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (wifi_submenu_page == 0 && current_submenu_index == 1) {
        current_submenu_index = 1;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        BeaconSpammer::beaconSpamSetup();
        while (current_submenu_index == 1 && !feature_exit_requested) {
            current_submenu_index = 1;
            in_sub_menu = true;
            BeaconSpammer::beaconSpamLoop();
            if (isButtonPressed(BTN_SELECT)) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (wifi_submenu_page == 0 && current_submenu_index == 2) {
        current_submenu_index = 2;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        Deauther::deautherSetup();
        while (current_submenu_index == 2 && !feature_exit_requested) {
            current_submenu_index = 2;
            in_sub_menu = true;
            Deauther::deautherLoop();
            if (isButtonPressed(BTN_SELECT)) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (wifi_submenu_page == 0 && current_submenu_index == 3) {
        current_submenu_index = 3;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        ProbeRequestFlood::probeRequestFloodSetup();
        while (current_submenu_index == 3 && !feature_exit_requested) {
            current_submenu_index = 3;
            in_sub_menu = true;
            ProbeRequestFlood::probeRequestFloodLoop();
            if (isButtonPressed(BTN_SELECT)) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (wifi_submenu_page == 0 && current_submenu_index == 4) {
        current_submenu_index = 4;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        DeauthDetect::deauthdetectSetup();
        while (current_submenu_index == 4 && !feature_exit_requested) {
            current_submenu_index = 4;
            in_sub_menu = true;
            DeauthDetect::deauthdetectLoop();
            if (featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (wifi_submenu_page == 0 && current_submenu_index == 5) {
        current_submenu_index = 5;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        WifiScan::wifiscanSetup();
        while (current_submenu_index == 5 && !feature_exit_requested) {
            current_submenu_index = 5;
            in_sub_menu = true;
            WifiScan::wifiscanLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }
    if (wifi_submenu_page == 0 && current_submenu_index == 6) {
        current_submenu_index = 6;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        CaptivePortal::cportalSetup();
        while (current_submenu_index == 6 && !feature_exit_requested) {
            current_submenu_index = 6;
            in_sub_menu = true;
            CaptivePortal::cportalLoop();
            if (isButtonPressed(BTN_SELECT)) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }
    if (wifi_submenu_page == 0 && current_submenu_index == 7) {
        current_submenu_index = 7;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        HiddenSsidReveal::hiddenSsidSetup();
        while (current_submenu_index == 7 && !feature_exit_requested) {
            current_submenu_index = 7;
            in_sub_menu = true;
            HiddenSsidReveal::hiddenSsidLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }
    if (wifi_submenu_page == 1 && current_submenu_index == 0) {
        current_submenu_index = 0;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        WpsScanner::wpsScannerSetup();
        while (wifi_submenu_page == 1 && current_submenu_index == 0 && !feature_exit_requested) {
            current_submenu_index = 0;
            in_sub_menu = true;
            WpsScanner::wpsScannerLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }
    if (wifi_submenu_page == 1 && current_submenu_index == 1) {
        current_submenu_index = 1;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        ArpScanner::arpScannerSetup();
        while (wifi_submenu_page == 1 && current_submenu_index == 1 && !feature_exit_requested) {
            current_submenu_index = 1;
            in_sub_menu = true;
            ArpScanner::arpScannerLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }
    if (wifi_submenu_page == 1 && current_submenu_index == 2) {
        current_submenu_index = 2;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        KarmaAttack::karmaSetup();
        while (wifi_submenu_page == 1 && current_submenu_index == 2 && !feature_exit_requested) {
            current_submenu_index = 2;
            in_sub_menu = true;
            KarmaAttack::karmaLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }
}

static void launchBluetoothSelection() {
    last_interaction_time = millis();
    delay(70);

    if (bluetooth_submenu_page == 0 && current_submenu_index == 0) {
        current_submenu_index = 0;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        BleJammer::blejamSetup();
        while (bluetooth_submenu_page == 0 && current_submenu_index == 0 && !feature_exit_requested) {
            current_submenu_index = 0;
            in_sub_menu = true;
            BleJammer::blejamLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        BleJammer::exit();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (bluetooth_submenu_page == 0 && current_submenu_index == 1) {
        current_submenu_index = 1;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        BleSpoofer::spooferSetup();
        while (bluetooth_submenu_page == 0 && current_submenu_index == 1 && !feature_exit_requested) {
            current_submenu_index = 1;
            in_sub_menu = true;
            BleSpoofer::spooferLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        BleSpoofer::exit();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (bluetooth_submenu_page == 0 && current_submenu_index == 2) {
        current_submenu_index = 2;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        SourApple::sourappleSetup();
        while (bluetooth_submenu_page == 0 && current_submenu_index == 2 && !feature_exit_requested) {
            current_submenu_index = 2;
            in_sub_menu = true;
            SourApple::sourappleLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        SourApple::exit();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (bluetooth_submenu_page == 0 && current_submenu_index == 3) {
        current_submenu_index = 3;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        AirTagSpoofer::airTagSetup();
        while (bluetooth_submenu_page == 0 && current_submenu_index == 3 && !feature_exit_requested) {
            current_submenu_index = 3;
            in_sub_menu = true;
            AirTagSpoofer::airTagLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        AirTagSpoofer::exit();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (bluetooth_submenu_page == 0 && current_submenu_index == 4) {
        current_submenu_index = 4;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        AirTagSniffer::airTagSnifferSetup();
        while (bluetooth_submenu_page == 0 && current_submenu_index == 4 && !feature_exit_requested) {
            current_submenu_index = 4;
            in_sub_menu = true;
            AirTagSniffer::airTagSnifferLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        AirTagSniffer::exit();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (bluetooth_submenu_page == 0 && current_submenu_index == 5) {
        current_submenu_index = 5;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        BleSniffer::blesnifferSetup();
        while (bluetooth_submenu_page == 0 && current_submenu_index == 5 && !feature_exit_requested) {
            current_submenu_index = 5;
            in_sub_menu = true;
            BleSniffer::blesnifferLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        BleSniffer::exit();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (bluetooth_submenu_page == 0 && current_submenu_index == 6) {
        current_submenu_index = 6;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        BleScan::bleScanSetup();
        while (bluetooth_submenu_page == 0 && current_submenu_index == 6 && !feature_exit_requested) {
            current_submenu_index = 6;
            in_sub_menu = true;
            BleScan::bleScanLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        BleScan::exit();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }
    if (bluetooth_submenu_page == 0 && current_submenu_index == 7) {
        runBleDuckyFeature();
    }

    if (bluetooth_submenu_page == 1 && current_submenu_index == 0) {
        current_submenu_index = 0;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        BleSkimmer::bleSkimmerSetup();
        while (bluetooth_submenu_page == 1 && current_submenu_index == 0 && !feature_exit_requested) {
            current_submenu_index = 0;
            in_sub_menu = true;
            BleSkimmer::bleSkimmerLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        BleSkimmer::exit();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }
}

static void launchNrfSelection() {
    last_interaction_time = millis();
    delay(200);

    if (current_submenu_index == 0) {
        current_submenu_index = 0;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        Scanner::scannerSetup();
        while (current_submenu_index == 0 && !feature_exit_requested) {
            current_submenu_index = 0;
            in_sub_menu = true;
            Scanner::scannerLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        Scanner::exit();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (current_submenu_index == 1) {
        current_submenu_index = 1;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        ProtoKill::prokillSetup();
        while (current_submenu_index == 1 && !feature_exit_requested) {
            current_submenu_index = 1;
            in_sub_menu = true;
            ProtoKill::prokillLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        ProtoKill::exit();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (current_submenu_index == 2) {
        current_submenu_index = 2;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        EsbSniffer::esbSnifferSetup();
        while (current_submenu_index == 2 && !feature_exit_requested) {
            current_submenu_index = 2;
            in_sub_menu = true;
            EsbSniffer::esbSnifferLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        EsbSniffer::exit();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (current_submenu_index == 3) {
        current_submenu_index = 3;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        EsbReplay::esbReplaySetup();
        while (current_submenu_index == 3 && !feature_exit_requested) {
            current_submenu_index = 3;
            in_sub_menu = true;
            EsbReplay::esbReplayLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        EsbReplay::exit();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (current_submenu_index == 4) {
        current_submenu_index = 4;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        MouseJack::mouseJackSetup();
        while (current_submenu_index == 4 && !feature_exit_requested) {
            current_submenu_index = 4;
            in_sub_menu = true;
            MouseJack::mouseJackLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        MouseJack::exit();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (current_submenu_index == 5) {
        current_submenu_index = 5;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        MouseJackInject::mouseJackInjectSetup();
        while (current_submenu_index == 5 && !feature_exit_requested) {
            current_submenu_index = 5;
            in_sub_menu = true;
            MouseJackInject::mouseJackInjectLoop();
            if (isButtonPressed(BTN_SELECT) || featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        MouseJackInject::exit();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }
}

static void launchSubGhzSelection() {
    last_interaction_time = millis();
    delay(200);

    if (current_submenu_index == 0) {
        current_submenu_index = 0;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        replayat::ReplayAttackSetup();
        while (current_submenu_index == 0 && !feature_exit_requested) {
            current_submenu_index = 0;
            in_sub_menu = true;
            replayat::ReplayAttackLoop();
            if (featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        // The CC1101 driver stops the shared SPI bus after every access, so the
        // SD card cannot be read once a Sub-GHz tool has run. Start the bus and
        // mount the card again on the way out, as the nRF24 tools do.
        restoreSdAfterSharedSpi();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (current_submenu_index == 1) {
        current_submenu_index = 1;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        subjammer::subjammerSetup();
        while (current_submenu_index == 1 && !feature_exit_requested) {
            current_submenu_index = 1;
            in_sub_menu = true;
            subjammer::subjammerLoop();
            if (featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        restoreSdAfterSharedSpi();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (current_submenu_index == 2) {
        current_submenu_index = 2;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        SubBrute::subBruteSetup();
        while (current_submenu_index == 2 && !feature_exit_requested) {
            current_submenu_index = 2;
            in_sub_menu = true;
            SubBrute::subBruteLoop();
            if (featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        restoreSdAfterSharedSpi();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (current_submenu_index == 3) {
        current_submenu_index = 3;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        jammingdetector::Setup();
        while (current_submenu_index == 3 && !feature_exit_requested) {
            current_submenu_index = 3;
            in_sub_menu = true;
            jammingdetector::Loop();
            if (featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        restoreSdAfterSharedSpi();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }

    if (current_submenu_index == 4) {
        current_submenu_index = 4;
        in_sub_menu = true;
        feature_active = true;
        feature_exit_requested = false;
        SavedProfile::saveSetup();
        while (current_submenu_index == 4 && !feature_exit_requested) {
            current_submenu_index = 4;
            in_sub_menu = true;
            SavedProfile::saveLoop();
            if (featureExitButtonPressed()) {
                in_sub_menu = true;
                is_main_menu = false;
                submenu_initialized = false;
                feature_active = false;
                feature_exit_requested = false;
                displaySubmenu();
                delay(200);
                while (isButtonPressed(BTN_SELECT)) {
                }
                break;
            }
        }
        restoreSdAfterSharedSpi();
        if (feature_exit_requested) {
            in_sub_menu = true;
            is_main_menu = false;
            submenu_initialized = false;
            feature_active = false;
            feature_exit_requested = false;
            displaySubmenu();
            delay(200);
        }
    }
}

// Row numbers in tools_submenu_items. A hidden row gets a number no row has.
constexpr int TOOLS_IDX_TERMINAL = 0;
constexpr int TOOLS_IDX_UPDATE   = VAULT_FW_UPDATE_MENU ? 1 : -2;
constexpr int TOOLS_IDX_TOUCH    = 1 + VAULT_FW_UPDATE_MENU;
constexpr int TOOLS_IDX_SD_FILES = 2 + VAULT_FW_UPDATE_MENU;
constexpr int TOOLS_IDX_SETTINGS = -1;
constexpr int TOOLS_IDX_BACK     = 3 + VAULT_FW_UPDATE_MENU;

static void runToolsFeatureExitCleanup() {
    in_sub_menu = true;
    is_main_menu = false;
    submenu_initialized = false;
    feature_active = false;
    feature_exit_requested = false;
    setTouchButtonInputEnabled(false);
    setTouchNavLabels(nullptr, nullptr, nullptr, nullptr, nullptr);
    resetTouchNavHeldState();
    displaySubmenu();
    delay(200);
    while (isButtonPressed(BTN_SELECT)) {
    }
    // That loop ends on the first open reading, contact bounce included.
    waitButtonRelease();
}

static void runToolsFeature(int idx, void (*setupFn)(), void (*loopFn)()) {
    const bool useTouchNav = (idx != TOOLS_IDX_TOUCH);
    current_submenu_index = idx;
    in_sub_menu = true;
    feature_active = true;
    feature_exit_requested = false;
    if (useTouchNav) {
        setTouchButtonInputEnabled(true);
    }
    setupFn();
    while (current_submenu_index == idx && !feature_exit_requested) {
        current_submenu_index = idx;
        in_sub_menu = true;
        loopFn();
        if (feature_exit_requested) {
            break;
        }
        if (!useTouchNav && isButtonPressed(BTN_SELECT)) {
            break;
        }
    }
    runToolsFeatureExitCleanup();
}

static void launchToolsFeature(int idx) {
    switch (idx) {
        case TOOLS_IDX_TERMINAL:
            runToolsFeature(idx, Terminal::terminalSetup, Terminal::terminalLoop);
            break;
#if VAULT_FW_UPDATE_MENU
        case TOOLS_IDX_UPDATE:
            runToolsFeature(idx, FirmwareUpdate::updateSetup, FirmwareUpdate::updateLoop);
            break;
#endif
        case TOOLS_IDX_TOUCH:
            runToolsFeature(idx, TouchCalib::setup, TouchCalib::loop);
            break;
        case TOOLS_IDX_SD_FILES:
            runToolsFeature(idx, SdFileManager::setup, SdFileManager::loop);
            break;
        default:
            break;
    }
}

void handleToolsSubmenuButtons() {
    if (isButtonPressed(BTN_UP)) {
        current_submenu_index = (current_submenu_index - 1 + active_submenu_size) % active_submenu_size;
        last_interaction_time = millis();
        displaySubmenu();
        delay(200);
    }

    if (isButtonPressed(BTN_DOWN)) {
        current_submenu_index = (current_submenu_index + 1) % active_submenu_size;
        last_interaction_time = millis();
        displaySubmenu();
        delay(200);
    }

    if (isButtonPressed(BTN_SELECT)) {
        last_interaction_time = millis();
        delay(200);
        // The tool, or home after Back, must not read this press again.
        waitButtonRelease();

        if (current_submenu_index == TOOLS_IDX_BACK) {
            in_sub_menu = false;
            feature_active = false;
            feature_exit_requested = false;
            displayMenu();
            handleButtons();
            is_main_menu = false;
            return;
        }

        launchToolsFeature(current_submenu_index);
        return;
    }

    if (!feature_active) {
        int x, y;
        if (!readTouchXY(x, y)) {
            return;
        }

        for (int i = 0; i < active_submenu_size; i++) {
            int yPos = submenuItemY(i);

            int button_x1 = 10;
            int button_y1 = yPos;
            int button_x2 = 220;
            int button_y2 = yPos + 28;

            if (x >= button_x1 && x <= button_x2 && y >= button_y1 && y <= button_y2) {
                current_submenu_index = i;
                last_interaction_time = millis();
                displaySubmenu();
                delay(200);

                if (current_submenu_index == TOOLS_IDX_BACK) {
                    in_sub_menu = false;
                    feature_active = false;
                    feature_exit_requested = false;
                    displayMenu();
                    handleButtons();
                    is_main_menu = false;
                } else {
                    launchToolsFeature(current_submenu_index);
                }
                break;
            }
        }
    }
}

static void otherDismissPlaceholder() {
    delay(25);
    while (isButtonPressed(BTN_SELECT) || isButtonPressed(BTN_LEFT)) {
        delay(5);
    }
    while (!isButtonPressed(BTN_SELECT) && !isButtonPressed(BTN_LEFT)) {
        int x = 0, y = 0;
        if (!readTouchXYDismiss(x, y) && !readTouchXY(x, y)) {
            delay(12);
            continue;
        }
        if (isNotificationVisible()) {
            NotificationAction a = notificationHandleTouch(x, y);
            if (a != NotificationAction::None) {
                break;
            }
            hideNotification();
        }
        break;
    }
    if (in_sub_menu) {
        submenu_initialized = false;
        if (current_menu_index == 2 && other_layer == OTHER_LAYER_HOME) {
            other_menu_grid_initialized = false;
            last_other_menu_index = -1;
        }
        displaySubmenu();
    }
}

static void otherRfidReturnGuard() {
    delay(120);
    for (int i = 0; i < 120; i++) {
        if (!isButtonPressed(BTN_SELECT) && !isButtonPressed(BTN_LEFT) &&
            !isButtonPressed(BTN_RIGHT) && !isButtonPressed(BTN_UP) &&
            !isButtonPressed(BTN_DOWN) && !isTouchDownDismiss()) {
            break;
        }
        delay(5);
    }
    delay(120);
}

static void otherRfidPlaceholderAction(int idx) {
    feature_active = true;
    if (!RfidNfc::begin()) {
        showNotification("RFID/NFC", "PN532 not found. Check SPI wiring/pins.");
        otherDismissPlaceholder();
        feature_active = false;
        return;
    }
    feature_exit_requested = false;
    setTouchButtonInputEnabled(true);
    for (;;) {
        RfidNfc::clearSessionRetry();
        switch (idx) {
            case 0:
                RfidNfc::sessionCardReader();
                break;
            case 1:
                RfidNfc::sessionClone();
                break;
            case 2:
                RfidNfc::sessionErase();
                break;
            case 3:
                RfidNfc::sessionDump();
                break;
            case 4:
                RfidNfc::sessionDecodeAccess();
                break;
            case 5:
                RfidNfc::sessionJamReader();
                break;
            case 6:
                RfidNfc::sessionTagDisrupt();
                break;
            case 7:
                RfidNfc::sessionDisruptEmulate();
                break;
            default:
                feature_active = false;
                restoreSdAfterSharedSpi();
                return;
        }
        if (feature_exit_requested || !RfidNfc::consumeSessionRetry()) {
            break;
        }
        feature_exit_requested = false;
    }
    restoreSdAfterSharedSpi();
    otherRfidReturnGuard();
    submenu_initialized = false;
    displaySubmenu();
    feature_active = false;
}

static void otherGpsPlaceholderAction(int idx) {
    feature_active = true;
    if (idx == 0) {
        feature_exit_requested = false;
        setTouchButtonInputEnabled(true);
        for (;;) {
            GpsWardriver::clearSessionRetry();
            GpsWardriver::session();
            if (feature_exit_requested || !GpsWardriver::consumeSessionRetry()) {
                break;
            }
            feature_exit_requested = false;
        }
        setTouchButtonInputEnabled(false);
    } else {
        switch (idx) {
            case 1:
                GpsSatelliteScanner::session();
                break;
            default:
                feature_active = false;
                return;
        }
    }
    otherRfidReturnGuard();
    submenu_initialized = false;
    displaySubmenu();
    feature_active = false;
}

void handleOtherSubmenuButtons() {
    if (other_layer == OTHER_LAYER_HOME) {
        const int og_rows =
            (other_NUM_SUBMENU_ITEMS + OTHER_GRID_COLS - 1) / OTHER_GRID_COLS;

        if (isButtonPressed(BTN_UP)) {
            int row = current_submenu_index / OTHER_GRID_COLS;
            if (row > 0) {
                current_submenu_index -= OTHER_GRID_COLS;
            } else {
                current_submenu_index += OTHER_GRID_COLS * (og_rows - 1);
            }
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);
        }

        if (isButtonPressed(BTN_DOWN)) {
            int row = current_submenu_index / OTHER_GRID_COLS;
            if (row < og_rows - 1) {
                current_submenu_index += OTHER_GRID_COLS;
            } else {
                current_submenu_index -= OTHER_GRID_COLS * (og_rows - 1);
            }
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);
        }

        if (isButtonPressed(BTN_LEFT)) {
            int col = current_submenu_index % OTHER_GRID_COLS;
            if (col > 0) {
                current_submenu_index--;
            } else {
                current_submenu_index++;
            }
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);
        }

        if (isButtonPressed(BTN_RIGHT)) {
            int col = current_submenu_index % OTHER_GRID_COLS;
            if (col < OTHER_GRID_COLS - 1) {
                current_submenu_index++;
            } else {
                current_submenu_index--;
            }
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);
        }
    } else {
        if (isButtonPressed(BTN_UP)) {
            current_submenu_index =
                (current_submenu_index - 1 + active_submenu_size) % active_submenu_size;
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);
        }

        if (isButtonPressed(BTN_DOWN)) {
            current_submenu_index = (current_submenu_index + 1) % active_submenu_size;
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);
        }
    }

    if (isButtonPressed(BTN_SELECT)) {
        last_interaction_time = millis();
        delay(200);
        // The list, tool or home screen this opens must not read the press again.
        waitButtonRelease();

        if (other_layer == OTHER_LAYER_HOME) {
            if (current_submenu_index == other_NUM_SUBMENU_ITEMS - 1) {
                in_sub_menu = false;
                feature_active = false;
                feature_exit_requested = false;
                displayMenu();
                handleButtons();
                is_main_menu = false;
            } else if (current_submenu_index == 0) {
                other_layer = OTHER_LAYER_IR;
                other_menu_grid_initialized = false;
                last_other_menu_index = -1;
                current_submenu_index = 0;
                updateActiveSubmenu();
                submenu_initialized = false;
                displaySubmenu();
            } else if (current_submenu_index == 1) {
                other_layer = OTHER_LAYER_RFID;
                other_menu_grid_initialized = false;
                last_other_menu_index = -1;
                current_submenu_index = 0;
                updateActiveSubmenu();
                submenu_initialized = false;
                displaySubmenu();
            } else if (current_submenu_index == 2) {
                other_layer = OTHER_LAYER_GPS;
                other_menu_grid_initialized = false;
                last_other_menu_index = -1;
                current_submenu_index = 0;
                updateActiveSubmenu();
                submenu_initialized = false;
                displaySubmenu();
            }
        } else if (other_layer == OTHER_LAYER_IR) {
            if (current_submenu_index == ir_NUM_SUBMENU_ITEMS - 1) {
                other_layer = OTHER_LAYER_HOME;
                other_menu_grid_initialized = false;
                last_other_menu_index = -1;
                current_submenu_index = 0;
                feature_active = false;
                feature_exit_requested = false;
                updateActiveSubmenu();
                submenu_initialized = false;
                displaySubmenu();
                is_main_menu = false;
            } else if (current_submenu_index == 0) {
                current_submenu_index = 0;
                in_sub_menu = true;
                feature_active = true;
                feature_exit_requested = false;
                IRRemoteFeature::setup();
                while (current_submenu_index == 0 && !feature_exit_requested) {
                    current_submenu_index = 0;
                    in_sub_menu = true;
                    IRRemoteFeature::loop();
                    if (featureExitButtonPressed()) {
                        in_sub_menu = true;
                        is_main_menu = false;
                        submenu_initialized = false;
                        feature_active = false;
                        feature_exit_requested = false;
                        displaySubmenu();
                        delay(200);
                        while (featureExitButtonPressed()) {
                        }
                        break;
                    }
                }
                if (feature_exit_requested) {
                    in_sub_menu = true;
                    is_main_menu = false;
                    submenu_initialized = false;
                    feature_active = false;
                    feature_exit_requested = false;
                    displaySubmenu();
                    delay(200);
                }
            } else if (current_submenu_index == 1) {
                current_submenu_index = 1;
                in_sub_menu = true;
                feature_active = true;
                feature_exit_requested = false;
                IRSavedProfile::setup();
                while (current_submenu_index == 1 && !feature_exit_requested) {
                    current_submenu_index = 1;
                    in_sub_menu = true;
                    IRSavedProfile::loop();
                    if (featureExitButtonPressed()) {
                        in_sub_menu = true;
                        is_main_menu = false;
                        submenu_initialized = false;
                        feature_active = false;
                        feature_exit_requested = false;
                        displaySubmenu();
                        delay(200);
                        while (featureExitButtonPressed()) {
                        }
                        break;
                    }
                }
                if (feature_exit_requested) {
                    in_sub_menu = true;
                    is_main_menu = false;
                    submenu_initialized = false;
                    feature_active = false;
                    feature_exit_requested = false;
                    displaySubmenu();
                    delay(200);
                }
            } else if (current_submenu_index == 2) {
                current_submenu_index = 2;
                in_sub_menu = true;
                feature_active = true;
                feature_exit_requested = false;
                IRUniversalController::setup();
                while (current_submenu_index == 2 && !feature_exit_requested) {
                    current_submenu_index = 2;
                    in_sub_menu = true;
                    IRUniversalController::loop();
                    if (featureExitButtonPressed()) {
                        in_sub_menu = true;
                        is_main_menu = false;
                        submenu_initialized = false;
                        feature_active = false;
                        feature_exit_requested = false;
                        displaySubmenu();
                        delay(200);
                        while (featureExitButtonPressed()) {
                        }
                        break;
                    }
                }
                if (feature_exit_requested) {
                    in_sub_menu = true;
                    is_main_menu = false;
                    submenu_initialized = false;
                    feature_active = false;
                    feature_exit_requested = false;
                    displaySubmenu();
                    delay(200);
                }
            }
        } else if (other_layer == OTHER_LAYER_RFID) {
            if (current_submenu_index == rfid_NUM_SUBMENU_ITEMS - 1) {
                other_layer = OTHER_LAYER_HOME;
                other_menu_grid_initialized = false;
                last_other_menu_index = -1;
                current_submenu_index = 0;
                updateActiveSubmenu();
                submenu_initialized = false;
                displaySubmenu();
                is_main_menu = false;
            } else {
                otherRfidPlaceholderAction(current_submenu_index);
            }
        } else if (other_layer == OTHER_LAYER_GPS) {
            if (current_submenu_index == gps_NUM_SUBMENU_ITEMS - 1) {
                other_layer = OTHER_LAYER_HOME;
                other_menu_grid_initialized = false;
                last_other_menu_index = -1;
                current_submenu_index = 0;
                updateActiveSubmenu();
                submenu_initialized = false;
                displaySubmenu();
                is_main_menu = false;
            } else {
                otherGpsPlaceholderAction(current_submenu_index);
            }
        }
        // SELECT also closes a tool or its notice, and the list is next to read it.
        waitButtonRelease();
    }

    if (!feature_active) {
        int x, y;
        if (!readTouchXY(x, y)) { return; }
        delay(10);

        int touched_slot = -1;
        if (other_layer == OTHER_LAYER_HOME) {
            for (int i = 0; i < other_NUM_SUBMENU_ITEMS; i++) {
                int column = i % OTHER_GRID_COLS;
                int row = i / OTHER_GRID_COLS;
                int x_position = (column == 0) ? X_OFFSET_LEFT : X_OFFSET_RIGHT;
                int y_position = Y_START + row * Y_SPACING;
                int button_x1 = x_position;
                int button_y1 = y_position;
                int button_x2 = x_position + 100;
                int button_y2 = y_position + 60;
                if (x >= button_x1 && x <= button_x2 && y >= button_y1 && y <= button_y2) {
                    touched_slot = i;
                    break;
                }
            }
        } else {
            for (int i = 0; i < active_submenu_size; i++) {
                int yPos = submenuItemY(i);

                int button_x1 = 10;
                int button_y1 = yPos;
                int button_x2 = 220;
                int button_y2 = yPos + 28;

                if (x >= button_x1 && x <= button_x2 && y >= button_y1 && y <= button_y2) {
                    touched_slot = i;
                    break;
                }
            }
        }

        if (touched_slot < 0) {
            return;
        }

        current_submenu_index = touched_slot;
        last_interaction_time = millis();
        displaySubmenu();
        delay(200);

        if (other_layer == OTHER_LAYER_HOME) {
            if (current_submenu_index == other_NUM_SUBMENU_ITEMS - 1) {
                in_sub_menu = false;
                feature_active = false;
                feature_exit_requested = false;
                displayMenu();
                handleButtons();
                is_main_menu = false;
            } else if (current_submenu_index == 0) {
                other_layer = OTHER_LAYER_IR;
                other_menu_grid_initialized = false;
                last_other_menu_index = -1;
                current_submenu_index = 0;
                updateActiveSubmenu();
                submenu_initialized = false;
                displaySubmenu();
            } else if (current_submenu_index == 1) {
                other_layer = OTHER_LAYER_RFID;
                other_menu_grid_initialized = false;
                last_other_menu_index = -1;
                current_submenu_index = 0;
                updateActiveSubmenu();
                submenu_initialized = false;
                displaySubmenu();
            } else if (current_submenu_index == 2) {
                other_layer = OTHER_LAYER_GPS;
                other_menu_grid_initialized = false;
                last_other_menu_index = -1;
                current_submenu_index = 0;
                updateActiveSubmenu();
                submenu_initialized = false;
                displaySubmenu();
            }
        } else if (other_layer == OTHER_LAYER_IR) {
            if (current_submenu_index == ir_NUM_SUBMENU_ITEMS - 1) {
                other_layer = OTHER_LAYER_HOME;
                other_menu_grid_initialized = false;
                last_other_menu_index = -1;
                current_submenu_index = 0;
                feature_active = false;
                feature_exit_requested = false;
                updateActiveSubmenu();
                submenu_initialized = false;
                displaySubmenu();
                is_main_menu = false;
            } else if (current_submenu_index == 0) {
                current_submenu_index = 0;
                in_sub_menu = true;
                feature_active = true;
                feature_exit_requested = false;
                IRRemoteFeature::setup();
                while (current_submenu_index == 0 && !feature_exit_requested) {
                    current_submenu_index = 0;
                    in_sub_menu = true;
                    IRRemoteFeature::loop();
                    if (featureExitButtonPressed()) {
                        in_sub_menu = true;
                        is_main_menu = false;
                        submenu_initialized = false;
                        feature_active = false;
                        feature_exit_requested = false;
                        displaySubmenu();
                        delay(200);
                        while (featureExitButtonPressed()) {
                        }
                        break;
                    }
                }
                if (feature_exit_requested) {
                    in_sub_menu = true;
                    is_main_menu = false;
                    submenu_initialized = false;
                    feature_active = false;
                    feature_exit_requested = false;
                    displaySubmenu();
                    delay(200);
                }
            } else if (current_submenu_index == 1) {
                current_submenu_index = 1;
                in_sub_menu = true;
                feature_active = true;
                feature_exit_requested = false;
                IRSavedProfile::setup();
                while (current_submenu_index == 1 && !feature_exit_requested) {
                    current_submenu_index = 1;
                    in_sub_menu = true;
                    IRSavedProfile::loop();
                    if (featureExitButtonPressed()) {
                        in_sub_menu = true;
                        is_main_menu = false;
                        submenu_initialized = false;
                        feature_active = false;
                        feature_exit_requested = false;
                        displaySubmenu();
                        delay(200);
                        while (featureExitButtonPressed()) {
                        }
                        break;
                    }
                }
                if (feature_exit_requested) {
                    in_sub_menu = true;
                    is_main_menu = false;
                    submenu_initialized = false;
                    feature_active = false;
                    feature_exit_requested = false;
                    displaySubmenu();
                    delay(200);
                }
            } else if (current_submenu_index == 2) {
                current_submenu_index = 2;
                in_sub_menu = true;
                feature_active = true;
                feature_exit_requested = false;
                IRUniversalController::setup();
                while (current_submenu_index == 2 && !feature_exit_requested) {
                    current_submenu_index = 2;
                    in_sub_menu = true;
                    IRUniversalController::loop();
                    if (featureExitButtonPressed()) {
                        in_sub_menu = true;
                        is_main_menu = false;
                        submenu_initialized = false;
                        feature_active = false;
                        feature_exit_requested = false;
                        displaySubmenu();
                        delay(200);
                        while (featureExitButtonPressed()) {
                        }
                        break;
                    }
                }
                if (feature_exit_requested) {
                    in_sub_menu = true;
                    is_main_menu = false;
                    submenu_initialized = false;
                    feature_active = false;
                    feature_exit_requested = false;
                    displaySubmenu();
                    delay(200);
                }
            }
        } else if (other_layer == OTHER_LAYER_RFID) {
            if (current_submenu_index == rfid_NUM_SUBMENU_ITEMS - 1) {
                other_layer = OTHER_LAYER_HOME;
                other_menu_grid_initialized = false;
                last_other_menu_index = -1;
                current_submenu_index = 0;
                updateActiveSubmenu();
                submenu_initialized = false;
                displaySubmenu();
                is_main_menu = false;
            } else {
                otherRfidPlaceholderAction(current_submenu_index);
            }
        } else if (other_layer == OTHER_LAYER_GPS) {
            if (current_submenu_index == gps_NUM_SUBMENU_ITEMS - 1) {
                other_layer = OTHER_LAYER_HOME;
                other_menu_grid_initialized = false;
                last_other_menu_index = -1;
                current_submenu_index = 0;
                updateActiveSubmenu();
                submenu_initialized = false;
                displaySubmenu();
                is_main_menu = false;
            } else {
                otherGpsPlaceholderAction(current_submenu_index);
            }
        }
    }
}

void handleAboutPage() {
  feature_active = true;
  feature_exit_requested = false;

  tft.fillScreen(UI_BG);
  currentBatteryVoltage = readBatteryVoltage();
  drawStatusBar(currentBatteryVoltage, true);

  tft.setTextDatum(TL_DATUM);
  tft.setTextSize(1);

  tft.setTextFont(2);
  tft.setTextColor(UI_ICON, UI_BG);
  tft.setCursor(16, 40);
  tft.print(VAULT_PRODUCT_NAME);

  tft.setTextFont(1);
  tft.setTextColor(UI_DIM_TEXT, UI_BG);
  tft.setCursor(16, 60);
  tft.print("by " VAULT_AUTHOR " - ");
  tft.print(ESP32DIV_VERSION);
  tft.setCursor(16, 72);
  tft.print(VAULT_BASED_ON);

  tft.drawFastHLine(12, 88, 216, UI_LINE);

  const int xLabel = 16;
  const int xValue = 80;
  int y = 106;
  const int step = 22;

  tft.setTextColor(UI_DIM_TEXT, UI_BG);
  tft.setCursor(xLabel, y);
  tft.print("Board");
  tft.setTextColor(UI_TEXT, UI_BG);
  tft.setCursor(xValue, y);
  tft.print(ESP32DIV_BOARD_NAME);
  y += step;

  tft.setTextColor(UI_DIM_TEXT, UI_BG);
  tft.setCursor(xLabel, y);
  tft.print("GitHub");
  tft.setTextColor(UI_TEXT, UI_BG);
  tft.setCursor(xValue, y);
  tft.print(VAULT_GITHUB);

  tft.setTextColor(UI_DIM_TEXT, UI_BG);
  tft.setCursor(16, 300);
  tft.print("SELECT / tap to go back");

  while (!feature_exit_requested) {
    if (isButtonPressed(BTN_SELECT) || isButtonPressed(BTN_LEFT)) {
      last_interaction_time = millis();
      feature_exit_requested = true;
      delay(200);
      break;
    }

    int x, ty;
    if (readTouchXY(x, ty)) {
      last_interaction_time = millis();
      feature_exit_requested = true;
      delay(200);
      break;
    }

    delay(20);
  }

  feature_active = false;
  feature_exit_requested = false;
  in_sub_menu = false;
  submenu_initialized = false;

  menu_initialized = false;
  last_menu_index = -1;
  is_main_menu = false;
  displayMenu();
}

void handleSettingsSubmenuButtons() {

  feature_active = true;
  feature_exit_requested = false;

  AppSettingsUI::setup();
  while (!feature_exit_requested) {
    AppSettingsUI::loop();
  }

  feature_active = false;
  feature_exit_requested = false;

  in_sub_menu = false;
  submenu_initialized = false;

  menu_initialized = false;
  last_menu_index = -1;
  is_main_menu = false;
  displayMenu();
}

// Blocks until the finger lifts, so the tap that opened a screen is not also
// read by the screen it opened.
static void waitTouchRelease(uint32_t maxMs = 800) {
    const uint32_t start = millis();
    while (isTouchDownDismiss() && millis() - start < maxMs) {
        delay(10);
    }
}

#if HAS_PCF8574_BUTTONS || HAS_GPIO_BUTTONS
// The same for the physical buttons. Gives up after maxMs, so a button line
// stuck low cannot hang the UI.
void waitButtonRelease(uint32_t maxMs) {
    static const uint8_t kButtons[5] = {BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_SELECT};
    const uint32_t start = millis();
    // Released means two clear polls in a row. 15 ms apart rides out contact
    // bounce and is longer than the PCF8574 library's 10 ms read cache, which
    // answers "not pressed" between real reads. Every button is read each
    // time, because that library holds a press until it has been read once.
    int clear = 0;
    while (clear < 2 && millis() - start < maxMs) {
        delay(15);
        bool down = false;
        for (uint8_t b : kButtons) {
            down |= isPhysicalButtonPressed(b);
        }
        clear = down ? 0 : clear + 1;
    }
}
#endif

/*──────────────────────── Radios ────────────────────────*/

struct RadioFeature {
    const char* name;
    const unsigned char* icon;
    const char* note;
};

// Each list is in launcher order: for Wi-Fi and Bluetooth that is page 0 and
// then page 1 of the old two-page menus.
static const RadioFeature kWifiFeatures[] = {
    {"Packet Monitor",       bitmap_icon_wifi,        "Live waterfall across all 14 channels, with optional PCAP logging to SD."},
    {"Beacon Spammer",       bitmap_icon_antenna,     "Broadcasts fake network names, custom or random."},
    {"WiFi Deauther",        bitmap_icon_wifi_jammer, "Sends deauth frames to knock clients off an access point."},
    {"Probe Request Flood",  vault_art_gear16,        "Floods probe requests to stress an access point."},
    {"Deauth Detector",      bitmap_icon_eye2,        "Watches for deauth attacks aimed at you."},
    {"WiFi Scanner",         bitmap_icon_jammer,      "Lists nearby networks with details."},
    {"Captive Portal",       bitmap_icon_bash,        "Access point, DNS and web server. Can clone a network and serve a sign-in page."},
    {"Hidden SSID Revealer", bitmap_icon_eye_blind,   "Gets hidden networks to give up their names."},
    {"WPS Scanner",          bitmap_icon_key,         "Finds access points with WPS turned on."},
    {"ARP Scanner",          bitmap_icon_list,        "Joins a network and maps the devices on it, with IP and MAC."},
    {"Karma Attack",         bitmap_icon_devil,       "Answers probe requests as the network a device is looking for."},
};

static const RadioFeature kBluetoothFeatures[] = {
    {"BLE Jammer",       bitmap_icon_ble_jammer,       "Disrupts BLE and classic Bluetooth channels."},
    {"BLE Spoofer",      bitmap_icon_spoofer,          "Broadcasts fake BLE advertisements."},
    {"Sour Apple",       bitmap_icon_apple,            "Spoofs Apple advertisements, the pop-up kind."},
    {"AirTag Spoofer",   bitmap_icon_tags,             "Broadcasts fake AirTag signals."},
    {"AirTag Sniffer",   bitmap_icon_magnifying_glass, "Watches for AirTags in range."},
    {"Sniffer",          bitmap_icon_analyzer,         "Tracks MAC, signal strength, packet count and last-seen time."},
    {"BLE Scanner",      bitmap_icon_graph,            "Finds BLE devices, hidden or not."},
    {"BLE Rubber Ducky", bitmap_icon_rubber_ducky,     "Acts as a Bluetooth keyboard and types scripts from /ducky on the SD card."},
    {"Skimmer Detect",   bitmap_icon_Wireless_4,       "Scans for the Bluetooth modules that card skimmers tend to use."},
};

static const RadioFeature kNrfFeatures[] = {
    {"Scanner",          bitmap_icon_scanner,          "Spectrum analyzer across 128 channels."},
    {"Proto Kill",       vault_art_gear16,             "Disrupts Zigbee, Wi-Fi and other 2.4 GHz protocols."},
    {"ESB Sniffer",      bitmap_icon_analyzer,         "Passively captures Enhanced ShockBurst packets."},
    {"ESB Replay",       bitmap_icon_follow,           "Replays captured ESB packets."},
    {"MouseJack Scan",   bitmap_icon_magnifying_glass, "Finds vulnerable wireless mice and keyboards."},
    {"MouseJack Inject", bitmap_icon_key,              "Types keystrokes into a vulnerable wireless receiver."},
};

static const RadioFeature kSubGhzFeatures[] = {
    {"Replay Attack",     bitmap_icon_antenna, "Captures a sub-GHz command, a garage remote say, and plays it back."},
    {"SubGHz Jammer",     bitmap_icon_no_signal, "Disrupts sub-GHz links across several bands."},
    {"De Bruijn / Brute", bitmap_icon_graph_self_loop, "Runs through every fixed code for simple remotes."},
    {"Jamming Detector",  bitmap_icon_Voice_Id, "Receive-only watch for sub-GHz jamming, the kind used against car fobs."},
    {"Saved Profile",     bitmap_icon_list, "Stores and manages the signals you captured."},
};

struct RadioTab {
    const char* label;    // bottom tab
    const char* module;   // what the OK prompt names in Pip-Boy mode
    int category;         // current_menu_index while this tab is showing
    const RadioFeature* features;
    int count;
};

static const RadioTab kRadioTabs[VAULT_RADIO_TABS] = {
    {"WIFI", nullptr,  MENU_WIFI,      kWifiFeatures,      (int)(sizeof(kWifiFeatures) / sizeof(kWifiFeatures[0]))},
    {"BT",   nullptr,  MENU_BLUETOOTH, kBluetoothFeatures, (int)(sizeof(kBluetoothFeatures) / sizeof(kBluetoothFeatures[0]))},
    {"2.4G", "NRF24",  MENU_NRF,       kNrfFeatures,       (int)(sizeof(kNrfFeatures) / sizeof(kNrfFeatures[0]))},
    {"SUBG", "CC1101", MENU_SUBGHZ,    kSubGhzFeatures,    (int)(sizeof(kSubGhzFeatures) / sizeof(kSubGhzFeatures[0]))},
};

static int radios_tab = 0;
static int radios_sel[VAULT_RADIO_TABS] = {0, 0, 0, 0};  // remembered per tab
static int radios_top = 0;                               // first visible row

static const RadioTab& radioTab() { return kRadioTabs[radios_tab]; }

// Scrolls just far enough to keep the highlighted row on screen.
static void radiosClampScroll() {
    const int rows = vaultRadiosVisibleRows();
    const int sel = radios_sel[radios_tab];
    if (sel < radios_top) radios_top = sel;
    if (sel >= radios_top + rows) radios_top = sel - rows + 1;
    radios_top = constrain(radios_top, 0, max(0, radioTab().count - rows));
}

static void radiosDrawRowAt(int index) {
    const RadioTab& t = radioTab();
    const int slot = index - radios_top;
    vaultRadiosDrawRow(slot, index < t.count ? t.features[index].name : nullptr,
                       index == radios_sel[radios_tab]);
}

static void radiosDrawList() {
    const int rows = vaultRadiosVisibleRows();
    for (int slot = 0; slot < rows; ++slot) {
        radiosDrawRowAt(radios_top + slot);
    }
    vaultRadiosDrawScroll(radioTab().count, radios_top);
}

static void radiosDrawDetail() {
    const RadioTab& t = radioTab();
    const RadioFeature& f = t.features[radios_sel[radios_tab]];
    vaultRadiosDrawDetail(f.icon, f.note);
    vaultRadiosDrawCount(radios_sel[radios_tab] + 1, t.count);
}

static void radiosDrawTabs() {
    const char* labels[VAULT_RADIO_TABS];
    for (int i = 0; i < VAULT_RADIO_TABS; ++i) labels[i] = kRadioTabs[i].label;
    vaultRadiosDrawTabs(labels, radios_tab);
}

static void radiosDrawAll() {
    setTouchButtonInputEnabled(false);
    // The home screen repaints in full when this one is left.
    menu_initialized = false;
    last_menu_index = -1;

    vaultRadiosDrawFrame("RADIOS");
    drawStatusBar(currentBatteryVoltage, true);
    radiosClampScroll();
    radiosDrawList();
    radiosDrawDetail();
    radiosDrawTabs();
    submenu_initialized = true;
}

static void radiosSelect(int index) {
    const int count = radioTab().count;
    const int previous = radios_sel[radios_tab];
    index = ((index % count) + count) % count;
    if (index == previous) return;

    const int oldTop = radios_top;
    radios_sel[radios_tab] = index;
    radiosClampScroll();
    if (radios_top != oldTop) {
        radiosDrawList();
    } else {
        radiosDrawRowAt(previous);
        radiosDrawRowAt(index);
    }
    radiosDrawDetail();
}

static void radiosSelectTab(int tab) {
    if (tab == radios_tab) return;
    radios_tab = tab;
    current_menu_index = radioTab().category;
    radios_top = 0;
    radiosClampScroll();
    radiosDrawList();
    radiosDrawDetail();
    radiosDrawTabs();
}

static void radiosExit() {
    in_sub_menu = false;
    feature_active = false;
    feature_exit_requested = false;
    is_main_menu = false;
    displayMenu();
    waitTouchRelease();
    waitButtonRelease();
}

// Hands the highlighted feature to its category's launcher, which blocks
// until the feature exits, then puts the Radios screen back.
static void radiosLaunch() {
    const RadioTab& t = radioTab();
    const int feature = radios_sel[radios_tab];

    current_menu_index = t.category;
    in_sub_menu = true;
    radios_launching = true;
    switch (t.category) {
        case MENU_WIFI:
            wifi_submenu_page = (feature < WIFI_PAGE0_FEATURES) ? 0 : 1;
            current_submenu_index = feature - wifi_submenu_page * WIFI_PAGE0_FEATURES;
            launchWifiSelection();
            break;
        case MENU_BLUETOOTH:
            bluetooth_submenu_page = (feature < BT_PAGE0_FEATURES) ? 0 : 1;
            current_submenu_index = feature - bluetooth_submenu_page * BT_PAGE0_FEATURES;
            launchBluetoothSelection();
            break;
        case MENU_NRF:
            current_submenu_index = feature;
            launchNrfSelection();
            break;
        case MENU_SUBGHZ:
            current_submenu_index = feature;
            launchSubGhzSelection();
            break;
    }
    radios_launching = false;

    current_menu_index = t.category;
    in_sub_menu = true;
    is_main_menu = false;
    feature_active = false;
    feature_exit_requested = false;
    radiosDrawAll();
    waitTouchRelease();
    waitButtonRelease();
}

// Opens the Radios screen from home, behind its loading card.
static void openRadios() {
    vaultDrawStranger("RADIOS");
    static const char* const kSteps[] = {"TUNING", "TUNING.", "TUNING..", "TUNING..."};
    for (const char* step : kSteps) {
        vaultStrangerStatus(step);
        delay(160);
    }

    current_menu_index = radioTab().category;
    in_sub_menu = true;
    submenu_initialized = false;
    radiosDrawAll();
    waitTouchRelease();
}

static void handleRadiosInput() {
    if (isButtonPressed(BTN_UP)) {
        radiosSelect(radios_sel[radios_tab] - 1);
        last_interaction_time = millis();
        delay(150);
    }
    if (isButtonPressed(BTN_DOWN)) {
        radiosSelect(radios_sel[radios_tab] + 1);
        last_interaction_time = millis();
        delay(150);
    }
    // LEFT and RIGHT walk the tabs; LEFT from the first tab goes home.
    if (isButtonPressed(BTN_LEFT)) {
        last_interaction_time = millis();
        if (radios_tab == 0) {
            radiosExit();
            delay(200);
            return;
        }
        radiosSelectTab(radios_tab - 1);
        delay(200);
    }
    if (isButtonPressed(BTN_RIGHT)) {
        last_interaction_time = millis();
        radiosSelectTab((radios_tab + 1) % VAULT_RADIO_TABS);
        delay(200);
    }
    if (isButtonPressed(BTN_SELECT)) {
        last_interaction_time = millis();
        delay(150);
        // Most tools leave on SELECT, so one still held would close them at once.
        waitButtonRelease();
        radiosLaunch();
        return;
    }

    int x, y;
    if (!readTouchXY(x, y)) {
        return;
    }
    last_interaction_time = millis();

    const int tab = vaultRadiosHitTab(x, y);
    if (tab == 0) {
        radiosExit();
        return;
    }
    if (tab > 0) {
        radiosSelectTab(tab - 1);
        waitTouchRelease();
        return;
    }

    // A tap highlights a row and shows its note. OPEN, the figure, or a
    // second tap on the highlighted row starts it.
    if (vaultRadiosHitOpen(x, y)) {
        waitTouchRelease();
        radiosLaunch();
        return;
    }
    const int slot = vaultRadiosHitRow(x, y);
    if (slot >= 0) {
        const int index = radios_top + slot;
        if (index < radioTab().count) {
            if (index == radios_sel[radios_tab]) {
                waitTouchRelease();
                radiosLaunch();
            } else {
                radiosSelect(index);
                waitTouchRelease();
            }
        }
    }
}

/*──────────────────────── Home ────────────────────────*/

// Opens one of the menus that kept their old list or grid.
static void openCategoryMenu(int category) {
    current_menu_index = category;
    updateActiveSubmenu();
    if (!active_submenu_items || active_submenu_size <= 0) {
        return;
    }
    current_submenu_index = 0;
    if (category == MENU_OTHER) {
        other_layer = OTHER_LAYER_HOME;
        other_menu_grid_initialized = false;
        last_other_menu_index = -1;
    }
    in_sub_menu = true;
    submenu_initialized = false;
    displaySubmenu();
    waitTouchRelease();
}

static void openHomeTab(int tab) {
    switch (tab) {
        case HOME_RADIOS:
            openRadios();
            break;
        case HOME_MORE:
            openCategoryMenu(MENU_OTHER);
            break;
        case HOME_TOOLS:
            openCategoryMenu(MENU_TOOLS);
            break;
        case HOME_CLOCK:
            ClockUI::run();
            menu_initialized = false;
            last_menu_index = -1;
            displayMenu();
            waitTouchRelease();
            break;
        case HOME_SETTINGS:
            current_menu_index = MENU_SETTINGS;
            handleSettingsSubmenuButtons();
            waitTouchRelease();
            break;
        case HOME_ABOUT:
            current_menu_index = MENU_ABOUT;
            handleAboutPage();
            waitTouchRelease();
            break;
    }
    // Clock, Settings and About close on a button that home reads too.
    waitButtonRelease();
}

static void moveHomeTab(int delta) {
    home_tab_index = (home_tab_index + delta + VAULT_HOME_TABS) % VAULT_HOME_TABS;
    last_interaction_time = millis();
    displayMenu();
    delay(200);
}

// The tabs are two rows of three: LEFT and RIGHT step through them in reading
// order, UP and DOWN change row.
static void handleHomeInput() {
    is_main_menu = false;

    if (isButtonPressed(BTN_LEFT))  moveHomeTab(-1);
    if (isButtonPressed(BTN_RIGHT)) moveHomeTab(1);
    if (isButtonPressed(BTN_UP))    moveHomeTab(-VAULT_HOME_COLS);
    if (isButtonPressed(BTN_DOWN))  moveHomeTab(VAULT_HOME_COLS);

    if (isButtonPressed(BTN_SELECT)) {
        last_interaction_time = millis();
        delay(200);
        // Every tab reads SELECT itself: Clock and About would close on it.
        waitButtonRelease();
        openHomeTab(home_tab_index);
        return;
    }

    int x, y;
    if (feature_active || !readTouchXY(x, y)) {
        return;
    }
    for (int i = 0; i < VAULT_HOME_TABS; i++) {
        int16_t tx, ty, tw, th;
        vaultTabRect(i, tx, ty, tw, th);
        if (x >= tx && x < tx + tw && y >= ty && y < ty + th) {
            home_tab_index = i;
            last_interaction_time = millis();
            displayMenu();
            waitTouchRelease();
            openHomeTab(i);
            break;
        }
    }
}

void handleButtons() {
    if (!in_sub_menu) {
        handleHomeInput();
        return;
    }
    switch (current_menu_index) {
        case MENU_WIFI:
        case MENU_NRF:
        case MENU_BLUETOOTH:
        case MENU_SUBGHZ:
            handleRadiosInput();
            break;
        case MENU_OTHER:
            handleOtherSubmenuButtons();
            break;
        case MENU_TOOLS:
            handleToolsSubmenuButtons();
            break;
        default:
            // Settings and About are full screens that run their own loops.
            break;
    }
}

void setup() {
  Serial.begin(115200);
  delay(50);
  Serial.println("[boot] start");

#if !BOARD_HAS_ESP32S3
  // Weak USB / backlight load can brownout classic ESP32 during intro.
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);
#endif

  tft.init();
  tft.setRotation(TFT_ROTATION);
  // Display settings live in NVS, so the splash already has the right colour.
  // Applied again once settings.json has been read.
  settingsLoadPrefs();
  vaultSetAmber(settings().amber);
  tft.setScanlines(settings().scanlines);

  ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RESOLUTION);
#if BACKLIGHT_PIN >= 0
  ledcAttachPin(BACKLIGHT_PIN, PWM_CHANNEL);
#endif
  setBrightness(80);

  applyThemeToPalette(settings().theme);

  tft.fillScreen(TFT_BLACK);
  displayLogo(TFT_WHITE, 500);

  initSDCard();

#if BOARD_HAS_ESP32S3
  settingsLoad();
#else
  // Avoid SD mount via settingsLoad on classic ESP32 (same crash as step 3).
  settingsApplyBoardTouchDefaults();
  Serial.println("[boot] settings defaults (classic ESP32, SD deferred)");
#endif
  tft.setScanlines(settings().scanlines);
  vaultSetAmber(settings().amber);
  setBrightness(brightnessPwm(settings().brightness));

#if HAS_PCF8574_BUTTONS
  if (!initPcf8574Buttons()) {
    Serial.println("PCF8574 buttons unavailable");
  }
#elif HAS_GPIO_BUTTONS
  initGpioButtons();
  Serial.println("[buttons] direct GPIO buttons enabled");
#else
  Serial.println("PCF8574 buttons disabled for this board");
#endif

#if BOARD_HAS_ESP32S3
  ensureBleStackReady();
#else
  // Classic ESP32: defer NimBLE; also skip boot-time WiFi scan task (heap/WDT).
  Serial.println("[boot] BLE/WiFi-bg deferred (classic ESP32)");
#endif

#if FEATURE_BLE_DUCKY
  Ducky::setup();
#endif

#if BOARD_HAS_ESP32S3
  WifiScan::startBackgroundScanner();
  BleScan::startBackgroundScanner();
  startStatusBarTask();
#else
  // Keep boot lightweight on ESP32 — status bar updates from loop() instead.
#endif

  menu_initialized = false;
  currentBatteryVoltage = readBatteryVoltage();
  displayMenu();
  drawStatusBar(currentBatteryVoltage, false);

  setupTouchscreen();

  last_interaction_time = millis();
  Serial.println("[boot] ready");
}

void loop() {
  applyThemeToPalette(settings().theme);
  handleButtons();
  updateStatusBar();

  // Keep the home screen readouts live: the background scanner and battery
  // change without any navigation. Unchanged values are not repainted.
  static unsigned long lastHomeRefresh = 0;
  if (menu_initialized && !in_sub_menu && !feature_active &&
      millis() - lastHomeRefresh >= 1000) {
    lastHomeRefresh = millis();
    vaultDrawHome(home_tab_index, last_menu_index, false);
  }
}
