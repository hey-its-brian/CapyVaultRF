#include <TFT_eSPI.h>
#include "shared.h"
#include "SettingsStore.h"
#include "VaultUI.h"


// Field order: bg, fg, icon, text, accent, line, lable, warn, ok. Constant
// initialised so code that copies a color during static init gets Vault values.
UiPalette UI = { V_BG, V_BG, VAULT_GREEN.bright, VAULT_GREEN.mid, VAULT_GREEN.dim,
                 VAULT_GREEN.dim, VAULT_GREEN.faint, VAULT_GREEN.warn, VAULT_GREEN.bright };

uint16_t uiUniversalColor() {
  return UI.icon;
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
  UI.warn   =  V_WARN;
  UI.ok     =  V_BRIGHT;
}
