#include <TFT_eSPI.h>
#include "shared.h"
#include "SettingsStore.h"
#include "VaultUI.h"


UiPalette UI = { BG_Dark, FG_Dark, ICON_Dark, TEXT_Dark, 0x3166, LINE_Dark, L_Dark, 0xFBE4, GREEN };

uint16_t uiUniversalColor() {
  return UI.warn;
}

// Vault is the only theme: the requested value and the accent preset are ignored.
void applyThemeToPalette(Theme) {
  UI.bg     =  V_BG;
  UI.fg     =  V_BG;
  UI.icon   =  V_BRIGHT;
  UI.text   =  V_MID;
  UI.line   =  V_DIM;
  UI.accent =  V_DIM;
  UI.lable  =  V_FAINT;
  UI.warn   =  V_BRIGHT;
  UI.ok     =  V_BRIGHT;
}
