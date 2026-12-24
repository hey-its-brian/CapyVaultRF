#pragma once

/* VaultRF Capy build: hand-wired ESP32-WROOM-32U DevKit build.
 *
 *   Fitted now:  ILI9341 2.8"/3.2" SPI TFT (240x320) with XPT2046 touch + SD
 *                3x nRF24L01(+), 1x CC1101
 *   Reserved:    IR receiver + IR LED, GPS (RX only), PN532 RFID/NFC
 *
 * The ESP32-DIV V1 pin map (a board VaultRF does not support) assumes
 * swappable shields, so its nRF24 and CC1101 pins overlap (26/27/16) and
 * nRF24 #1 CSN lands on the SD chip select (5).
 * This map gives every chip select its own GPIO so all four radios, the SD
 * card and the three expansion modules can be fitted at the same time.
 *
 * That uses every usable GPIO on the module, so two things are given up:
 *   - no backlight dimming: the TFT LED pin is wired straight to 3V3
 *   - no physical buttons: control is touch only (the on-screen nav bar)
 *
 * Two SPI buses:
 *   HSPI  display + touch                 SCK 14, MOSI 13, MISO 39 (touch only)
 *   VSPI  SD + 3x nRF24 + CC1101 + PN532  SCK 18, MISO 19, MOSI 23
 *
 * Every define below is picked up by the #ifndef guards in shared.h.
 * The TFT pins themselves live in Libraries/User_Setup_capy.h (TFT_eSPI).
 * Full wiring table: Capy/WIRING-ESP32U.md
 */

#define ESP32DIV_BOARD_NAME "Capy ESP32U"
#define TOUCH_PROFILE_ID    "ESP32_DIV_CAPY"

/* ---------------- Display (HSPI, see User_Setup_capy.h) ---------------- */
#define TFT_ROTATION   0
#define BACKLIGHT_PIN  -1   // TFT LED is hard-wired to 3V3; brightness setting has no effect

/* ---------------- Touch (XPT2046 on the display bus) ---------------- */
// The XPT2046 shares SCK/MOSI with the TFT and is driven through TFT_eSPI's
// own SPIClass instance, so it needs only a chip select and a MISO line.
#define TOUCH_USES_TFT_SPI_INSTANCE 1
#define XPT2046_CS    33
#define XPT2046_CLK   14    // same wire as TFT SCK
#define XPT2046_MOSI  13    // same wire as TFT SDI (MOSI)
#define XPT2046_MISO  39    // T_DO only; leave TFT SDO (MISO) unconnected
#define XPT2046_IRQ   255   // T_IRQ not connected (pressure is polled)
#define TOUCH_ROTATION 0

// Raw XPT2046 range in the firmware's own axes (the self-test's live readout
// runs X the other way). Tools > Touch Calibrate overrides these and shows its
// result for a moment as X:[X_MIN..X_MAX] Y:[Y_MAX..Y_MIN]. The result is
// kept in NVS, so it survives reboots (and reflashing) without an SD card:
// erase the flash to come back to these values.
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

/* ---------------- SD card (VSPI) ---------------- */
#define SD_SCLK   18
#define SD_MISO   19
#define SD_MOSI   23
#define SD_CS     5
#define SD_CS_PIN 5

/* ---------------- CC1101 (VSPI) ---------------- */
#define CC1101_SCK   18
#define CC1101_MISO  19
#define CC1101_MOSI  23
#define CC1101_CS    27
#define SUBGHZ_TX_PIN 26    // CC1101 GDO0 (data into the radio)
#define SUBGHZ_RX_PIN 34    // CC1101 GDO2 (data out of the radio, input-only GPIO)
#define TX_PIN SUBGHZ_TX_PIN
#define RX_PIN SUBGHZ_RX_PIN

/* ---------------- nRF24L01 x3 (VSPI) ---------------- */
#define CE_PIN_1   16
#define CSN_PIN_1  17
#define CE_PIN_2   4
#define CSN_PIN_2  25
#define CE_PIN_3   21
#define CSN_PIN_3  22

/* ---------------- Reserved for expansion ---------------- */
// These pins are set aside so the modules can be added later with no
// firmware change. Until then, opening the IR, GPS or RFID menus is
// harmless: they just find nothing.

// IR: receiver OUT on 35 (input-only GPIO), IR LED driver on 12.
// GPIO 12 is a boot strap pin and must not be pulled HIGH during reset, so
// drive the LED through an NPN/N-MOSFET stage (or LED + resistor to GND),
// never through anything with a pull-up on its input.
#define IR_RX_PIN  35
#define IR_TX_PIN  12

// GPS: module TX to GPIO 36 (input-only GPIO). The firmware never writes to
// the GPS, so no ESP-to-GPS wire is needed. Keep RX explicit: if both pins
// were -1 the core would fall back to UART2's defaults, 16/17 (nRF24 #1).
#define GPS_UART_RX  36
#define GPS_UART_TX  -1

// PN532 in SPI mode on the VSPI lines with its own chip select.
#define PN532_SCK   18
#define PN532_MISO  19
#define PN532_MOSI  23
#define PN532_SS    32

/* ---------------- Not available on this build ---------------- */
#define BATTERY_ADC_PIN  -1   // no ADC pin left for a battery divider
#define BUZZER_PIN       -1
