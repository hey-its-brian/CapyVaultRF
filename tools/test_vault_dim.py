"""Host test for the scanline dim rule in ESP32-DIV/VaultDim.h."""

import subprocess
from pathlib import Path

import pytest

SKETCH = Path(__file__).resolve().parent.parent / "ESP32-DIV"

# Prints one line per input: the RGB565 result and the RGB332 result.
PROGRAM = r"""
#include <cstdio>
#include "VaultDim.h"

int main() {
  for (uint32_t c = 0; c <= 0xFFFF; ++c) {
    printf("%u %u\n", (unsigned)vaultDim((uint16_t)c),
           (unsigned)vaultDim332((uint8_t)c));
  }
  return 0;
}
"""


def fields565(c):
    return (c >> 11) & 0x1F, (c >> 5) & 0x3F, c & 0x1F


def fields332(c):
    return (c >> 5) & 0x07, (c >> 2) & 0x07, c & 0x03


@pytest.fixture(scope="module")
def tables(tmp_path_factory):
    tmp = tmp_path_factory.mktemp("vaultdim")
    src = tmp / "dim.cpp"
    exe = tmp / "dim"
    src.write_text(PROGRAM)
    subprocess.run(
        ["c++", "-std=c++11", "-Wall", "-Werror", "-I", str(SKETCH), str(src), "-o", str(exe)],
        check=True,
    )
    out = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout
    rows = [line.split() for line in out.splitlines()]
    return [int(r[0]) for r in rows], [int(r[1]) for r in rows]


def test_black_stays_black(tables):
    assert tables[0][0x0000] == 0x0000


def test_white_scales_each_field(tables):
    assert fields565(tables[0][0xFFFF]) == (24, 50, 24)


def test_known_green(tables):
    assert fields565(0x47EA) == (8, 63, 10)
    assert tables[0][0x47EA] == 0x3648
    assert fields565(0x3648) == (6, 50, 8)


def test_no_field_gets_brighter(tables):
    for c, d in enumerate(tables[0]):
        assert all(o <= i for o, i in zip(fields565(d), fields565(c))), hex(c)


def test_332_rounds_to_nearest_so_dim_colors_do_not_vanish(tables):
    # Used for the 8-bit GPS sprite: 3-bit fields are too coarse to floor.
    for c in range(256):
        for before, after in zip(fields332(c), fields332(tables[1][c])):
            assert after == (before * 205 + 128) >> 8
            assert after <= before
            assert (after == 0) == (before == 0)
