#include <ArduinoJson.h>
#include <SD.h>
#include <Preferences.h>
#include "SettingsStore.h"
#include "utils.h"


static AppSettings g_settings;
AppSettings& settings() { return g_settings; }

const char* settingsBoardProfileId() {
  return TOUCH_PROFILE_ID;
}

/* Touch calibration is mirrored in NVS so it does not depend on the SD card:
 * classic ESP32 boards never read settings.json at boot (the SD mount is
 * deferred there), and any board can be run with no card inserted. It is
 * tagged with the board's touch profile so a calibration from different
 * hardware is ignored. A calibration found in settings.json still wins. */
static const char* const kTouchNvsNamespace = "divtouch";

bool settingsTouchCalibrationOk(uint16_t xMin, uint16_t xMax, uint16_t yMin, uint16_t yMax) {
  return xMin <= 4095 && xMax <= 4095 && yMin <= 4095 && yMax <= 4095 &&
         abs((int)xMax - (int)xMin) >= 1000 && abs((int)yMax - (int)yMin) >= 1000;
}

static bool touchNvsLoad(AppSettings& s) {
  Preferences prefs;
  if (!prefs.begin(kTouchNvsNamespace, true)) {
    return false;
  }
  bool ok = prefs.isKey("xMin") && prefs.isKey("xMax") &&
            prefs.isKey("yMin") && prefs.isKey("yMax") &&
            prefs.getString("board", "") == TOUCH_PROFILE_ID;
  if (ok) {
    const uint16_t xMin = prefs.getUShort("xMin", 0);
    const uint16_t xMax = prefs.getUShort("xMax", 0);
    const uint16_t yMin = prefs.getUShort("yMin", 0);
    const uint16_t yMax = prefs.getUShort("yMax", 0);
    // A stored calibration that cannot be right is left unused, so the
    // board's own values stay in force.
    ok = settingsTouchCalibrationOk(xMin, xMax, yMin, yMax);
    if (ok) {
      s.touchXMin = xMin;
      s.touchXMax = xMax;
      s.touchYMin = yMin;
      s.touchYMax = yMax;
    }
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

/* The display and switch settings are kept in NVS as well, for the same
 * reason. NVS is the copy that counts: it is written on every save, with or
 * without a card, and read last. settings.json stays as a readable mirror. */
static const char* const kPrefsNvsNamespace = "vaultui";

bool settingsLoadPrefs() {
  Preferences prefs;
  if (!prefs.begin(kPrefsNvsNamespace, true)) {
    return false;
  }
  const bool stored = prefs.isKey("bri");
  if (stored) {
    auto& s = g_settings;
    s.brightness      = constrain(prefs.getUChar("bri", s.brightness), BRIGHTNESS_MIN, 100);
    s.scanlines       = prefs.getBool("scan",  s.scanlines);
    s.amber           = prefs.getBool("amber", s.amber);
    s.clock12h        = prefs.getBool("c12",   s.clock12h);
    s.neopixelEnabled = prefs.getBool("neo",   s.neopixelEnabled);
    s.autoWifiScan    = prefs.getBool("auto",  s.autoWifiScan);
    s.autoBleScan     = s.autoWifiScan;
  }
  prefs.end();
  return stored;
}

static bool prefsNvsSave(const AppSettings& s) {
  Preferences prefs;
  if (!prefs.begin(kPrefsNvsNamespace, false)) {
    return false;
  }
  bool ok = prefs.putUChar("bri", s.brightness) > 0;
  ok = prefs.putBool("scan",  s.scanlines) > 0 && ok;
  ok = prefs.putBool("amber", s.amber) > 0 && ok;
  ok = prefs.putBool("c12",   s.clock12h) > 0 && ok;
  ok = prefs.putBool("neo",   s.neopixelEnabled) > 0 && ok;
  ok = prefs.putBool("auto",  s.autoWifiScan || s.autoBleScan) > 0 && ok;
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
  // Same test as the NVS copy: one that cannot be right counts as not saved.
  if (!settingsTouchCalibrationOk(touch["xMin"], touch["xMax"], touch["yMin"], touch["yMax"])) {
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
  // "brightness" in older files is a 0..255 PWM duty; "brightnessPct" replaced it.
  if (doc["brightnessPct"].is<uint8_t>()) {
    s.brightness = doc["brightnessPct"];
  } else if (doc["brightness"].is<uint8_t>()) {
    s.brightness = (uint8_t)((doc["brightness"].as<uint8_t>() * 100 + 127) / 255);
  }
  s.brightness      = constrain(s.brightness, BRIGHTNESS_MIN, 100);
  // Stored "theme" and "accentColor" are ignored: Vault is the only theme.
  s.neopixelEnabled = doc["neopixelEnabled"] | s.neopixelEnabled;
  s.scanlines       = doc["scanlines"]       | s.scanlines;
  s.amber           = doc["amber"]           | s.amber;
  s.clock12h        = doc["clock12h"]        | s.clock12h;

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

  settingsLoadPrefs();
  return true;
}

static bool settingsSaveToSd();

bool settingsSave() {
  const bool nvsOk = prefsNvsSave(g_settings);
  const bool sdOk  = settingsSaveToSd();
  return nvsOk || sdOk;
}

static bool settingsSaveToSd() {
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
  doc["brightnessPct"]   = s.brightness;
  doc["neopixelEnabled"] = s.neopixelEnabled;
  doc["scanlines"]       = s.scanlines;
  doc["amber"]           = s.amber;
  doc["clock12h"]        = s.clock12h;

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
