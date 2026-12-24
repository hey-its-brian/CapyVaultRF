#include "SettingsStore.h"
#include "Touchscreen.h"
#include <TFT_eSPI.h>
#include "driver/gpio.h"
#include "VaultTFT.h"

extern VaultTFT tft;

#ifndef XPT2046_IRQ
#define XPT2046_IRQ 255
#endif

#if !TOUCH_SOFT_SPI
SPIClass touchscreenSPI = SPIClass(HSPI);
XPT2046_Touchscreen ts(XPT2046_CS, XPT2046_IRQ);
#endif
bool feature_active = false;

static bool s_touchInitialized = false;

#ifndef TOUCH_ROTATION
#if defined(BOARD_VAULTRF_V1)
#define TOUCH_ROTATION 0
#else
#define TOUCH_ROTATION TFT_ROTATION
#endif
#endif

#if TOUCH_SHARES_TFT_SPI || TOUCH_SOFT_SPI
static void applyTouchRotation(int16_t rawX, int16_t rawY, int16_t& x, int16_t& y) {
  switch (TOUCH_ROTATION) {
    case 0: x = 4095 - rawY; y = rawX; break;
    case 1: x = rawX; y = rawY; break;
    case 2: x = rawY; y = 4095 - rawX; break;
    default: x = 4095 - rawX; y = 4095 - rawY; break;
  }
}
#endif

#if TOUCH_SHARES_TFT_SPI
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

#if TOUCH_SOFT_SPI
/* XPT2046 read by toggling GPIOs, with no SPI peripheral behind it.
 *
 * The CYD wires the display, the touch chip and the SD slot to three separate
 * sets of pins, and a classic ESP32 has two SPI peripherals to give them. The
 * display has HSPI. The SD slot and the radios have VSPI, through the global
 * SPI object. A second SPIClass(VSPI) for touch is the same peripheral, and a
 * peripheral listens on one MISO pin: the first SPI.begin() for a radio or
 * the SD card moves it from the touch chip's pin to theirs, and every touch
 * read after that is all ones.
 *
 * The bytes sent, the averaging and the rotation follow the
 * XPT2046_Touchscreen library, so raw values and saved calibration match the
 * boards that use it. */

// A touch must reach this pressure before the position is measured.
static const int16_t kSoftTouchZMin = 400;
// A good sample is reused for this long, as the library does.
static const uint32_t kSoftTouchHoldMs = 3;
// Shortest half clock period. The chip samples the panel over three clock
// periods and wants 1.5 us for it. With the GPIO calls a bit takes about
// 5 us, and a whole touch read about 0.7 ms.
static const uint32_t kSoftTouchHalfClockUs = 1;

static int16_t s_softRawX = 0;
static int16_t s_softRawY = 0;
static int16_t s_softRawZ = 0;
static uint32_t s_softGoodMs = 0;

// SPI mode 0, most significant bit first.
static uint16_t softTouchTransfer(uint16_t out, uint8_t bits) {
  uint16_t in = 0;
  for (int8_t i = (int8_t)bits - 1; i >= 0; --i) {
    digitalWrite(XPT2046_MOSI, (out >> i) & 1);
    delayMicroseconds(kSoftTouchHalfClockUs);
    digitalWrite(XPT2046_CLK, HIGH);
    in = (uint16_t)((in << 1) | (digitalRead(XPT2046_MISO) ? 1 : 0));
    delayMicroseconds(kSoftTouchHalfClockUs);
    digitalWrite(XPT2046_CLK, LOW);
  }
  return in;
}

// Each answer arrives while the next command goes out, in the top 12 of 16 bits.
static int16_t softTouchNext(uint8_t nextCommand) {
  return (int16_t)(softTouchTransfer(nextCommand, 16) >> 3);
}

