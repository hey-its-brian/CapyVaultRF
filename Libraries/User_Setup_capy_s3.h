// TFT_eSPI setup for the ESP32-DIV Capy Edition on an ESP32-S3 DevKitC-1 (N16R8).
//
// PlatformIO: nothing to do, the capy_s3 env force-includes this file.
// Arduino IDE: copy this file over TFT_eSPI/User_Setup.h.
//
// Pins must match ESP32-DIV/BoardCapyS3.h and Capy/WIRING-S3.md.

#define USER_SETUP_INFO "ESP32-DIV Capy S3"

// ---- Panel driver: pick ONE ----
// Red 2.8" and 3.2" 240x320 SPI touch modules are almost always ILI9341.
#define ILI9341_DRIVER
// If the image is mirrored, garbled or has swapped colours, the panel is
// probably an ST7789. Comment out ILI9341_DRIVER above and enable these:
//#define ST7789_DRIVER
//#define TFT_RGB_ORDER TFT_BGR
//#define TFT_INVERSION_OFF     // or TFT_INVERSION_ON if colours look negative

#define TFT_WIDTH  240
#define TFT_HEIGHT 320

// ---- Display bus (HSPI) ----
#define TFT_MOSI 41   // TFT SDI(MOSI) and touch T_DIN
#define TFT_SCLK 40   // TFT SCK and touch T_CLK
#define TFT_MISO 42   // touch T_DO only. Leave TFT SDO(MISO) unconnected.
#define TFT_CS   17
#define TFT_DC   16
#define TFT_RST  -1   // TFT RESET is wired to the board RST pin

// No TFT_BL: the TFT LED pin is wired straight to 3V3 (always on) so its
// GPIO can serve the expansion modules instead.

#define TOUCH_CS 18   // keeps the XPT2046 deselected while the TFT initialises

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_GFXFF
#define SMOOTH_FONT

// 27 MHz is safe on jumper wires. Raise to 40000000 once the build is on a
// PCB or short soldered leads and the picture is stable.
#define SPI_FREQUENCY       27000000
#define SPI_READ_FREQUENCY  20000000
#define SPI_TOUCH_FREQUENCY  2500000

// TFT on HSPI so the default SPI object (FSPI) belongs to SD + radios.
// Required on the S3: without it TFT_eSPI picks a bus the core does not start.
#define USE_HSPI_PORT
