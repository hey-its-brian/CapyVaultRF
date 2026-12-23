#include "VaultTFT.h"

// Transactions use begin_nin_write()/end_nin_write(), which behave like the
// private begin/end pair TFT_eSPI uses internally: they leave a caller's
// startWrite() open. endWrite() here would close it.

void VaultTFT::drawPixel(int32_t x, int32_t y, uint32_t color) {
  if (_scanlines && isScanRow(y + _yDatum)) color = vaultDim((uint16_t)color);
  TFT_eSPI::drawPixel(x, y, color);
}

void VaultTFT::drawFastHLine(int32_t x, int32_t y, int32_t w, uint32_t color) {
  if (_scanlines && isScanRow(y + _yDatum)) color = vaultDim((uint16_t)color);
  TFT_eSPI::drawFastHLine(x, y, w, color);
}

void VaultTFT::fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) {
  if (!_scanlines || (uint16_t)color == 0) {
    TFT_eSPI::fillRect(x, y, w, h, color);
    return;
  }
  if (h == 1) {
    TFT_eSPI::fillRect(x, y, w, h, rowColor(y + _yDatum, (uint16_t)color));
    return;
  }

  // Same clipping as TFT_eSPI::fillRect.
  if (_vpOoB) return;
  x += _xDatum;
  y += _yDatum;
  if ((x >= _vpW) || (y >= _vpH)) return;
  if (x < _vpX) { w += x - _vpX; x = _vpX; }
  if (y < _vpY) { h += y - _vpY; y = _vpY; }
  if ((x + w) > _vpW) w = _vpW - x;
  if ((y + h) > _vpH) h = _vpH - y;
  if ((w < 1) || (h < 1)) return;

  const uint16_t full = (uint16_t)color;
  const uint16_t dim = vaultDim(full);
  const int32_t end = y + h;

  // One window for the whole rectangle, filled in runs of equal color, so the
  // bytes sent match the base fill.
  begin_nin_write();
  setWindow(x, y, x + w - 1, end - 1);
  for (int32_t row = y; row < end;) {
    int32_t run = 1;
    if (!isScanRow(row)) {
      run = 3 - (row % 3);  // up to the next scanline row
      if (run > end - row) run = end - row;
    }
    pushBlock(isScanRow(row) ? dim : full, (uint32_t)(w * run));
    row += run;
  }
  end_nin_write();
}

void VaultTFT::drawFastVLine(int32_t x, int32_t y, int32_t h, uint32_t color) {
  if (!_scanlines || (uint16_t)color == 0) {
    TFT_eSPI::drawFastVLine(x, y, h, color);
    return;
  }

  // Same clipping as TFT_eSPI::drawFastVLine.
  if (_vpOoB) return;
  x += _xDatum;
  y += _yDatum;
  if ((x < _vpX) || (x >= _vpW) || (y >= _vpH)) return;
  if (y < _vpY) { h += y - _vpY; y = _vpY; }
  if ((y + h) > _vpH) h = _vpH - y;
  if (h < 1) return;

  constexpr int32_t kChunk = 64;
  uint16_t buf[kChunk + 2] = {};

  begin_nin_write();
  setWindow(x, y, x, y + h - 1);
  const bool swap = getSwapBytes();
  setSwapBytes(true);
  while (h > 0) {
    const int32_t n = h < kChunk ? h : kChunk;
    for (int32_t i = 0; i < n; i++) buf[i] = rowColor(y + i, (uint16_t)color);
    pushPixels(buf, (uint32_t)n);
    y += n;
    h -= n;
  }
  setSwapBytes(swap);
  end_nin_write();
}

void VaultTFT::pushCell(int32_t x, int32_t y, int32_t w, int32_t h,
                        const uint16_t* pixels) {
  begin_nin_write();
  setWindow(x, y, x + w - 1, y + h - 1);
  const bool swap = getSwapBytes();
  setSwapBytes(true);
  pushPixels(pixels, (uint32_t)(w * h));
  setSwapBytes(swap);
  end_nin_write();
}