static int16_t softTouchBestTwoAvg(int16_t a, int16_t b, int16_t c) {
  const int16_t dab = abs(a - b);
  const int16_t dac = abs(a - c);
  const int16_t dbc = abs(b - c);
  if (dab <= dac && dab <= dbc) return (a + b) >> 1;
  if (dac <= dab && dac <= dbc) return (a + c) >> 1;
  return (b + c) >> 1;
}

/** One conversion sequence. Sets s_softRawZ to 0 when nothing is pressed. */
static void softTouchUpdate() {
  const uint32_t now = millis();
  if (s_softRawZ > 0 && (now - s_softGoodMs) < kSoftTouchHoldMs) {
    return;
  }

  int16_t d[6] = {0, 0, 0, 0, 0, 0};
  digitalWrite(XPT2046_CS, LOW);
  softTouchTransfer(0xB1, 8);               // ask for Z1
  const int16_t z1 = softTouchNext(0xC1);   // Z1 in, ask for Z2
  const int16_t z2 = softTouchNext(0x91);   // Z2 in, ask for a position
  int z = z1 + 4095 - z2;
  if (z >= kSoftTouchZMin) {
    softTouchNext(0x91);                    // the first position is noisy: drop it
    d[0] = softTouchNext(0xD1);
    d[1] = softTouchNext(0x91);
    d[2] = softTouchNext(0xD1);
    d[3] = softTouchNext(0x91);
  }
  // 0xD0 ends with the chip powered down and its pen interrupt output on.
  d[4] = softTouchNext(0xD0);
  d[5] = softTouchNext(0);
  digitalWrite(XPT2046_CS, HIGH);

  if (z < kSoftTouchZMin) {
    s_softRawZ = 0;
    return;
  }
  const int16_t x = softTouchBestTwoAvg(d[0], d[2], d[4]);
  const int16_t y = softTouchBestTwoAvg(d[1], d[3], d[5]);
  applyTouchRotation(x, y, s_softRawX, s_softRawY);
  s_softRawZ = (int16_t)z;
  s_softGoodMs = now;
}

static void softTouchBegin() {
  pinMode(XPT2046_CS, OUTPUT);
  digitalWrite(XPT2046_CS, HIGH);
  pinMode(XPT2046_CLK, OUTPUT);
  digitalWrite(XPT2046_CLK, LOW);
  pinMode(XPT2046_MOSI, OUTPUT);
  digitalWrite(XPT2046_MOSI, LOW);
  pinMode(XPT2046_MISO, INPUT);
#if XPT2046_IRQ < 255
  pinMode(XPT2046_IRQ, INPUT);
#endif
  // A reset in the middle of a read can leave the chip with its pen interrupt
  // output off. One whole sequence turns it back on.
  softTouchUpdate();
  s_softRawZ = 0;
}
#endif

static void ensureTouchSpiReady() {
#if TOUCH_USES_TFT_SPI_INSTANCE
  // Touch rides on the TFT's bus: tft.init() already started it. Close any
  // open TFT write so TFT CS is released before the XPT2046 is selected.
  tft.endWrite();
#elif !TOUCH_SHARES_TFT_SPI && !TOUCH_SOFT_SPI
  touchscreenSPI.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
#endif
}

static bool touchSampleOk(uint16_t zThresh, int16_t& rawX, int16_t& rawY) {
#if TOUCH_SHARES_TFT_SPI
  int16_t z = 0;
  return readSharedTouchSample(rawX, rawY, z, zThresh);
#else
#if TOUCH_SOFT_SPI
#if XPT2046_IRQ < 255
  // The chip holds its pen interrupt line low for as long as the panel is
  // pressed. A sample still being reused is handed out without asking.
  if (s_softRawZ == 0 && digitalRead(XPT2046_IRQ) != LOW) {
    return false;
  }
#endif
  softTouchUpdate();
  struct { int16_t x, y, z; } p = {s_softRawX, s_softRawY, s_softRawZ};
  if (p.z == 0) {
    return false;
  }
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
#endif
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
#elif TOUCH_SOFT_SPI
  softTouchBegin();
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
