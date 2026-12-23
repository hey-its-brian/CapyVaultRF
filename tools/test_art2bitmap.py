import re

from PIL import Image

import art2bitmap


def test_output_is_exact_slot_size():
    img = Image.new("RGB", (300, 500), "black")
    assert len(art2bitmap.convert(img, "figure")) == 8 * 96  # 64/8 bytes per row


def test_transparency_flattens_to_white():
    img = Image.new("RGBA", (64, 96), (0, 0, 0, 0))
    assert set(art2bitmap.convert(img, "figure")) == {0}


def test_dark_pixel_sets_msb_first():
    img = Image.new("RGB", (64, 96), "white")
    img.putpixel((0, 0), (0, 0, 0))
    assert art2bitmap.convert(img, "figure")[0] == 0x80


def test_only_named_slot_block_changes(tmp_path):
    header = tmp_path / "VaultArt.h"
    art2bitmap.write_slot(header, "splash", bytes([0x5A]) * (19 * 150))

    def block(slot):
        pattern = rb"// BEGIN %s\n.*?// END %s\n" % (slot, slot)
        return re.search(pattern, header.read_bytes(), re.S).group(0)

    splash_before, figure_before = block(b"splash"), block(b"figure")
    art2bitmap.write_slot(header, "figure", bytes([0xA5]) * (8 * 96))
    assert block(b"splash") == splash_before
    assert block(b"figure") != figure_before
