#include <ArduinoJson.h>
#include <SD.h>
#include <Preferences.h>
#include "SettingsStore.h"
#include "utils.h"


static AppSettings g_settings;
AppSettings& settings() { return g_settings; }

static const AccentOption kAccentPresets[] = {
  {"Orange", 0xFBE4},
  {"Green",  0xB721},
  {"Red",    0xF800},
  {"Cyan",   0x07FF},
  {"Purple", 0xF81F},
  {"Yellow", 0xFFE0},
  {"White",  0xFFFF},
};

uint8_t accentPresetClamp(uint8_t preset) {
  if (preset >= ACCENT_PRESET_COUNT) return 0;
  return preset;
}

uint16_t accentColor565(uint8_t preset) {
  return kAccentPresets[accentPresetClamp(preset)].color565;
}

const char* accentPresetName(uint8_t preset) {
  return kAccentPresets[accentPresetClamp(preset)].name;
}

const char* settingsBoardProfileId() {
  return TOUCH_PROFILE_ID;
}

/* Touch calibration is mirrored in NVS so it does not depend on the SD card:
 * classic ESP32 boards never read settings.json at boot (the SD mount is
 * deferred there), and any board can be run with no card inserted. It is
 * tagged with the board's touch profile so a calibration from different
 * hardware is ignored. A calibration found in settings.json still wins. */
static const char* const kTouchNvsNamespace = "divtouch";

static bool touchNvsLoad(AppSettings& s) {
  Preferences prefs;
  if (!prefs.begin(kTouchNvsNamespace, true)) {
    return false;
  }
  const bool ok = prefs.isKey("xMin") && prefs.isKey("xMax") &&
                  prefs.isKey("yMin") && prefs.isKey("yMax") &&
                  prefs.getString("board", "") == TOUCH_PROFILE_ID;
  if (ok) {
    s.touchXMin = prefs.getUShort("xMin", s.touchXMin);
    s.touchXMax = prefs.getUShort("xMax", s.touchXMax);
    s.touchYMin = prefs.getUShort("yMin", s.touchYMin);
    s.touchYMax = prefs.getUShort("yMax", s.touchYMax);
  }
  prefs.end();
  return ok;
}

static bool touchNvsSave(const AppSettings& s) {
  Preferences prefs;
  if (!prefs.begin(kTouchNvsNamespace, false)) {
    return false;
  }
  bool ok = prefs.putString("board", TOUCH_PROFILE_ID) > 0;
  ok = prefs.putUShort("xMin", s.touchXMin) > 0 && ok;
  ok = prefs.putUShort("xMax", s.touchXMax) > 0 && ok;
  ok = prefs.putUShort("yMin", s.touchYMin) > 0 && ok;
  ok = prefs.putUShort("yMax", s.touchYMax) > 0 && ok;
  prefs.end();
  return ok;
}

void settingsApplyBoardTouchDefaults() {
  auto& s = g_settings;
  s.touchXMin = TOUCH_X_MIN;
  s.touchXMax = TOUCH_X_MAX;
  s.touchYMin = TOUCH_Y_MIN;
  s.touchYMax = TOUCH_Y_MAX;
  touchNvsLoad(s);
}

bool settingsSaveTouchCalibration() {
  bool ok = settingsSave();
  // NVS alone is enough: calibration must work on a build with no SD card in.
  ok = touchNvsSave(g_settings) || ok;
  return ok;
}

static bool settingsTouchSavedForBoard(const StaticJsonDocument<512>& doc) {
  JsonObjectConst touch = doc["touch"];
  if (touch.isNull()) {
    return false;
  }
  if (!touch["xMin"].is<uint16_t>() || !touch["xMax"].is<uint16_t>() ||
      !touch["yMin"].is<uint16_t>() || !touch["yMax"].is<uint16_t>()) {
    return false;
  }
  const char* savedBoard = doc["board"] | "";
  if (savedBoard[0] == '\0') {
    return true;
  }
  return strcmp(savedBoard, TOUCH_PROFILE_ID) == 0;
}

static bool sd_mounted = false;
static bool mountSD() {

  if (sd_mounted) {
    if (SD.cardType() != CARD_NONE) return true;
    sd_mounted = false;
  }

  sd_mounted = isSDCardAvailable();
  return sd_mounted;
}

static bool ensureDir(const char* dirPath) {
  if (!mountSD()) return false;
  if (!SD.exists(dirPath)) {
    if (SD.mkdir(dirPath)) return true;

    if (dirPath && dirPath[0] == '/') {
      return SD.mkdir(dirPath + 1);
    }
    return false;
  }
  return true;
}

bool settingsLoad() {
  settingsApplyBoardTouchDefaults();
  sdRetryMount();
  if (!mountSD()) return false;
  if (!SD.exists(SETTINGS_PATH)) return true;

  File f = SD.open(SETTINGS_PATH, FILE_READ);
  if (!f) return false;

  StaticJsonDocument<512> doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) return false;

  auto& s = g_settings;
  s.brightness      = doc["brightness"]      | s.brightness;
  const uint8_t theme = doc["theme"] | (uint8_t)s.theme;
  s.theme           = theme > (uint8_t)Theme::Vault ? Theme::Vault : (Theme)theme;
  s.accentColor     = accentPresetClamp(doc["accentColor"] | s.accentColor);
  s.neopixelEnabled = doc["neopixelEnabled"] | s.neopixelEnabled;

  s.autoWifiScan    = doc["autoWifiScan"]    | s.autoWifiScan;
  s.autoBleScan     = doc["autoBleScan"]     | s.autoBleScan;

  if (s.autoWifiScan != s.autoBleScan) {
    bool en = (s.autoWifiScan || s.autoBleScan);
    s.autoWifiScan = en;
    s.autoBleScan  = en;
  }

  if (settingsTouchSavedForBoard(doc)) {
    JsonObjectConst touch = doc["touch"];
    s.touchXMin = touch["xMin"] | s.touchXMin;
    s.touchXMax = touch["xMax"] | s.touchXMax;
    s.touchYMin = touch["yMin"] | s.touchYMin;
    s.touchYMax = touch["yMax"] | s.touchYMax;
  } else {
    settingsApplyBoardTouchDefaults();
  }

  return true;
}

bool settingsSave() {
  sdRetryMount();

  if (!ensureDir("/config")) {
    sd_mounted = false;
    if (!ensureDir("/config")) return false;
  }

  File f = SD.open(SETTINGS_PATH, FILE_WRITE);
  if (!f) {
    sd_mounted = false;
    if (!mountSD()) return false;
    f = SD.open(SETTINGS_PATH, FILE_WRITE);
    if (!f) return false;
  }

  auto& s = g_settings;
  StaticJsonDocument<512> doc;
  doc["board"]           = TOUCH_PROFILE_ID;
  doc["brightness"]      = s.brightness;
  doc["theme"]           = (uint8_t)s.theme;
  doc["accentColor"]     = s.accentColor;
  doc["neopixelEnabled"] = s.neopixelEnabled;

  doc["autoWifiScan"]    = s.autoWifiScan;
  doc["autoBleScan"]     = s.autoBleScan;

  JsonObject t = doc.createNestedObject("touch");
  t["xMin"] = s.touchXMin;
  t["xMax"] = s.touchXMax;
  t["yMin"] = s.touchYMin;
  t["yMax"] = s.touchYMax;

  bool ok = serializeJson(doc, f) > 0;
  f.close();
  return ok;
}
