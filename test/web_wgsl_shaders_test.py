# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Tests of the rule that finds the WGSL text in the bytes of a bgfx shader file (web/scripts/wgsl-shaders.py).

The tests use made-up shader files, not the files of a build.
"""

import importlib.util
import os
import struct
import unittest

k_Script = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "web", "scripts", "wgsl-shaders.py")
k_Spec = importlib.util.spec_from_file_location("wgsl_shaders", k_Script)
wgsl_shaders = importlib.util.module_from_spec(k_Spec)
k_Spec.loader.exec_module(wgsl_shaders)

k_Code = b"@fragment fn main() -> @location(0) vec4<f32> {\n\treturn vec4<f32>(1.0, 0.0, 0.0, 1.0);\n}\n"


def shader_file(code, uniforms=b""):
    """A made-up bgfx shader file: the magic, two hashes, the uniforms, the size of the code, the code and a zero"""
    return (
        b"FSH\x0d"
        + struct.pack("<II", 0x12345678, 0x9ABCDEF0)
        + uniforms
        + struct.pack("<I", len(code))
        + code
        + b"\x00"
    )


class WgslOfTest(unittest.TestCase):
    def test_finds_the_code_after_its_size(self):
        self.assertEqual(wgsl_shaders.wgsl_of(shader_file(k_Code)), k_Code.decode())

    def test_finds_the_code_after_the_uniforms(self):
        uniforms = struct.pack("<H", 1) + bytes([9]) + b"u_invView" + bytes([4, 1, 0, 0, 4, 0, 0, 0])
        self.assertEqual(wgsl_shaders.wgsl_of(shader_file(k_Code, uniforms)), k_Code.decode())

    def test_gives_none_for_binary_code(self):
        self.assertIsNone(wgsl_shaders.wgsl_of(shader_file(bytes(range(256)))))

    def test_gives_none_for_text_with_no_function(self):
        self.assertIsNone(wgsl_shaders.wgsl_of(shader_file(b"struct S { a : f32, }\n" * 8)))


if __name__ == "__main__":
    unittest.main()
