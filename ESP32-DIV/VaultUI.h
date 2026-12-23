#pragma once

// Vault theme: green phosphor terminal skin for the menu layer.

#include <Arduino.h>

// Vault palette (RGB565). One phosphor colour in four strengths, plus a
// warning ink that stands out against it.
struct VaultPalette {
  uint16_t bright;
  uint16_t mid;
  uint16_t dim;
  uint16_t faint;
  uint16_t warn;
};

// Green is the default. Amber keeps the same strength steps (about 67, 30 and
// 14 percent of bright); its warning ink is red-orange, because the green
// palette's amber warning would vanish into amber text.
constexpr VaultPalette VAULT_GREEN = {0x47EA, 0x2D46, 0x1262, 0x0921, 0xFD20};
constexpr VaultPalette VAULT_AMBER = {0xFDA8, 0xABC5, 0x49C2, 0x20C1, 0xFB00};

// The palette in use. Starts green; vaultSetAmber() swaps it.
extern VaultPalette g_vaultPalette;

constexpr uint16_t V_BG    = 0x0000;
constexpr uint16_t V_ALERT = 0xF800;
#define V_BRIGHT (g_vaultPalette.bright)
#define V_MID    (g_vaultPalette.mid)
#define V_DIM    (g_vaultPalette.dim)
#define V_FAINT  (g_vaultPalette.faint)
#define V_WARN   (g_vaultPalette.warn)

// Picks the amber or green palette and refreshes the UI colours built from it.
// The caller repaints the screen.
void vaultSetAmber(bool amber);

// Vault is the only theme; inline so the compiler drops the stock branches.
inline bool vaultActive() { return true; }

// Segmented condition bar, pct 0..100.
void vaultBar(int x, int y, int w, int h, uint8_t pct);

// Home screen tab i (0..7): two rows of four, also the touch hit rectangle.
void vaultTabRect(int i, int16_t& x, int16_t& y, int16_t& w, int16_t& h);

// Home screen. full repaints everything; otherwise only the changed tabs,
// the rule and any condition bar whose value moved.
void vaultDrawHome(int selected, int lastSelected, bool full);

// Small category label between the status bar and the first list row.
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
