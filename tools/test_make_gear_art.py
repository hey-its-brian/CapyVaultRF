"""Tests for tools/make_gear_art.py."""

import make_gear_art as gear


def test_icon_is_16_rows_of_16():
    assert len(gear.ICON_ROWS) == 16
    assert all(len(row) == 16 and set(row) <= {".", "X"} for row in gear.ICON_ROWS)


def test_icon_packs_to_drawbitmap_bytes():
    data = gear.icon().tobytes()
    assert len(data) == 32
    # Row 0 is "......XXXX......": bits 6 to 9 set, MSB first.
    assert data[0:2] == bytes([0x03, 0xC0])


def test_loading_frames_turn_the_cog_only():
    frames = gear.loading_frames()
    assert len(frames) == gear.LOADING_FRAMES
    assert all(f.size == (gear.LOADING_SIZE, gear.LOADING_SIZE) for f in frames)
    # Every frame differs from the first (the cog moved)...
    assert all(f.tobytes() != frames[0].tobytes() for f in frames[1:])
    # ...but the capybara in the middle never changes.
    box = (30, 30, 70, 70)
    middles = {f.crop(box).tobytes() for f in frames}
    assert len(middles) == 1


def test_header_declares_every_frame():
    text = gear.header_text(gear.loading_frames(), gear.icon())
    assert "#define VAULT_LOADING_FRAMES 10" in text
    assert text.count("  {\n") == gear.LOADING_FRAMES
    assert "vault_art_gear16[] PROGMEM" in text
