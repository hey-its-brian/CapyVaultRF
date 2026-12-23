// TFT_eSPI setup for the 2.8" CYD (ESP32-2432S028R, the two-USB variant).
//
// PlatformIO: nothing to do, the cyd env force-includes this file.
// Values match the setup used by the earlier ESP32-DIV-CYD build.

#define USER_SETUP_INFO "VaultRF CYD"

// ---- Panel driver ----
// USB-C CYDs need the alternative ILI9341 init with inversion on.
// If colours look negative, change TFT_INVERSION_ON to TFT_INVERSION_OFF.
// If red and blue are swapped, change TFT_BGR to TFT_RGB.
#define ILI9341_2_DRIVER
#define TFT_RGB_ORDER TFT_BGR
#define TFT_INVERSION_ON

#define TFT_WIDTH  240
#define TFT_HEIGHT 320

// ---- Display bus (HSPI) ----
#define TFT_MISO 12
#define TFT_MOSI 13
#define TFT_SCLK 14
#define TFT_CS   15
#define TFT_DC    2
#define TFT_RST  -1   // panel reset is tied to the ESP32 EN pin

#define TFT_BL   21
#define TFT_BACKLIGHT_ON HIGH

// The touch controller is on its own pins on this board; the sketch drives it.
#define TOUCH_CS 33

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_GFXFF
#define SMOOTH_FONT

#define SPI_FREQUENCY       55000000
#define SPI_READ_FREQUENCY  20000000
#define SPI_TOUCH_FREQUENCY  2500000

#define USE_HSPI_PORT