// Font 1. TFT_eSPI writes an opaque, unscaled, fully visible glyph straight to
// the panel; only that case is redone here. Its other paths use drawPixel() and
// fillRect(), which are already covered.
void VaultTFT::drawChar(int32_t x, int32_t y, uint16_t c, uint32_t color,
                        uint32_t bg, uint8_t size) {
#ifdef LOAD_GLCD
  bool classic = true;
#ifdef LOAD_GFXFF
  classic = (gfxFont == nullptr);
#endif
  if (_scanlines && classic && !_vpOoB && size == 1 && bg != color && c <= 255) {
    const int32_t xd = x + _xDatum;
    const int32_t yd = y + _yDatum;
    // TFT_eSPI's own test (it uses textsize, not size).
    const bool clip = xd < _vpX || xd + 6 * textsize >= _vpW || yd < _vpY ||
                      yd + 8 * textsize >= _vpH;
    if (!clip) {
      if (!_cp437 && c > 175) c++;

      uint8_t column[5] = {};
      if (c <= 255) {
        for (int i = 0; i < 5; i++) column[i] = pgm_read_byte(&::font[0] + (c * 5) + i);
      }

      uint16_t cell[6 * 8 + 2] = {};
      uint16_t* out = cell;
      for (int row = 0; row < 8; row++) {
        const uint16_t fg = rowColor(yd + row, (uint16_t)color);
        const uint16_t back = rowColor(yd + row, (uint16_t)bg);
        for (int col = 0; col < 5; col++) *out++ = (column[col] & (1 << row)) ? fg : back;
        *out++ = back;  // gap column
      }
      pushCell(xd, yd, 6, 8, cell);
      return;
    }
  }
#endif
  TFT_eSPI::drawChar(x, y, c, color, bg, size);
}

// Font 2, same split as above. Font 1 goes through the base, which calls back
// into the override above.
int16_t VaultTFT::drawChar(uint16_t uniCode, int32_t x, int32_t y, uint8_t font) {
#ifdef LOAD_FONT2
  if (_scanlines && font == 2 && !_vpOoB && uniCode >= 32 && uniCode <= 127 &&
      textcolor != textbgcolor && textsize == 1) {
    constexpr int32_t kMaxWidth = 16;  // the widest glyph in the table is 10
    const int32_t width = pgm_read_byte(widtbl_f16 + uniCode - 32);
    const int32_t height = chr_hgt_f16;
    const int32_t xd = x + _xDatum;
    const int32_t yd = y + _yDatum;
    const bool clip = xd < _vpX || xd + width >= _vpW || yd < _vpY || yd + height >= _vpH;
    if (!clip && width <= kMaxWidth) {
      const uint8_t* glyph =
          reinterpret_cast<const uint8_t*>(pgm_read_dword(&chrtbl_f16[uniCode - 32]));
      // Rows are stored in whole bytes; pixels past them are background.
      const int32_t rowBytes = (width + 6) / 8;

      uint16_t cell[kMaxWidth * chr_hgt_f16 + 2] = {};
      uint16_t* out = cell;
      for (int32_t row = 0; row < height; row++) {
        const uint16_t fg = rowColor(yd + row, (uint16_t)textcolor);
        const uint16_t back = rowColor(yd + row, (uint16_t)textbgcolor);
        uint8_t line = 0;
        for (int32_t col = 0; col < width; col++) {
          if ((col & 7) == 0) {
            line = (col / 8 < rowBytes) ? pgm_read_byte(glyph + rowBytes * row + col / 8) : 0;
          }
          *out++ = (line & (0x80 >> (col & 7))) ? fg : back;
        }
      }
      pushCell(xd, yd, width, height, cell);
      return (int16_t)width;
    }
  }
#endif
  return TFT_eSPI::drawChar(uniCode, x, y, font);
}

void VaultTFT::dimSpriteScanlines(TFT_eSprite& sprite, int32_t pushY) const {
  if (!_scanlines) return;
  void* data = sprite.getPointer();
  const int8_t depth = sprite.getColorDepth();
  if (data == nullptr || (depth != 8 && depth != 16)) return;

  const int32_t w = sprite.width();
  const int32_t h = sprite.height();
  for (int32_t row = 0; row < h; row++) {
    if (!isScanRow(row + pushY)) continue;
    if (depth == 8) {
      uint8_t* p = static_cast<uint8_t*>(data) + row * w;
      for (int32_t i = 0; i < w; i++) p[i] = vaultDim332(p[i]);
    } else {
      // 16 bit sprites hold pixels byte swapped, ready to send.
      uint16_t* p = static_cast<uint16_t*>(data) + row * w;
      for (int32_t i = 0; i < w; i++) {
        p[i] = __builtin_bswap16(vaultDim(__builtin_bswap16(p[i])));
      }
    }
  }
}
