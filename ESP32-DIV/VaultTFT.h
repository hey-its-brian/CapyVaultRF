#pragma once

// The sketch's display object. It adds CRT scanlines at draw time: every third
// screen row (y % 3 == 0) is drawn about 20 percent darker. There is no frame
// buffer, so each drawing path that reaches the panel is overridden here. With
// scanlines off, every override calls straight through to TFT_eSPI.
//
// Not covered, because they write to the panel without passing through these
// virtuals: fonts 4 to 8, smooth fonts loaded from flash or SD, pushImage and
// sprite pushes (see dimSpriteScanlines), and direct pushColor/pushBlock calls.

#include <TFT_eSPI.h>

#include "VaultDim.h"

class VaultTFT : public TFT_eSPI {
 public:
  VaultTFT(int16_t w = TFT_WIDTH, int16_t h = TFT_HEIGHT) : TFT_eSPI(w, h) {}

  void setScanlines(bool on) { _scanlines = on; }
  bool scanlines() const { return _scanlines; }

  // Keep the base overloads that the overrides below would otherwise hide.
  using TFT_eSPI::drawChar;
  using TFT_eSPI::drawPixel;

  void drawPixel(int32_t x, int32_t y, uint32_t color) override;
  void drawFastHLine(int32_t x, int32_t y, int32_t w, uint32_t color) override;
  void drawFastVLine(int32_t x, int32_t y, int32_t h, uint32_t color) override;
  void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) override;
  void drawChar(int32_t x, int32_t y, uint16_t c, uint32_t color, uint32_t bg,
                uint8_t size) override;
  int16_t drawChar(uint16_t uniCode, int32_t x, int32_t y, uint8_t font) override;

  // Darkens the rows of an 8 or 16 bit sprite that will land on scanline rows
  // when it is pushed with its top edge at screen row pushY. Call it once per
  // full redraw of the sprite: a second call would darken the rows again.
  void dimSpriteScanlines(TFT_eSprite& sprite, int32_t pushY) const;

 private:
  static bool isScanRow(int32_t screenY) { return (screenY % 3) == 0; }
  static uint16_t rowColor(int32_t screenY, uint16_t color) {
    return isScanRow(screenY) ? vaultDim(color) : color;
  }

  // Sends a block of native-order RGB565 pixels to an on-screen window. The
  // buffer needs 4 spare bytes at the end: pushPixels reads in 32-bit groups.
  void pushCell(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* pixels);

  bool _scanlines = false;
};
