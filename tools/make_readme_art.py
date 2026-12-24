#!/usr/bin/env python3
"""Draw the README graphics from the firmware's own art, fonts and layout.

Usage: python3 tools/make_readme_art.py

Writes art/readme/banner.png, home-screen.png and screens.png. Needs Pillow.

The screens are mock-ups, not photos: they repeat the drawing steps of
VaultUI.cpp, Clock.cpp and drawStatusBar() with the same coordinates, bitmaps,
fonts and colours, then add the scanlines. If a layout changes in the
firmware, change it here too.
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


# Vault palettes, from VaultUI.h: bright, mid, dim.
PALETTES = {
    "green": (0x47EA, 0x2D46, 0x1262),
    "amber": (0xFC20, 0xAAC0, 0x4940),
}
V_BG = rgb565(0x0000)
V_ALERT = rgb565(0xF800)


def use_palette(name):
    """Pick the phosphor colour for everything drawn after this call."""
    global V_BRIGHT, V_MID, V_DIM
    V_BRIGHT, V_MID, V_DIM = (rgb565(c) for c in PALETTES[name])


use_palette("green")


def c_arrays(text):
    """{name: bytes} for every unsigned char array in a C source text."""
    arrays = {}
    for m in re.finditer(r"unsigned char\s+(\w+)\s*\[[^\]]*\]\s*(?:PROGMEM\s*)?=\s*\{([^{}]*)\}",
                         text, re.S):
        body = re.sub(r"//[^\n]*", "", m.group(2))
        arrays[m.group(1)] = bytes(int(x, 0) for x in re.findall(r"0x[0-9A-Fa-f]+|\b\d+\b", body))
    return arrays


def load_font2(z):
    """TFT_eSPI font 2 as {char: (width, 16 row bytes lists)}."""
    text = z.read("TFT_eSPI-master/Fonts/Font16.c").decode("latin1")
    # Both #ifdef switches in the file are on: keep the first branch of each.
    text = re.sub(r"#else.*?#endif", "", text, flags=re.S)
    text = re.sub(r"^#.*$", "", text, flags=re.M)
    text = re.sub(r"//[^\n]*", "", text)
    arrays = c_arrays(text)
    widths = arrays["widtbl_f16"]
    font = {}
    for code in range(32, 128):
        data = arrays.get(f"chr_f16_{code:02X}")
        if data:
            font[chr(code)] = (widths[code - 32], data)
    return font


def load_assets():
    art = c_arrays((SKETCH / "VaultArt.h").read_text())
    icons = c_arrays((SKETCH / "icon.h").read_text(errors="replace"))
    icons.update(c_arrays((SKETCH / "VaultGearArt.h").read_text()))
    with zipfile.ZipFile(TFT_ESPI_ZIP) as z:
        glcd = c_arrays(z.read("TFT_eSPI-master/Fonts/glcdfont.c").decode("latin1"))["font"]
        font2 = load_font2(z)
    return art, icons, glcd, font2


class Screen:
    """A 240x320 canvas with the few TFT_eSPI calls the home screen uses."""

    def __init__(self, glcd, font2=None):
        self.image = Image.new("RGB", (W, H), V_BG)
        self.draw = ImageDraw.Draw(self.image)
        self.glcd = glcd
        self.font2 = font2 or {}

    def text2_width(self, text):
        return sum(self.font2[ch][0] for ch in text)

    def text2(self, x, y, text, fg):
        """Font 2: 16 rows a character, row bytes MSB at the left."""
        for ch in text:
            width, data = self.font2[ch]
            stride = (width + 6) // 8
            for row in range(16):
                for col in range(width):
                    if data[row * stride + col // 8] & (0x80 >> (col & 7)):
                        self.image.putpixel((x + col, y + row), fg)
            x += width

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

    def centred(self, text, x, w, y, fg, bg=V_BG, size=1):
        self.text(x + (w - self.text_width(text, size)) // 2, y, text, fg, bg, size)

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


TABS = ["RADIOS", "MORE", "TOOLS", "CLOCK", "SETTINGS", "ABOUT"]


def home_screen(art, icons, glcd, selected=0, version="v0.1.0"):
    """vaultDrawHome(selected, -1, true) plus the status bar."""
    s = Screen(glcd)
    status_bar(s, icons)

    for i, name in enumerate(TABS):
        x, y = (i % 3) * 80, 22 + (i // 3) * 20
        on = i == selected
        s.fill_rect(x, y, 80, 20, V_BRIGHT if on else V_BG)
        s.centred(name, x, 80, y + 6, V_BG if on else V_MID, V_BRIGHT if on else V_BG)
    s.hline(0, 64, W, V_DIM)
    s.hline((selected % 3) * 80, 64, 80, V_BG)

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


def stranger_card(art, glcd):
    """vaultDrawStranger("RADIOS") with its last status line."""
    s = Screen(glcd)
    y = (H - 180 - 44) // 2 + 6
    s.bitmap((W - 120) // 2, y, art["vault_art_stranger"], 120, 180, V_BRIGHT)
    s.centred("RADIOS", 0, W, y + 188, V_BRIGHT, size=2)
    s.centred("TUNING...", 0, W, y + 210, V_MID)
    return s.with_scanlines()


# (name, icon, note) for the Wi-Fi tab, as in kWifiFeatures.
WIFI_FEATURES = [
    ("Packet Monitor", "bitmap_icon_wifi", ""),
    ("Beacon Spammer", "bitmap_icon_antenna", ""),
    ("WiFi Deauther", "bitmap_icon_wifi_jammer", ""),
    ("Probe Request Flood", "vault_art_gear16", ""),
    ("Deauth Detector", "bitmap_icon_eye2", ""),
    ("WiFi Scanner", "bitmap_icon_jammer", "Lists nearby networks with details."),
    ("Captive Portal", "bitmap_icon_bash",
     "Access point, DNS and web server. Can clone a network and serve a sign-in page."),
    ("Hidden SSID Revealer", "bitmap_icon_eye_blind", ""),
    ("WPS Scanner", "bitmap_icon_key", ""),
    ("ARP Scanner", "bitmap_icon_list", ""),
    ("Karma Attack", "bitmap_icon_devil", ""),
]


def wrap(text, cols):
    """wrappedText() in VaultUI.cpp: break at the last space that fits."""
    lines = []
    while text:
        text = text.lstrip(" ")
        n = len(text)
        if n > cols:
            n = cols
            for i in range(cols, 0, -1):
                if text[i] == " ":
                    n = i
                    break
        lines.append(text[:n])
        text = text[n:]
    return lines


def radios_screen(icons, glcd, font2, selected=6, tab=0):
    """The Radios screen in portrait, as vaultRadiosDraw*() paint it."""
    s = Screen(glcd, font2)
    status_bar(s, icons)

    # Title line.
    s.text2(8, 22, "RADIOS", V_BRIGHT)
    rule_x = 8 + s.text2_width("RADIOS") + 8
    s.hline(rule_x, 30, W - rule_x - 4, V_MID)
    s.fill_rect(W - 5, 30, 1, 6, V_MID)
    count_w = 5 * 6 + 8
    count_x = W - count_w - 16
    s.fill_rect(count_x, 25, count_w, 11, V_BG)
    s.centred(f"{selected + 1:02d}/{len(WIFI_FEATURES):02d}", count_x, count_w, 27, V_MID)

    # List: seven rows, with a scroll thumb when there are more.
    list_y, row_h, rows = 44, 21, 7
    top = min(max(0, selected - rows + 1), len(WIFI_FEATURES) - rows)
    for slot in range(rows):
        name = WIFI_FEATURES[top + slot][0]
        y = list_y + slot * row_h
        on = top + slot == selected
        if on:
            s.draw_rect(2, y, W - 10, row_h, V_BRIGHT)
        s.text2(10, y + (row_h - 16) // 2, name, V_BRIGHT if on else V_MID)
    h = rows * row_h
    s.fill_rect(W - 4, list_y, 1, h, V_DIM)
    thumb_h = h * rows // len(WIFI_FEATURES)
    s.fill_rect(W - 5, list_y + (h - thumb_h) * top // (len(WIFI_FEATURES) - rows), 3, thumb_h, V_MID)

    # Detail strip: figure with OPEN under it, note beside them.
    tab_y = H - 30
    dx, dy, dw = 4, list_y + h + 6, W - 8
    dh = tab_y - 6 - dy
    s.draw_rect(dx, dy, dw, dh, V_DIM)
    icon = icons[WIFI_FEATURES[selected][1]]
    ix, iy = dx + 10, dy + 6
    for row in range(16):
        for col in range(16):
            if icon[row * 2 + col // 8] & (0x80 >> (col & 7)):
                s.fill_rect(ix + col * 3, iy + row * 3, 3, 3, V_BRIGHT)
    note_x = ix + 48 + 12
    open_x, open_y = ix + (48 - 52) // 2, iy + 48 + 5
    cols = (dx + dw - 8 - note_x) // 6
    max_rows = (dh - 16) // 10
    for i, line in enumerate(wrap(WIFI_FEATURES[selected][2], cols)[:max_rows]):
        s.text(note_x, dy + 8 + i * 10, line, V_MID)
    s.draw_rect(open_x, open_y, 52, 20, V_BRIGHT)
    s.draw_rect(open_x + 1, open_y + 1, 50, 18, V_BRIGHT)
    s.centred("OPEN", open_x, 52, open_y + 6, V_BRIGHT)

    # Tabs: back, then the four radios.
    s.hline(0, tab_y + 15, W, V_DIM)
    for cell, label in enumerate(["<", "WIFI", "BT", "2.4G", "SUBG"]):
        on = cell - 1 == tab
        tw = s.text2_width(label)
        x = cell * 48 + (48 - tw) // 2
        s.fill_rect(x - 5, tab_y + 3, tw + 10, 22, V_BG)
        if on:
            s.draw_rect(x - 5, tab_y + 3, tw + 10, 22, V_BRIGHT)
        s.text2(x, tab_y + 6, label, V_BRIGHT if on else V_MID)
    return s.with_scanlines()


# Segments a..g as bits 0..6, as in Clock.cpp.
DIGIT_SEGMENTS = [0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F]


def clock_screen(icons, glcd, font2, hhmm="1137", date="11.07.26", day="SATURDAY"):
    """ClockUI in view mode."""
    s = Screen(glcd, font2)
    status_bar(s, icons)
    s.text(10, 21, "CLOCK", V_BRIGHT)

    dw, dh, t, gap, colon = 42, 76, 9, 7, 14
    time_w = 4 * dw + 4 * gap + colon
    top, bottom = 34, H - 34
    block_h = dh + 18 + 24 + 12 + 16
    x0, y0 = (W - time_w) // 2, top + (bottom - top - block_h) // 2
    half = (dh - 3 * t) // 2
    for i, ch in enumerate(hhmm):
        x = x0 + i * (dw + gap) + (colon + gap if i >= 2 else 0)
        segs = DIGIT_SEGMENTS[int(ch)]
        mid, up = y0 + t + half, half + 2 * t
        rects = [(x, y0, dw, t), (x + dw - t, y0, t, up), (x + dw - t, mid, t, up),
                 (x, y0 + dh - t, dw, t), (x, mid, t, up), (x, y0, t, up), (x, mid, dw, t)]
        for bit, r in enumerate(rects):
            if segs & (1 << bit):
                s.fill_rect(*r, V_BRIGHT)
    cx = x0 + 2 * dw + 2 * gap + (colon - t) // 2
    s.fill_rect(cx, y0 + dh // 3 - t // 2, t, t, V_BRIGHT)
    s.fill_rect(cx, y0 + 2 * dh // 3 - t // 2, t, t, V_BRIGHT)

    s.centred(date, 0, W, y0 + dh + 18, V_BRIGHT, size=3)
    s.centred(day, 0, W, y0 + dh + 18 + 36, V_MID, size=2)

    # Footer: Back (plain outline) and Set (double bright outline).
    bw = (W - 16 - 8) // 2
    by = H - 34 + 4
    s.draw_rect(8, by, bw, 26, V_DIM)
    s.text2(8 + (bw - s.text2_width("Back")) // 2, by + 5, "Back", V_BRIGHT)
    s.draw_rect(16 + bw, by, bw, 26, V_BRIGHT)
    s.draw_rect(17 + bw, by + 1, bw - 2, 24, V_BRIGHT)
    s.text2(16 + bw + (bw - s.text2_width("Set")) // 2, by + 5, "Set", V_BRIGHT)
    return s.with_scanlines()


def screen_strip(screens):
    """Screens side by side at twice their size, each in a thin frame."""
    scale, gap, pad = 2, 28, 24
    captions = [c for c, _ in screens]
    font = label_font(15)
    width = pad * 2 + len(screens) * W * scale + (len(screens) - 1) * gap
    canvas = Image.new("RGB", (width, pad * 2 + H * scale + 30), (6, 10, 6))
    draw = ImageDraw.Draw(canvas)
    for i, (caption, image) in enumerate(screens):
        x = pad + i * (W * scale + gap)
        draw.rectangle((x - 4, pad - 4, x + W * scale + 3, pad + H * scale + 3),
                       outline=rgb565(PALETTES["green"][1]), width=2)
        canvas.paste(image.resize((W * scale, H * scale), Image.NEAREST), (x, pad))
        tw = draw.textlength(caption, font=font)
        draw.text((x + (W * scale - tw) / 2, pad + H * scale + 12), caption, font=font,
                  fill=rgb565(PALETTES["green"][0]))
    return canvas


def label_font(size):
    for path in ("/System/Library/Fonts/Menlo.ttc",
                 "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"):
        if Path(path).exists():
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()


# (screen y of the part, side, title, description)
CALLOUTS = [
    (10, "left", "STATUS BAR", "Battery, Bluetooth, Wi-Fi\nactivity, chip temperature, SD card"),
    (42, "right", "TABS", "Six tabs in two rows.\nTap one to open it."),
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

    # Name and tagline, centred on the cog as one block. A glyph is 8 rows tall.
    tx, name_size, tag_size, gap = 440, 18, 4, 18
    ty = (bh - (8 * name_size + gap + 8 * tag_size)) // 2
    text(tx, ty, "VaultRF", name_size, V_BRIGHT)
    text(tx, ty + 8 * name_size + gap, "MULTI-BAND WIRELESS TOOLKIT", tag_size, V_MID)

    px = s.load()
    for y in range(3, bh, 4):
        for x in range(bw):
            r, g, b = px[x, y]
            px[x, y] = (r * 7 // 10, g * 7 // 10, b * 7 // 10)
    return s


def main():
    art, icons, glcd, font2 = load_assets()
    OUT.mkdir(parents=True, exist_ok=True)
    banner(art, glcd).save(OUT / "banner.png", optimize=True)
    annotated_home(home_screen(art, icons, glcd)).save(OUT / "home-screen.png", optimize=True)

    screens = [("Loading card", stranger_card(art, glcd)),
               ("Radios", radios_screen(icons, glcd, font2)),
               ("Clock", clock_screen(icons, glcd, font2))]
    use_palette("amber")
    screens.append(("Radios in amber", radios_screen(icons, glcd, font2, selected=5, tab=0)))
    use_palette("green")
    screen_strip(screens).save(OUT / "screens.png", optimize=True)
    print(f"wrote {OUT.relative_to(ROOT)}/banner.png, home-screen.png and screens.png")


if __name__ == "__main__":
    main()
