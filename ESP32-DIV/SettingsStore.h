#pragma once

#include <Arduino.h>
#include "shared.h"

#ifndef SETTINGS_PATH
#define SETTINGS_PATH "/config/settings.json"
#endif

struct AppSettings {

  // Backlight in percent, BRIGHTNESS_MIN..100. See brightnessPwm().
  uint8_t  brightness = 50;
  Theme    theme      = Theme::Vault;
  uint8_t  accentColor = 0;

  bool     scanlines  = true;
  // Phosphor colour: green when false, amber when true.
  bool     amber      = false;
  // Clock screen: 24 hour when false, 12 hour when true.
  bool     clock12h   = false;

  bool     neopixelEnabled = false;

  bool     autoWifiScan    = true;
  bool     autoBleScan     = true;

  uint16_t touchXMin = TOUCH_X_MIN;
  uint16_t touchXMax = TOUCH_X_MAX;
  uint16_t touchYMin = TOUCH_Y_MIN;
  uint16_t touchYMax = TOUCH_Y_MAX;

};

AppSettings& settings();

// Lowest backlight setting. Zero would leave a dark panel with no way back.
constexpr uint8_t BRIGHTNESS_MIN = 1;

// Backlight PWM duty (0..255) for a brightness percentage.
inline uint8_t brightnessPwm(uint8_t pct) {
  if (pct < BRIGHTNESS_MIN) pct = BRIGHTNESS_MIN;
  if (pct > 100) pct = 100;
  return (uint8_t)((pct * 255 + 50) / 100);
}

// Reads the display and switch settings kept in NVS. They need no SD card, so
// this can run before the splash screen. Returns false if none are stored.
bool settingsLoadPrefs();

const char* settingsBoardProfileId();
void settingsApplyBoardTouchDefaults();
bool settingsLoad();
/** Saves to NVS and, when a card is mounted, to settings.json. True if either worked. */
bool settingsSave();
/** Saves settings and also keeps the touch calibration in NVS (works with no SD card). */
bool settingsSaveTouchCalibration();
/** False for raw limits no working panel gives: a value past the XPT2046's 12
 *  bits, or an axis spanning under 1000 counts (a panel spans about 3500).
 *  Such a calibration maps every touch off screen. */
bool settingsTouchCalibrationOk(uint16_t xMin, uint16_t xMax, uint16_t yMin, uint16_t yMax);
