#pragma once

// Vault theme: green phosphor terminal skin for the menu layer.

#include <Arduino.h>

// Vault palette (RGB565).
constexpr uint16_t V_BG     = 0x0000;
constexpr uint16_t V_BRIGHT = 0x47EA;
constexpr uint16_t V_MID    = 0x2D46;
constexpr uint16_t V_DIM    = 0x1262;
constexpr uint16_t V_FAINT  = 0x0921;
constexpr uint16_t V_WARN   = 0xFD20;
constexpr uint16_t V_ALERT  = 0xF800;

bool vaultActive();

// Segmented condition bar, pct 0..100.
void vaultBar(int x, int y, int w, int h, uint8_t pct);
