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
// 14 percent of bright). It leans orange (hue about 31 degrees) and carries no
// blue: with blue in the mix the panel washes it out to peach. Its warning ink
// is yellow, because a red-orange would sit too close to both the orange text
// and the red alert.
constexpr VaultPalette VAULT_GREEN = {0x47EA, 0x2D46, 0x1262, 0x0921, 0xFD20};
constexpr VaultPalette VAULT_AMBER = {0xFC20, 0xAAC0, 0x4940, 0x20A0, 0xFEE0};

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

// Segmented condition bar, pct 0..100.
void vaultBar(int x, int y, int w, int h, uint8_t pct);

// Home screen tabs: two rows of three. The labels live with the menu code.
constexpr int VAULT_HOME_TABS = 6;
constexpr int VAULT_HOME_COLS = 3;
extern const char* const home_tab_labels[VAULT_HOME_TABS];

// Home screen tab i, also the touch hit rectangle.
void vaultTabRect(int i, int16_t& x, int16_t& y, int16_t& w, int16_t& h);

// Home screen condition bars that open something when tapped. PWR does not.
enum VaultHomeBar {
  VAULT_BAR_NONE = -1,
  VAULT_BAR_WIFI,
  VAULT_BAR_BLE,
  VAULT_BAR_NRF,
  VAULT_BAR_SUBGHZ,
  VAULT_BAR_SD,
  VAULT_BAR_PWR
};

// The bar under a touch, or VAULT_BAR_NONE. The hit area is wider than the
// ink: a bar is 47 px across, a fingertip is not.
int vaultHomeBarAt(int x, int y);

// Frames a bar while it is being pressed.
void vaultHomeBarPress(int bar);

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

// Full-screen loading card: the capybara stranger over a title and a status
// line. vaultStrangerStatus() repaints only the status line.
void vaultDrawStranger(const char* title);
void vaultStrangerStatus(const char* text);

// Full-screen prompt with one OK button; returns once it is pressed or tapped.
// Shown before a menu that needs something set on the hardware first.
void vaultOkGate(const char* title, const char* line1, const char* line2 = nullptr);

/* Radios screen, after the Pip-Boy 3000 layout: a title line, a feature list,
 * a figure and note for the highlighted feature, and a row of tabs along the
 * bottom that picks the radio. The menu code owns the state; these only draw
 * and hit-test. The layout follows the screen's current width and height. */
constexpr int VAULT_RADIO_TABS = 4;

// How many list rows fit on the screen.
int vaultRadiosVisibleRows();
// Clears the screen and draws the title line.
void vaultRadiosDrawFrame(const char* title);
// "03/11" at the right of the title line: highlighted row and row count.
void vaultRadiosDrawCount(int position, int count);
// Visible row slot (0 at the top). A null label blanks the slot.
void vaultRadiosDrawRow(int slot, const char* label, bool selected);
// Scroll thumb for count rows with row `top` first; hidden when all rows fit.
void vaultRadiosDrawScroll(int count, int top);
// Figure (a 16x16 icon drawn three times its size), note and OPEN button.
void vaultRadiosDrawDetail(const unsigned char* icon, const char* note);
// Bottom row: a back cell, then one tab per radio. active is 0..3.
void vaultRadiosDrawTabs(const char* const* labels, int active);

// Touch hit tests. Row: visible slot, or -1. Tab: 0 for back, 1..4 for a
// radio tab, or -1. Open: the OPEN button or the figure.
int  vaultRadiosHitRow(int x, int y);
int  vaultRadiosHitTab(int x, int y);
bool vaultRadiosHitOpen(int x, int y);

