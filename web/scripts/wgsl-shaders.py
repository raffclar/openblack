# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Writes the WGSL code of each shader of a web build into one JSON file, for the test page wgsl-check/index.html.

Usage: python -I wgsl-shaders.py <web build folder> <shaders.json>

The web build keeps each compiled shader as a C header (include/generated/shaders/wgsl and imgui/wgsl). The header
has the bytes of the bgfx shader file; the WGSL text is the part after its size. The script finds the text by its
size and its content: printable characters and at least one function.
"""

import glob
import json
import os
import re
import sys


def wgsl_of(data):
    """The WGSL text in the bytes of one bgfx shader file, or None"""
    for at in range(8, len(data) - 4):
        size = int.from_bytes(data[at : at + 4], "little")
        if size <= 64 or size > len(data) - at - 4:
            continue
        code = data[at + 4 : at + 4 + size]
        if b"fn " in code and all(byte in (9, 10, 13) or 32 <= byte < 127 for byte in code):
            return code.decode()
    return None


def main():
    build, out = sys.argv[1], sys.argv[2]
    root = os.path.join(build, "include", "generated", "shaders")
    shaders = {}
    for path in sorted(
        glob.glob(os.path.join(root, "wgsl", "*.sc.bin.h"))
        + glob.glob(os.path.join(root, "imgui", "wgsl", "*.sc.bin.h"))
    ):
        text = open(path, encoding="utf-8").read()
        data = bytes(int(value, 16) for value in re.findall(r"0x([0-9a-fA-F]{2})", text))
        code = wgsl_of(data)
        name = os.path.relpath(path, root).replace("\\", "/")
        if code is None:
            sys.exit(f"wgsl-shaders: no WGSL text in {name}")
        shaders[name] = code
    with open(out, "w", encoding="utf-8") as file:
        json.dump(shaders, file)
    print(f"wgsl-shaders: {len(shaders)} shaders in {out}")


if __name__ == "__main__":
    main()
