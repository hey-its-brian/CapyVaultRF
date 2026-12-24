#include "SettingsStore.h"
#include "Touchscreen.h"
#include <TFT_eSPI.h>
#include "driver/gpio.h"
#include "VaultTFT.h"

extern VaultTFT tft;

#if defined(BOARD_CYD)
// Dedicated VSPI bus for XPT2046 — must not share HSPI with TFT_eSPI on classic ESP32.
SPIClass touchscreenSPI = SPIClass(VSPI);
#else
SPIClass touchscreenSPI = SPIClass(HSPI);
#endif

#ifndef XPT2046_IRQ
#define XPT2046_IRQ 255
#endif

XPT2046_Touchscreen ts(XPT2046_CS, XPT2046_IRQ);
bool feature_active = false;

static bool s_touchInitialized = false;

#ifndef TOUCH_ROTATION
#if defined(BOARD_VAULTRF_V1)
#define TOUCH_ROTATION 0
#else
#define TOUCH_ROTATION TFT_ROTATION
#endif
#endif

#if TOUCH_SHARES_TFT_SPI
static void applyTouchRotation(int16_t rawX, int16_t rawY, int16_t& x, int16_t& y) {
  switch (TOUCH_ROTATION) {
    case 0: x = 4095 - rawY; y = rawX; break;
    case 1: x = rawX; y = rawY; break;
    case 2: x = rawY; y = 4095 - rawX; break;
    default: x = 4095 - rawX; y = 4095 - rawY; break;
  }
}

static bool readSharedTouchSample(int16_t& x, int16_t& y, int16_t& z, uint16_t zThresh) {
  if (!s_touchInitialized) {
    return false;
  }

  tft.endWrite();
  z = (int16_t)tft.getTouchRawZ();
  if (z < (int16_t)zThresh) {
    x = 0;
    y = 0;
    return false;
  }

  uint16_t rawX = 0;
  uint16_t rawY = 0;
  tft.getTouchRaw(&rawX, &rawY);
  applyTouchRotation((int16_t)rawX, (int16_t)rawY, x, y);
  return true;
}
#endif

static void ensureTouchSpiReady() {
#if TOUCH_USES_TFT_SPI_INSTANCE
  // Touch rides on the TFT's bus: tft.init() already started it. Close any
  // open TFT write so TFT CS is released before the XPT2046 is selected.
  tft.endWrite();
#elif !TOUCH_SHARES_TFT_SPI
  touchscreenSPI.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
#endif
}

static bool touchSampleOk(uint16_t zThresh, int16_t& rawX, int16_t& rawY) {
#if TOUCH_SHARES_TFT_SPI
  int16_t z = 0;
  return readSharedTouchSample(rawX, rawY, z, zThresh);
#else
  ensureTouchSpiReady();
#if defined(XPT2046_IRQ) && (XPT2046_IRQ < 255)
  if (!ts.tirqTouched()) {
    return false;
  }
#endif
  if (!ts.touched()) {
    return false;
  }
  TS_Point p = ts.getPoint();
  if (p.z < (int16_t)zThresh) {
    return false;
  }
  // A press always reads Z1 below Z2, which keeps z under 4095, and gives
  // 12-bit coordinates. A MISO line resting at either level (T_DO open, or
  // no chip answering) reads z = 4095: taken as a touch, that is a press
  // that never ends.
  if (p.z >= 4095 || p.x < 0 || p.x > 4095 || p.y < 0 || p.y > 4095) {
    return false;
  }
  rawX = p.x;
  rawY = p.y;
  return true;
#endif
}

void setupTouchscreen() {
  if (s_touchInitialized) {
    return;
  }

#if TOUCH_SHARES_TFT_SPI
  pinMode(XPT2046_CS, OUTPUT);
  digitalWrite(XPT2046_CS, HIGH);
#else
  ensureTouchSpiReady();
#if TOUCH_USES_TFT_SPI_INSTANCE
  ts.begin(TFT_eSPI::getSPIinstance());
#if XPT2046_MISO < 34 || BOARD_HAS_ESP32S3
  // With T_DO not wired the pin would float and read noise. Pulled up it
  // reads all ones, which touchSampleOk() rejects. GPIO 34 to 39 of the
  // classic ESP32 have no pull-up.
  gpio_pullup_en((gpio_num_t)XPT2046_MISO);
#endif
#else
  ts.begin(touchscreenSPI);
#endif
  ts.setRotation(TOUCH_ROTATION);
#endif

  s_touchInitialized = true;
}

extern XPT2046_Touchscreen ts;

bool isTouchDown(uint16_t zThresh) {
  int16_t x = 0;
  int16_t y = 0;
  return touchSampleOk(zThresh, x, y);
}

bool isTouchDownDismiss(uint16_t zThresh) {
  return isTouchDown(zThresh);
}

bool readTouchRawXY(int16_t& x, int16_t& y, uint16_t zThresh) {
  return touchSampleOk(zThresh, x, y);
}

static void mapTouchToScreen(int16_t rawX, int16_t rawY, int& x, int& y) {
  auto& s = settings();
#if defined(BOARD_CYD)
  // Same axis order as the RNT CYD touch test (no inverted Y).
  x = ::map(rawX, s.touchXMin, s.touchXMax, 0, TFT_WIDTH - 1);
  y = ::map(rawY, s.touchYMin, s.touchYMax, 0, TFT_HEIGHT - 1);
#else
  x = ::map(rawX, s.touchXMin, s.touchXMax, 0, TFT_WIDTH - 1);
  y = ::map(rawY, s.touchYMax, s.touchYMin, 0, TFT_HEIGHT - 1);
#endif
}

bool readTouchXY(int& x, int& y) {
  int16_t rawX = 0;
  int16_t rawY = 0;
  if (!touchSampleOk(200, rawX, rawY)) {
    return false;
  }
  mapTouchToScreen(rawX, rawY, x, y);
  return true;
}

bool readTouchXYDismiss(int& x, int& y) {
  int16_t rawX = 0;
  int16_t rawY = 0;
  if (!touchSampleOk(120, rawX, rawY)) {
    return false;
  }
  mapTouchToScreen(rawX, rawY, x, y);
  return true;
}
