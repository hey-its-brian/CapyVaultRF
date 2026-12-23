#pragma once

// Routes the sketch's hardcoded whites, grays and blues through the theme.
// Included at the end of shared.h. TFT_eSPI.h must come first: it defines
// several of these names and uses them in its own tables.
#include <TFT_eSPI.h>

#undef WHITE
#define WHITE uiWhite()
#undef GRAY
#define GRAY uiGray()
#undef DARK_GRAY
#define DARK_GRAY uiDarkGray()
#undef LIGHT_GRAY
#define LIGHT_GRAY uiLightGray()
#undef GREEN
#define GREEN uiGreen()

#undef TFT_GREEN
#define TFT_GREEN GREEN
#undef TFT_GREENYELLOW
#define TFT_GREENYELLOW GREEN

#undef TFT_WHITE
#define TFT_WHITE uiWhite()
#undef TFTWHITE
#define TFTWHITE uiWhite()
#undef TFT_GRAY
#define TFT_GRAY uiGray()
#undef TFT_LIGHTGREY
#define TFT_LIGHTGREY uiLightGray()
#undef TFT_DARKGREY
#define TFT_DARKGREY uiDarkGray()

#undef TFT_CYAN
#define TFT_CYAN uiTint(0x07FF)
#undef TFT_LIGHTBLUE
#define TFT_LIGHTBLUE uiTint(0x051F)
#undef TFT_DARKBLUE
#define TFT_DARKBLUE uiTint(0x3166)
