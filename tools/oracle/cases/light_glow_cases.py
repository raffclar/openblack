#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Makes the pinned data of the glows of the lights of the .glw files, in test/oracle/data:

- light_glow.txt: the base size of a light's glow from its colour and its size, and the colour byte of each channel.
  The base size is the length of the colour times the size times 0.05; the halo is two times it and the centre 1.2
  times it. The colour byte is the channel times 128, cut to a whole number and kept in 0 to 255.

The base size comes from the game's own instructions in the glow draw (a slice of the function). The colour bytes come
from the game's small function that turns a channel into a byte.

Usage: python tools/oracle/cases/light_glow_cases.py [output folder]   (default: test/oracle/data)
The random inputs come from a fixed seed, so a second run gives the same file (except the date line).
"""

from __future__ import annotations

import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from oracle import Oracle, f2u, write_pinned  # noqa: E402

ROOT = Path(__file__).resolve().parents[3]

# The game's code (BW1W120, runblack.exe 1.20)
SIZE_FIRST = 0x83D9AF  # the glow draw: loads the light's colour
SIZE_AFTER = 0x83D9EA  # the first instruction after the base size is stored at [esp + 0x20]
COLOUR_BYTE = 0x83D820  # stdcall (float channel) -> eax
SIZE_OUT = 0x20
SCALE_ARG = 0xAC  # the draw's scale argument; the light list draw always gives 1

# The light's fields
RED = 0x08
GREEN = 0x0C
BLUE = 0x10
EMITTER_SIZE = 0xC0

COLUMNS = ["red", "green", "blue", "size", "base", "red_byte", "green_byte", "blue_byte"]


class Slice:
    """Runs the instructions of the glow draw that work out the base size, with the inputs in memory."""

    FRAME = 0x100

    def __init__(self, oracle: Oracle):
        o = self.o = oracle
        self.code = o.base + o.image_size - 0x200
        self.out = o.alloc(0x10)
        self.light = o.alloc(0x100)
        self.manager = o.alloc(0x40)
        o.write_u32(self.manager + 0x18, o.alloc(0x40))

    def base(self, red: int, green: int, blue: int, size: int) -> int:
        o = self.o
        o.write_u32(self.light + RED, red)
        o.write_u32(self.light + GREEN, green)
        o.write_u32(self.light + BLUE, blue)
        o.write_u32(self.light + EMITTER_SIZE, size)
        code = bytearray(b"\x55\x53\x56\x57")  # push ebp, ebx, esi, edi
        code += b"\x81\xec" + struct.pack("<I", self.FRAME)  # sub esp, FRAME
        code += b"\xc7\x84\x24" + struct.pack("<iI", SCALE_ARG, f2u(1.0))  # mov [esp + 0xAC], 1.0
        code += b"\xbb" + struct.pack("<I", self.light)  # mov ebx, light
        code += b"\xbd" + struct.pack("<I", self.manager)  # mov ebp, manager
        jump = self.code + len(code)
        code += b"\xe9" + struct.pack("<i", SIZE_FIRST - (jump + 5))  # jmp first
        back = self.code + len(code)
        code += b"\x8b\x84\x24" + struct.pack("<i", SIZE_OUT)  # mov eax, [esp + 0x20]
        code += b"\xa3" + struct.pack("<I", self.out)  # mov [out], eax
        code += b"\x81\xc4" + struct.pack("<I", self.FRAME)  # add esp, FRAME
        code += b"\x5f\x5e\x5b\x5d\xc3"  # pop edi, esi, ebx, ebp; ret
        o.write(self.code, bytes(code))
        o.write(SIZE_AFTER, b"\x68" + struct.pack("<I", back) + b"\xc3")  # push back; ret
        o.call(self.code)
        return o.read_u32(self.out)[0]


def main(argv: list[str]) -> int:
    out = Path(argv[0]) if argv else ROOT / "test" / "oracle" / "data"
    pick = random.Random(0x0B00_6170)
    cases = []
    for colour in [(1.0, 0.65, 0.0), (0.5, 1.37, 2.5), (0.5, 0.84, 1.52), (0.5, 0.83, 0.49), (1.0, 1.0, 1.0)]:
        for size in (0.0, 1.0, 8.0, 100.0):
            cases.append([f2u(colour[0]), f2u(colour[1]), f2u(colour[2]), f2u(size)])
    cases += [[f2u(-1.0), f2u(2.1), f2u(1.999), f2u(3.0)], [f2u(0.0), f2u(0.0), f2u(0.0), f2u(50.0)]]
    for _ in range(3000):
        cases.append([f2u(pick.uniform(0.0, 3.0)) for _ in range(3)] + [f2u(pick.uniform(0.0, 200.0))])
    rows = []
    with Oracle() as o:
        part = Slice(o)
        for red, green, blue, size in cases:
            base = part.base(red, green, blue, size)
            colour_bytes = [o.call(COLOUR_BYTE, args=[channel]).eax for channel in (red, green, blue)]
            rows.append([red, green, blue, size, base] + colour_bytes)
    count = write_pinned(
        out / "light_glow.txt",
        "The glows of the lights of the .glw files: the base size and the colour bytes",
        [
            "red, green, blue and size are the bits of the light's floats; base is the bits of the base size;",
            "red_byte, green_byte and blue_byte are the bytes the glow's colour takes.",
        ],
        COLUMNS,
        rows,
    )
    print(f"{count} rows")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
