#include "VaultUI.h"
#include "VaultArt.h"
#include "SettingsStore.h"
#include "utils.h"

bool vaultActive() {
  return settings().theme == Theme::Vault;
}

void vaultBar(int x, int y, int w, int h, uint8_t pct) {
  const int SEG = 5;
  const int GAP = 1;
  if (pct > 100) pct = 100;

  int count = (w + GAP) / (SEG + GAP);
  int filled = (count * pct + 50) / 100;

  for (int i = 0; i < count; ++i) {
    tft.fillRect(x + i * (SEG + GAP), y, SEG, h, i < filled ? V_BRIGHT : V_DIM);
  }
}
