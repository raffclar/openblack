#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Makes the pinned data of the model light's factor, in test/oracle/data:

- model_light_factor.txt: the factor, of 256, that a vertex's colour is lit by, from the vertex's normal and the
  light's direction in the model's space. The game adds the z and x parts first, then the y part, times 255, rounds
  the result to the nearest whole number and then adds the ambient (90).

The factor comes from the game's own instructions in the lit draw of a mesh part (a slice of the function).

Usage: python tools/oracle/cases/model_light_cases.py [output folder]   (default: test/oracle/data)
The random inputs come from a fixed seed, so a second run gives the same file (except the date line).
"""

from __future__ import annotations

import math
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from oracle import Oracle, f2u, write_pinned  # noqa: E402

ROOT = Path(__file__).resolve().parents[3]

# The game's code (BW1W120, runblack.exe 1.20)
FACTOR_FIRST = 0x84BB90  # the lit draw of a mesh part: loads the light's z part
FACTOR_AFTER = 0x84BBE7  # the first instruction after the factor is in EAX
LIGHT = 0xF03140  # the light's direction in the model's space, three floats
NORMAL = 0x14  # the vertex's normal, at [esi + 0x14]
ROUND_SLOT = -0x2C  # [ebp - 0x2c], a float
INTENSITY_POINTER = -0x30  # [ebp - 0x30], points at [ebp - 0x10]
INTENSITY = -0x10

COLUMNS = ["normal_x", "normal_y", "normal_z", "light_x", "light_y", "light_z", "factor"]


class Slice:
    """Runs the instructions of the lit draw that work out the factor, with the inputs in memory."""

    def __init__(self, oracle: Oracle):
        o = self.o = oracle
        self.code = o.base + o.image_size - 0x200
        self.out = o.alloc(0x10)
        self.vertex = o.alloc(0x40)
        self.frame = o.alloc(0x100) + 0x80

    def factor(self, normal: list[int], light: list[int]) -> int:
        o = self.o
        o.write_u32(LIGHT, *light)
        o.write_u32(self.vertex + NORMAL, *normal)
        o.write_u32(self.frame + INTENSITY_POINTER, self.frame + INTENSITY)
        code = bytearray(b"\x55\x53\x56\x57")  # push ebp, ebx, esi, edi
        code += b"\xbe" + struct.pack("<I", self.vertex)  # mov esi, vertex
        code += b"\xbd" + struct.pack("<I", self.frame)  # mov ebp, frame
        jump = self.code + len(code)
        code += b"\xe9" + struct.pack("<i", FACTOR_FIRST - (jump + 5))  # jmp first
        back = self.code + len(code)
        code += b"\xa3" + struct.pack("<I", self.out)  # mov [out], eax
        code += b"\x5f\x5e\x5b\x5d\xc3"  # pop edi, esi, ebx, ebp; ret
        o.write(self.code, bytes(code))
        o.write(FACTOR_AFTER, b"\x68" + struct.pack("<I", back) + b"\xc3")  # push back; ret
        o.call(self.code)
        return o.read_u32(self.out)[0]


def unit(rng: random.Random) -> list[float]:
    while True:
        v = [rng.uniform(-1.0, 1.0) for _ in range(3)]
        length = math.sqrt(sum(part * part for part in v))
        if 0.01 < length <= 1.0:
            return [part / length for part in v]


def main(argv: list[str]) -> int:
    out = Path(argv[0]) if argv else ROOT / "test" / "oracle" / "data"
    pick = random.Random(0x0B00_8BA9)
    cases = [
        ([0.0, 1.0, 0.0], [0.0, 1.0, 0.0]),
        ([1.0, 0.0, 0.0], [0.0, 1.0, 0.0]),
        ([0.0, -1.0, 0.0], [0.0, 1.0, 0.0]),
    ]
    # Halves of 255ths, where the rounding to even shows
    cases += [([0.0, (k + 0.5) / 255.0, 0.0], [0.0, 1.0, 0.0]) for k in range(-255, 255)]
    cases += [(unit(pick), unit(pick)) for _ in range(5000)]
    # Normals as the meshes store them, not unit long
    cases += [([pick.uniform(-1.2, 1.2) for _ in range(3)], unit(pick)) for _ in range(1000)]
    rows = []
    with Oracle() as o:
        part = Slice(o)
        for normal, light in cases:
            n = [f2u(value) for value in normal]
            l = [f2u(value) for value in light]
            rows.append(n + l + [part.factor(n, l)])
    count = write_pinned(
        out / "model_light_factor.txt",
        "The model light's factor, of 256, for a vertex's normal and the light's direction",
        [
            "normal_* and light_* are the bits of the floats in the model's space; factor is the whole number the",
            "colour is multiplied by before the shift by 8.",
        ],
        COLUMNS,
        rows,
    )
    print(f"{count} rows")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
