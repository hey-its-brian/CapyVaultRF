#pragma once

/* VaultRF Capy build on an ESP32-S3-DevKitC-1 style board (N16R8).
 *
 *   Fitted now:  ILI9341 2.8"/3.2" SPI TFT (240x320) with XPT2046 touch + SD
 *                3x nRF24L01(+), 1x CC1101, 5 buttons (optional)
 *   Reserved:    IR receiver + IR LED, GPS (RX only), PN532 RFID/NFC
 *
 * Why not the VaultRF v1 board map: that board puts the display on GPIO 35/36/37, which an
 * N16R8 module uses internally for its octal PSRAM, and several of its pins
 * double up (IR on nRF24 #3, GPS and RFID on the CC1101 chip select).
 * This map keeps the VaultRF v1 pins that are free of conflicts and moves the rest,
 * so everything can be fitted at the same time.
 *
 * Pins deliberately left alone: 0 (BOOT), 19/20 (native USB), 43/44 (UART
 * USB port), 35/36/37 (PSRAM).
 *
 * Two SPI buses:
 *   HSPI  display + touch                 SCK 40, MOSI 41, MISO 42 (touch only)
 *   FSPI  SD + 3x nRF24 + CC1101 + PN532  SCK 12, MISO 13, MOSI 11
 *
 * Every define below is picked up by the #ifndef guards in shared.h.
 * The TFT pins themselves live in Libraries/User_Setup_capy_s3.h (TFT_eSPI).
 * Full wiring table: Capy/WIRING-S3.md
 */

#define ESP32DIV_BOARD_NAME "Capy S3"
#define TOUCH_PROFILE_ID    "ESP32_DIV_CAPY_S3"

/* ---------------- Display (HSPI, see User_Setup_capy_s3.h) ---------------- */
#define TFT_ROTATION   0
#define BACKLIGHT_PIN  -1   // TFT LED is hard-wired to 3V3; brightness setting has no effect

/* ---------------- Touch (XPT2046 on the display bus) ---------------- */
// The XPT2046 shares SCK/MOSI with the TFT and is driven through TFT_eSPI's
// own SPIClass instance, so it needs only a chip select and a MISO line.
#define TOUCH_USES_TFT_SPI_INSTANCE 1
#define XPT2046_CS    18
#define XPT2046_CLK   40    // same wire as TFT SCK
#define XPT2046_MOSI  41    // same wire as TFT SDI (MOSI)
#define XPT2046_MISO  42    // T_DO only; leave TFT SDO (MISO) unconnected
#define XPT2046_IRQ   255   // T_IRQ not connected (pressure is polled)
#define TOUCH_ROTATION 0

// Raw XPT2046 range in the firmware's own axes (the self-test's live readout
// runs X the other way). Tools > Touch Calibrate shows its result for a moment
// as X:[X_MIN..X_MAX] Y:[Y_MAX..Y_MIN]: the Y pair would go in here reversed.
// A saved calibration overrides these and survives a reflash. To come back to
// these values, erase the flash and delete /config/settings.json from the SD
// card: the copy in that file wins over the flash copy and this header.
// If the pointer is mirrored on one axis, swap that axis' MIN and MAX.
#ifndef TOUCH_X_MIN
#define TOUCH_X_MIN 300
#endif
#ifndef TOUCH_X_MAX
#define TOUCH_X_MAX 3800
#endif
#ifndef TOUCH_Y_MIN
#define TOUCH_Y_MIN 300
#endif
#ifndef TOUCH_Y_MAX
#define TOUCH_Y_MAX 3800
#endif

/* ---------------- SD card (FSPI, same pins as VaultRF v1) ---------------- */
#define SD_SCLK   12
#define SD_MISO   13
#define SD_MOSI   11
#define SD_CS     10
#define SD_CS_PIN 10
// No SD_CD: the TFT module's card slot has no card-detect switch.

/* ---------------- CC1101 (FSPI) ---------------- */
#define CC1101_SCK   12
#define CC1101_MISO  13
#define CC1101_MOSI  11
#define CC1101_CS    5
#define SUBGHZ_TX_PIN 6     // CC1101 GDO0 (data into the radio)
#define SUBGHZ_RX_PIN 7     // CC1101 GDO2 (data out of the radio)
#define TX_PIN SUBGHZ_TX_PIN
#define RX_PIN SUBGHZ_RX_PIN

/* ---------------- nRF24L01 x3 (FSPI) ---------------- */
#define CE_PIN_1   15
#define CSN_PIN_1  4
#define CE_PIN_2   47
#define CSN_PIN_2  21
#define CE_PIN_3   14
#define CSN_PIN_3  9
#define NRF24_SPI_SCK   12
#define NRF24_SPI_MISO  13
#define NRF24_SPI_MOSI  11
#define NRF24_SPI_SS    CSN_PIN_1
// Jumper wires and five devices on one bus: stay under the nRF24L01+'s
// 10 MHz limit. 8 MHz is an exact divider of the 80 MHz bus clock.
#define NRF24_RF24_SPI_HZ 8000000

/* ---------------- Buttons (optional, direct to GPIO) ---------------- */
// Each button connects its GPIO to GND; the internal pull-ups are used, so
// no resistors are needed and unwired buttons simply read as "not pressed".
// Four of them sit on boot strap / LED pins. That is safe here because a
// button can only pull its pin LOW, which is the level those straps want.
#define HAS_GPIO_BUTTONS 1
#define BTN_GPIO_SELECT  8
#define BTN_GPIO_UP      3
#define BTN_GPIO_DOWN    46
#define BTN_GPIO_LEFT    45
#define BTN_GPIO_RIGHT   48   // also the RGB LED data pin on v1.0 layout boards; the LED stays dark

/* ---------------- Reserved for expansion ---------------- */
// These pins are set aside so the modules can be added later with no
// firmware change. Until then, opening the IR, GPS or RFID menus is
// harmless: they just find nothing.
#define IR_RX_PIN  38
#define IR_TX_PIN  39

// GPS: module TX to GPIO 2. The firmware never writes to the GPS, so no
// ESP-to-GPS wire is needed. Keep RX explicit: if both pins were -1 the
// core would fall back to UART2's default pins.
#define GPS_UART_RX  2
#define GPS_UART_TX  -1

// PN532 in SPI mode on the FSPI lines with its own chip select.
#define PN532_SCK   12
#define PN532_MISO  13
#define PN532_MOSI  11
#define PN532_SS    1

/* ---------------- Not available on this build ---------------- */
#define BATTERY_ADC_PIN  -1
#define BUZZER_PIN       -1
