#pragma once

// The scanline dim rule, kept free of Arduino code so a host test can build it
// (tools/test_vault_dim.py).

#include <stdint.h>

// Scales each field of an RGB565 color by 205/256 (about 0.8), rounding down.
static inline uint16_t vaultDim(uint16_t c) {
  const uint16_t r = (uint16_t)((((c >> 11) & 0x1F) * 205) >> 8);
  const uint16_t g = (uint16_t)((((c >> 5) & 0x3F) * 205) >> 8);
  const uint16_t b = (uint16_t)(((c & 0x1F) * 205) >> 8);
  return (uint16_t)((r << 11) | (g << 5) | b);
}

// The same rule for RGB332 (8-bit sprites). Rounds to nearest: with 2 and 3 bit
// fields, rounding down would turn dim colors black.
static inline uint8_t vaultDim332(uint8_t c) {
  const uint8_t r = (uint8_t)((((c >> 5) & 0x07) * 205 + 128) >> 8);
  const uint8_t g = (uint8_t)((((c >> 2) & 0x07) * 205 + 128) >> 8);
  const uint8_t b = (uint8_t)(((c & 0x03) * 205 + 128) >> 8);
  return (uint8_t)((r << 5) | (g << 2) | b);
}
