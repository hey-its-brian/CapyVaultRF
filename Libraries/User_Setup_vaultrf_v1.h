// TFT_eSPI setup for the VaultRF v1 board (the ESP32-DIV v2 main board:
// ESP32-S3, 2.8" ILI9341, XPT2046 touch on the same SPI bus).
// Values are from ESP32-DIV's "User_Setup v2.h" with the unused template removed.
// Force-included by the vaultrf_v1 environment in platformio.ini.

#define USER_SETUP_INFO "VaultRF v1"

#define USE_HSPI_PORT

#define ILI9341_DRIVER

#define TFT_MISO 37
#define TFT_MOSI 35
#define TFT_SCLK 36
#define TFT_CS   17
#define TFT_DC   16
#define TFT_RST  0

#define TOUCH_CS 18

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_FONT8N
#define LOAD_GFXFF
#define SMOOTH_FONT

#define SPI_FREQUENCY        27000000
#define SPI_READ_FREQUENCY   20000000
#define SPI_TOUCH_FREQUENCY   2500000
