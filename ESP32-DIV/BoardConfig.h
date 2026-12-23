#pragma once

// Select the hardware target by uncommenting exactly one line.
// You can also pass -DBOARD_xxx from your build flags instead; a build flag
// wins over the line below. This fork defaults to the Capy Edition S3 wiring.

#if !defined(BOARD_CAPY_S3) && !defined(BOARD_CAPY) && !defined(BOARD_CYD) && \
    !defined(BOARD_ESP32_DIV_V1) && !defined(BOARD_ESP32_DIV_V2)
#define BOARD_CAPY_S3            // ESP32-S3 DevKitC-1 (N16R8), hand wired
// #define BOARD_CAPY            // ESP32-WROOM-32U DevKit, hand wired
// #define BOARD_CYD
// #define BOARD_ESP32_DIV_V1
// #define BOARD_ESP32_DIV_V2
#endif

// Set to 0 to hide the on-screen touch nav bar (5 footer buttons).
// Touch button input will still work when this is disabled.
#define TOUCH_BUTTON_CUE_ENABLED 1

// Optional fixed PCF8574 I2C address (0x20-0x27). Leave commented for auto-detect.
//#define pcf_ADDR 0x20

// Optional per-board touch calibration overrides (raw XPT2046 ADC range).
// CYD defaults (portrait): X 200..3700, Y 240..3800; run Touch Calibrate if needed.
//#define TOUCH_X_MIN 200
//#define TOUCH_X_MAX 3700
//#define TOUCH_Y_MIN 240
//#define TOUCH_Y_MAX 3800

#if defined(BOARD_CAPY_S3)
#include "BoardCapyS3.h"
#elif defined(BOARD_CAPY)
#include "BoardCapy.h"
#endif
