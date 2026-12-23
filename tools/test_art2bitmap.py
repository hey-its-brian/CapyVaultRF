import re

import pytest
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


@pytest.fixture
def headers(tmp_path, monkeypatch):
    builtin = tmp_path / "VaultArt.h"
    user = tmp_path / "VaultArtUser.h"
    art2bitmap.write_slot(builtin, "figure", bytes(8 * 96))
    monkeypatch.setattr(art2bitmap, "HEADER", builtin)
    monkeypatch.setattr(art2bitmap, "USER_HEADER", user)
    png = tmp_path / "in.png"
    Image.new("RGB", (64, 96), "black").save(png)
    return builtin, user, str(png)


def test_default_write_goes_to_user_header(headers):
    builtin, user, png = headers
    before = builtin.read_bytes()
    art2bitmap.main(["figure", png])
    assert builtin.read_bytes() == before
    text = user.read_text()
    assert "// BEGIN figure\n" in text and "// END figure\n" in text
    assert "#define VAULT_USER_FIGURE 1\n" in text
    assert "vault_user_figure[] PROGMEM" in text
    assert "VAULT_USER_SPLASH" not in text


def test_builtin_flag_writes_builtin_header(headers):
    builtin, user, png = headers
    before = builtin.read_bytes()
    art2bitmap.main(["figure", png, "--builtin"])
    assert builtin.read_bytes() != before
    assert not user.exists()


def test_two_slots_keep_both_blocks_and_defines(headers):
    _, user, png = headers
    art2bitmap.main(["figure", png])
    art2bitmap.main(["splash", png])
    text = user.read_text()
    for slot in ("figure", "splash"):
        assert f"// BEGIN {slot}\n" in text
        assert f"#define VAULT_USER_{slot.upper()} 1\n" in text
        assert f"vault_user_{slot}[] PROGMEM" in text


def test_reset_keeps_the_other_slot(headers):
    _, user, png = headers
    art2bitmap.main(["figure", png])
    art2bitmap.main(["splash", png])
    art2bitmap.main(["--reset", "figure"])
    text = user.read_text()
    assert "figure" not in text.lower()
    assert "#define VAULT_USER_SPLASH 1\n" in text


def test_reset_of_only_slot_deletes_user_header(headers):
    _, user, png = headers
    art2bitmap.main(["figure", png])
    art2bitmap.main(["--reset", "figure"])
    assert not user.exists()


def test_inverted_transparency_stays_unset():
    img = Image.new("RGBA", (64, 96), (0, 0, 0, 0))
    assert set(art2bitmap.convert(img, "figure", invert=True)) == {0}


def test_builtin_refuses_input_under_art_user(headers, monkeypatch, tmp_path, capsys):
    builtin, user, _ = headers
    private = tmp_path / "art" / "user"
    (private / "sub").mkdir(parents=True)
    png = private / "sub" / "mine.png"
    Image.new("RGB", (64, 96), "black").save(png)
    monkeypatch.setattr(art2bitmap, "ART_USER", private)
    before = builtin.read_bytes()

    with pytest.raises(SystemExit):
        art2bitmap.main(["figure", str(png), "--builtin"])

    assert "art/user" in capsys.readouterr().err
    assert builtin.read_bytes() == before
    assert not user.exists()

    # The same file is still fine for the untracked user header.
    art2bitmap.main(["figure", str(png)])
    assert user.exists()
