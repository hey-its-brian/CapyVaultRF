#pragma once

/* VaultRF on the 2.8" CYD (ESP32-2432S028R): module pin map.
 *
 *   Built in:   ILI9341 display, XPT2046 touch, SD slot
 *   Fitted:     1x CC1101, 2x nRF24L01(+)
 *   Optional:   GPS (receive only)
 *   No pin for: a third nRF24, PN532 RFID/NFC, IR alongside the radios
 *
 * The CYD's connectors bring out only GPIO 22, 27 and 35. The rest of this
 * map uses pins the board gives to parts VaultRF does not use, reached by
 * soldering to the ESP32 module's pads or to the part itself:
 *
 *   GPIO 4, 16, 17   RGB LED (red, green, blue), lit when the pin is low
 *   GPIO 26          speaker amplifier input
 *   GPIO 34          light sensor (input only)
 *   GPIO 18, 19, 23  the SD slot's SPI bus, shared with the radios
 *
 * Lines that rest high (the three chip selects) sit on the LED pins, so the
 * LED stays dark and flickers when that chip is being talked to: red for the
 * CC1101, blue for nRF24 #1, green for nRF24 #2. Lines that rest low (the
 * nRF24 CE lines) are kept off the LED, which would otherwise stay lit.
 *
 * Nothing here may use GPIO 25: it is the touch chip's clock. The firmware
 * drives every chip select in this file high whenever it mounts the SD card,
 * so a chip select on GPIO 25 stops touch from working.
 *
 * Every define below is picked up by the #ifndef guards in shared.h.
 * The TFT pins live in Libraries/User_Setup_cyd.h (TFT_eSPI).
 * Full wiring table: CYD/WIRING.md
 */

/* ---------------- Touch (built in: CLK 25, MOSI 32, MISO 39, CS 33, IRQ 36) ---------------- */
// The display has one of the ESP32's two SPI peripherals, and the SD slot and
// the radios have the other. The touch chip, on a third set of pins, is read
// by toggling those pins in software.
#define TOUCH_SOFT_SPI 1

/* ---------------- CC1101 (shares the SD bus: SCK 18, MISO 19, MOSI 23) ---------------- */
#define CC1101_CS     4     // RGB LED red
#define SUBGHZ_TX_PIN 22    // CC1101 GDO0 (data into the radio), on CN1 and P3
#define SUBGHZ_RX_PIN 35    // CC1101 GDO2 (data out of the radio), input-only GPIO, on P3
#define TX_PIN SUBGHZ_TX_PIN
#define RX_PIN SUBGHZ_RX_PIN

/* ---------------- nRF24L01 x2 (same bus) ---------------- */
#define CE_PIN_1   27    // on CN1
#define CSN_PIN_1  17    // RGB LED blue
#define CE_PIN_2   26    // speaker amplifier input
#define CSN_PIN_2  16    // RGB LED green

// There is no third nRF24. Its pins point at nRF24 #2, so the tools that use
// "radio 3" on other boards (Scanner, ESB, MouseJack) run on nRF24 #2 here,
// and the three-radio tools address that module twice.
#define CE_PIN_3   CE_PIN_2
#define CSN_PIN_3  CSN_PIN_2

/* ---------------- GPS (UART2, receive only) ---------------- */
// The light sensor shares this pin. A GPS module's TX output overrides it.
#define GPS_UART_RX  34    // GPS module TX
#define GPS_UART_TX  -1    // the firmware never writes to the GPS

/* ---------------- Not fitted in this loadout ---------------- */
// PN532: no output pin is left for its chip select. With -1 the RFID tools
// drive no chip select; they find no PN532 and stop there.
#define PN532_SS   -1

// IR: no pins are left with the radios fitted. If an IR tool is opened
// anyway, its receive pin only listens (GPIO 35) and its send pin pulses an
// nRF24 CE line, which does nothing while no 2.4 GHz tool is running.
#define IR_RX_PIN  35
#define IR_TX_PIN  26
