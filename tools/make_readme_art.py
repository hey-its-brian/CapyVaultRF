#!/usr/bin/env python3
"""Draw the README graphics from the firmware's own art, fonts and layout.

Usage: python3 tools/make_readme_art.py

Writes art/readme/banner.png and art/readme/home-screen.png. Needs Pillow.

The home screen is a mock-up, not a photo: it repeats the drawing steps of
vaultDrawHome() and drawStatusBar() with the same coordinates, bitmaps, fonts
and colours, then adds the scanlines. If the layout changes in VaultUI.cpp,
change it here too.
"""

import re
import zipfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
SKETCH = ROOT / "ESP32-DIV"
OUT = ROOT / "art" / "readme"
TFT_ESPI_ZIP = ROOT / "Libraries" / "TFT_eSPI-master.zip"

W, H = 240, 320


def rgb565(c):
    r, g, b = (c >> 11) & 0x1F, (c >> 5) & 0x3F, c & 0x1F
    return (r * 255 // 31, g * 255 // 63, b * 255 // 31)


# Vault palette, from VaultUI.h.
V_BG = rgb565(0x0000)
V_BRIGHT = rgb565(0x47EA)
V_MID = rgb565(0x2D46)
V_DIM = rgb565(0x1262)
V_ALERT = rgb565(0xF800)


def c_arrays(text):
    """{name: bytes} for every unsigned char array in a C source text."""
    arrays = {}
    for m in re.finditer(r"unsigned char\s+(\w+)\s*\[[^\]]*\]\s*(?:PROGMEM\s*)?=\s*\{([^{}]*)\}",
                         text, re.S):
        body = re.sub(r"//[^\n]*", "", m.group(2))
        arrays[m.group(1)] = bytes(int(x, 0) for x in re.findall(r"0x[0-9A-Fa-f]+|\b\d+\b", body))
    return arrays


def load_assets():
    art = c_arrays((SKETCH / "VaultArt.h").read_text())
    icons = c_arrays((SKETCH / "icon.h").read_text(errors="replace"))
    with zipfile.ZipFile(TFT_ESPI_ZIP) as z:
        glcd = c_arrays(z.read("TFT_eSPI-master/Fonts/glcdfont.c").decode("latin1"))["font"]
    return art, icons, glcd


class Screen:
    """A 240x320 canvas with the few TFT_eSPI calls the home screen uses."""

    def __init__(self, glcd):
        self.image = Image.new("RGB", (W, H), V_BG)
        self.draw = ImageDraw.Draw(self.image)
        self.glcd = glcd

    def fill_rect(self, x, y, w, h, color):
        if w > 0 and h > 0:
            self.draw.rectangle((x, y, x + w - 1, y + h - 1), fill=color)

    def draw_rect(self, x, y, w, h, color):
        self.draw.rectangle((x, y, x + w - 1, y + h - 1), outline=color)

    def hline(self, x, y, w, color):
        self.fill_rect(x, y, w, 1, color)

    def bitmap(self, x, y, data, w, h, color):
        stride = (w + 7) // 8
        for j in range(h):
            for i in range(w):
                if data[j * stride + i // 8] & (0x80 >> (i & 7)):
                    self.image.putpixel((x + i, y + j), color)

    def text_width(self, text, size=1):
        return 6 * size * len(text)

    def text(self, x, y, text, fg, bg=None, size=1):
        """Font 1 (GLCD 5x7 in a 6x8 cell), columns stored LSB at the top."""
        for ch in text:
            if bg is not None:
                self.fill_rect(x, y, 6 * size, 8 * size, bg)
            for col in range(5):
                bits = self.glcd[ord(ch) * 5 + col]
                for row in range(8):
                    if bits & (1 << row):
                        self.fill_rect(x + col * size, y + row * size, size, size, fg)
            x += 6 * size

    def centred(self, text, x, w, y, fg, bg=V_BG):
        self.text(x + (w - self.text_width(text)) // 2, y, text, fg, bg)

    def with_scanlines(self):
        """Every third row 20 percent darker, as VaultTFT does on the panel."""
        out = self.image.copy()
        px = out.load()
        for y in range(2, H, 3):
            for x in range(W):
                r, g, b = px[x, y]
                px[x, y] = (r * 4 // 5, g * 4 // 5, b * 4 // 5)
        return out


def vault_bar(s, x, y, w, h, pct):
    seg, gap = 5, 1
    count = (w + gap) // (seg + gap)
    filled = (count * pct + 50) // 100
    for i in range(count):
        s.fill_rect(x + i * (seg + gap), y, seg, h, V_BRIGHT if i < filled else V_DIM)


def condition(s, label, x, y, pct):
    s.centred(label, x, 47, y, V_MID)
    vault_bar(s, x, y + 10, 50, 8, pct)


def status_bar(s, icons):
    """drawStatusBar() under the Vault theme, on external power with a card in."""
    x, y = 7, 4
    s.draw.rounded_rectangle((x, y, x + 21, y + 9), radius=2, outline=V_MID)
    s.fill_rect(x + 22, y + 3, 2, 4, V_MID)
    s.fill_rect(x + 2, y + 2, 20, 6, V_MID)
    s.text(x + 30, y + 2, "100%", V_MID, V_BG)
    s.bitmap(155, y - 2, icons["bitmap_icon_ble"], 16, 16, V_MID)
    for i in range(4):
        bar_h = (i + 1) * 3
        bx = 174 + i * 6
        if i < 3:
            s.fill_rect(bx, y + 11 - bar_h, 4, bar_h, V_MID)
        else:
            s.draw_rect(bx, y + 11 - bar_h, 4, bar_h, V_MID)
    s.bitmap(201, y - 2, icons["bitmap_icon_temp"], 16, 16, V_MID)
    s.bitmap(220, y - 2, icons["bitmap_icon_sdcard"], 16, 16, V_MID)


TABS = ["WiFi", "2.4GHz", "More", "Settings", "Bluetooth", "SubGHz", "Tools", "About"]


def home_screen(art, icons, glcd, selected=0, version="v1.7.2"):
    """vaultDrawHome(selected, -1, true) plus the status bar."""
    s = Screen(glcd)
    status_bar(s, icons)

    for i, name in enumerate(TABS):
        x, y = (i % 4) * 60, 22 + (i // 4) * 20
        on = i == selected
        s.fill_rect(x, y, 60, 20, V_BRIGHT if on else V_BG)
        s.centred(name, x, 60, y + 6, V_BG if on else V_MID, V_BRIGHT if on else V_BG)
    s.hline(0, 64, W, V_DIM)
    s.hline((selected % 4) * 60, 64, 60, V_BG)

    s.bitmap(88, 100, art["vault_art_figure"], 64, 96, V_BRIGHT)
    condition(s, "WIFI", 97, 72, 60)
    condition(s, "BLE", 14, 116, 35)
    condition(s, "2.4G", 179, 116, 100)
    condition(s, "SD", 14, 164, 100)
    condition(s, "SUBG", 179, 164, 100)
    condition(s, "PWR", 97, 212, 100)

    for x in (2, 82, 162):
        s.draw_rect(x, 272, 76, 40, V_DIM)
    s.centred("PWR EXT", 2, 76, 280, V_BRIGHT)
    vault_bar(s, 10, 295, 60, 8, 100)
    s.centred(version, 82, 76, 288, V_MID)
    s.centred("SD OK", 162, 76, 288, V_BRIGHT)
    return s.with_scanlines()


def label_font(size):
    for path in ("/System/Library/Fonts/Menlo.ttc",
                 "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"):
        if Path(path).exists():
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()


# (screen y of the part, side, title, description)
CALLOUTS = [
    (10, "left", "STATUS BAR", "Battery, Bluetooth, Wi-Fi\nactivity, chip temperature, SD card"),
    (42, "right", "CATEGORY TABS", "Eight tabs in two rows.\nTap one to open its tools."),
    (148, "left", "FIGURE", "The capybara. Swap in your\nown art with art2bitmap.py."),
    (130, "right", "CONDITION BARS", "Live: Wi-Fi and Bluetooth devices\nheard, SD card, power.\n2.4G and SUBG are fixed labels."),
    (292, "left", "FOOTER", "Power, firmware version\nand SD card state."),
]


def annotated_home(screen):
    scale = 2
    margin_x, margin_y = 330, 40
    canvas = Image.new("RGB", (W * scale + 2 * margin_x, H * scale + 2 * margin_y), (6, 10, 6))
    draw = ImageDraw.Draw(canvas)
    big = screen.resize((W * scale, H * scale), Image.NEAREST)
    sx, sy = margin_x, margin_y
    draw.rectangle((sx - 6, sy - 6, sx + W * scale + 5, sy + H * scale + 5), outline=V_MID, width=2)
    canvas.paste(big, (sx, sy))

    title_font, body_font = label_font(17), label_font(13)
    for y, side, title, body in CALLOUTS:
        py = sy + y * scale
        if side == "left":
            x0, x1 = sx - 6, 300
            tx = 20
        else:
            x0, x1 = sx + W * scale + 6, canvas.width - 300
            tx = canvas.width - 290
        draw.line((x0, py, x1, py), fill=V_MID, width=1)
        draw.ellipse((x0 - 3, py - 3, x0 + 3, py + 3), fill=V_BRIGHT)
        draw.text((tx, py - 22), title, font=title_font, fill=V_BRIGHT)
        draw.multiline_text((tx, py + 4), body, font=body_font, fill=V_MID, spacing=3)
    return canvas


def banner(art, glcd):
    bw, bh = 1280, 360
    s = Image.new("RGB", (bw, bh), V_BG)
    draw = ImageDraw.Draw(s)

    # The splash cog, twice its real size.
    data, size, scale = art["vault_art_splash"], 150, 2
    stride = (size + 7) // 8
    ox, oy = 70, (bh - size * scale) // 2
    for j in range(size):
        for i in range(size):
            if data[j * stride + i // 8] & (0x80 >> (i & 7)):
                draw.rectangle((ox + i * scale, oy + j * scale,
                                ox + i * scale + scale - 1, oy + j * scale + scale - 1),
                               fill=V_BRIGHT)

    def text(x, y, string, size, color):
        for ch in string:
            for col in range(5):
                bits = glcd[ord(ch) * 5 + col]
                for row in range(8):
                    if bits & (1 << row):
                        draw.rectangle((x + col * size, y + row * size,
                                        x + col * size + size - 1, y + row * size + size - 1),
                                       fill=color)
            x += 6 * size

    tx = 440
    text(tx, 70, "VaultRF", 18, V_BRIGHT)
    text(tx, 232, "MULTI-BAND WIRELESS TOOLKIT", 4, V_MID)
    text(tx, 280, "based on ESP32-DIV by CiferTech", 3, V_MID)

    px = s.load()
    for y in range(3, bh, 4):
        for x in range(bw):
            r, g, b = px[x, y]
            px[x, y] = (r * 7 // 10, g * 7 // 10, b * 7 // 10)
    return s


def main():
    art, icons, glcd = load_assets()
    OUT.mkdir(parents=True, exist_ok=True)
    banner(art, glcd).save(OUT / "banner.png", optimize=True)
    annotated_home(home_screen(art, icons, glcd)).save(OUT / "home-screen.png", optimize=True)
    print(f"wrote {OUT.relative_to(ROOT)}/banner.png and home-screen.png")


if __name__ == "__main__":
    main()
