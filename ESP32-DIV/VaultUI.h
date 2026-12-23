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

// Vault is the only theme; inline so the compiler drops the stock branches.
inline bool vaultActive() { return true; }

// Segmented condition bar, pct 0..100.
void vaultBar(int x, int y, int w, int h, uint8_t pct);

// Home screen tab i (0..7): two rows of four, also the touch hit rectangle.
void vaultTabRect(int i, int16_t& x, int16_t& y, int16_t& w, int16_t& h);

// Home screen. full repaints everything; otherwise only the changed tabs,
// the rule and any condition bar whose value moved.
void vaultDrawHome(int selected, int lastSelected, bool full);

// First y below the list header; a screen whose top row is higher has no room.
constexpr int V_HEADER_BOTTOM = 43;

// Category name above a list, for screens whose rows leave room for it.
void vaultDrawHeader(const char* title);

// One 28 px full-width list row with a 16x16 icon; selected is inverted.
void vaultDrawListRow(int y, const unsigned char* icon, const char* label, bool selected);

// Grid tile: 16x16 icon over a centred label; selected is inverted.
void vaultDrawTile(int x, int y, int w, int h, const unsigned char* icon,
                   const char* label, bool selected);

// Paged footer button. The icon sits before the label, or after it at the
// right edge when iconRight is set. focused is inverted.
void vaultDrawFooterButton(int x, int y, int w, int h, const unsigned char* icon,
                           const char* label, bool iconRight, bool focused);
