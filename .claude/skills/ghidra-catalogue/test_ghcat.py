# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Unit tests of the game check of ghcat.py: a made-up bridge, a made-up catalogue, and no Ghidra."""

import json
import os
import struct
import subprocess
import sys
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit

HERE = Path(__file__).resolve().parent
PROGRAMS = json.loads((HERE / "programs.json").read_text(encoding="utf-8"))
ADDRESS = "00401000"


def segments_text(key, extra="tdb: ffdff000 - ffdfffff"):
    # The bridge gives a name once for each segment; programs.json marks a repeated name with "#2".
    lines = [
        f"{name.split('#')[0]}: {int(at, 16):08x} - {int(at, 16) + 0xFFF:08x}"
        for name, at in PROGRAMS[key]["segments"].items()
    ]
    return "\n".join(["Headers: 00400000 - 00400fff", *lines, extra])


class Bridge(ThreadingHTTPServer):
    """Serves one program. With "then", another program opens after the first disassembly."""

    def __init__(self, segments, then=None):
        self.segments, self.then, self.asked = segments, then, []
        super().__init__(("127.0.0.1", 0), BridgeHandler)


class BridgeHandler(BaseHTTPRequestHandler):
    def do_GET(self):
        path = urlsplit(self.path).path.strip("/")
        self.server.asked.append(path)
        answer = {
            "segments": self.server.segments,
            "get_function_by_address": f"Function: Walk at {ADDRESS}\nSignature: void Walk(void)\n"
            f"Body: {ADDRESS} - 00401010",
            "decompile_function": "void Walk(void)\n{\n}",
            "disassemble_function": f"{ADDRESS}: RET",
            "xrefs_to": "From 00402000 in Run [READ]",
        }.get(path, "")
        if path == "disassemble_function" and self.server.then is not None:
            self.server.segments = self.server.then
        self.send_response(200)
        self.end_headers()
        self.wfile.write(answer.encode())

    def log_message(self, *_):
        pass


class GameCheck(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.root = self.folder / "catalogue"
        self.root.mkdir()
        subprocess.run(["git", "init", "-q", "-b", "main", self.root], check=True)
        for key, value in (("user.name", "Test"), ("user.email", "test@example.com"), ("core.hooksPath", "/dev/null")):
            subprocess.run(["git", "-C", self.root, "config", key, value], check=True)
        self.settings = self.folder / "settings.json"
        self.settings.write_text("{}", encoding="utf-8")

    def serve(self, segments, then=None):
        bridge = Bridge(segments, then)
        self.addCleanup(bridge.server_close)
        thread = threading.Thread(target=bridge.serve_forever)
        thread.start()
        self.addCleanup(thread.join)
        self.addCleanup(bridge.shutdown)
        return bridge

    def ask(self, bridge, *args, **environment):
        port = bridge.server_address[1] if bridge else 1
        kept = {k: v for k, v in os.environ.items() if not k.startswith("GHCAT_")}
        environment = kept | {
            "OPENBLACK_CONFIG": str(self.settings),
            "GHCAT_ROOT": str(self.root),
            "GHCAT_BRIDGE": f"http://127.0.0.1:{port}",
            "GHCAT_DOCS": str(self.folder / "none"),
            **environment,
        }
        return subprocess.run(
            [sys.executable, HERE / "ghcat.py", *args], env=environment, capture_output=True, text=True
        )

    def entries(self):
        return sorted(str(p.relative_to(self.root)) for p in self.root.rglob("*.md"))

    def test_the_known_programs_differ(self):
        seen = [tuple(sorted(program["segments"].items())) for program in PROGRAMS.values()]
        self.assertEqual(len(seen), len(set(seen)))

    def test_each_game_keeps_the_same_address_in_its_own_folder(self):
        base = self.ask(self.serve(segments_text("base")), "get", ADDRESS, "--by", "lane")
        self.assertEqual(base.returncode, 0, base.stderr)
        named = self.ask(None, "get", ADDRESS, "--game", "base")
        self.assertTrue(named.stdout.startswith("CACHED"), named.stderr)
        isle = self.ask(self.serve(segments_text("creature-isle")), "get", ADDRESS, "--game", "creature-isle")
        self.assertEqual(isle.returncode, 0, isle.stderr)
        self.assertEqual(self.entries(), [f"BW1W120/fn/{ADDRESS}.md", f"CreatureIsle/fn/{ADDRESS}.md"])
        self.assertNotIn("game:", (self.root / self.entries()[0]).read_text())
        self.assertIn('game: "creature-isle"', (self.root / self.entries()[1]).read_text())
        log = subprocess.run(["git", "-C", self.root, "log", "-1", "--format=%b"], capture_output=True, text=True)
        self.assertIn("Game: creature-isle.", log.stdout)

    def test_the_program_of_the_other_game_is_refused(self):
        for served, game in (("base", "creature-isle"), ("creature-isle", "base")):
            for command in (["get", ADDRESS], ["get", "Walk"], ["xrefs", ADDRESS, "--write"], ["program"]):
                bridge = self.serve(segments_text(served))
                result = self.ask(bridge, *command, "--game", game)
                self.assertEqual(result.returncode, 3, command)
                self.assertIn(f"serves {served}, not {game}", result.stderr)
                self.assertEqual(set(bridge.asked), {"segments"})
        self.assertEqual(self.entries(), [])

    def test_a_program_that_is_not_known_is_refused(self):
        moved = segments_text("base").replace(".rdata: 008a9000", ".rdata: 008b0000")
        for text in ("", "No program loaded", "<h1>404 Not Found</h1>", moved):
            self.assertEqual(self.ask(self.serve(text), "get", ADDRESS).returncode, 3, text)
        self.assertNotEqual(self.ask(None, "get", ADDRESS).returncode, 0)
        self.assertEqual(self.entries(), [])

    def test_a_program_that_opens_during_the_fetch_is_refused(self):
        bridge = self.serve(segments_text("base"), then=segments_text("creature-isle"))
        self.assertEqual(self.ask(bridge, "get", ADDRESS).returncode, 3)
        self.assertEqual(self.entries(), [])

    def test_an_unknown_game_is_an_error_before_any_request(self):
        bridge = self.serve(segments_text("base"))
        for name in ("CI", "creature_isle", "bw2"):
            result = self.ask(bridge, "get", ADDRESS, "--game", name)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("unknown game", result.stderr)
        self.assertEqual(bridge.asked, [])

    def test_a_library_has_its_own_check_and_never_selects_a_game(self):
        library = self.serve(segments_text("QMixer"))
        self.assertEqual(self.ask(library, "get", ADDRESS, GHCAT_BINARY="QMixer").returncode, 0)
        self.assertEqual(self.entries(), [f"QMixer/fn/{ADDRESS}.md"])
        base = self.serve(segments_text("base"))
        self.assertEqual(self.ask(base, "program", GHCAT_BINARY="QMixer").returncode, 3)
        self.assertEqual(self.ask(base, "program", GHCAT_BINARY="Other").returncode, 3)
        self.assertIn("use --game creature-isle", self.ask(base, "program", GHCAT_BINARY="CreatureIsle").stderr)
        self.assertNotEqual(self.ask(base, "program", "--game", "base", GHCAT_BINARY="QMixer").returncode, 0)

    def test_an_entry_in_the_folder_of_the_other_game_is_an_error(self):
        self.ask(self.serve(segments_text("base")), "get", ADDRESS)
        wrong = self.root / "CreatureIsle" / "fn" / f"{ADDRESS}.md"
        wrong.parent.mkdir(parents=True)
        wrong.write_text((self.root / f"BW1W120/fn/{ADDRESS}.md").read_text(encoding="utf-8"), encoding="utf-8")
        for command in (["get", ADDRESS], ["note", ADDRESS, "--comment", "text"]):
            result = self.ask(None, *command, "--game", "creature-isle")
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("wrong folder", result.stderr)

    def test_the_identity_of_a_program_file(self):
        program = bytearray(0x400)
        program[:2] = b"MZ"
        struct.pack_into("<I", program, 0x3C, 0x80)
        program[0x80:0x84] = b"PE\0\0"
        struct.pack_into("<H12xH", program, 0x86, 2, 0xE0)
        struct.pack_into("<H", program, 0x98, 0x10B)
        struct.pack_into("<I", program, 0x98 + 28, 0x400000)
        for i, (name, at) in enumerate(((b".text", 0x1000), (b".data", 0x5000))):
            struct.pack_into("<8sII", program, 0x98 + 0xE0 + 40 * i, name, 0x10, at)
        file = self.folder / "small.exe"
        file.write_bytes(program)
        result = self.ask(None, "identity", str(file))
        self.assertEqual(json.loads(result.stdout)["segments"], {".text": "0x00401000", ".data": "0x00405000"})
        file.write_bytes(b"not a program")
        self.assertNotEqual(self.ask(None, "identity", str(file)).returncode, 0)

    def test_each_mac_program_keeps_the_same_address_in_its_own_folder(self):
        base = self.ask(self.serve(segments_text("base-mac")), "get", ADDRESS, "--platform", "mac", "--by", "lane")
        self.assertEqual(base.returncode, 0, base.stderr)
        self.assertIn("GHCAT BW1M119 ", base.stdout)
        isle = self.serve(segments_text("creature-isle-mac"))
        result = self.ask(isle, "get", ADDRESS, "--game", "creature-isle", "--platform", "mac")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.entries(), [f"BW1M119/fn/{ADDRESS}.md", f"CreatureIsleMac/fn/{ADDRESS}.md"])
        base_text, isle_text = ((self.root / entry).read_text() for entry in self.entries())
        self.assertIn('game: "base"\nplatform: "mac"', base_text)
        self.assertIn('game: "creature-isle"\nplatform: "mac"', isle_text)
        log = subprocess.run(["git", "-C", self.root, "log", "-1", "--format=%b"], capture_output=True, text=True)
        self.assertIn("Game: creature-isle.\nPlatform: mac.", log.stdout)
        named = self.ask(None, "get", ADDRESS, "--platform", "mac")
        self.assertTrue(named.stdout.startswith("CACHED"), named.stderr)

    def test_the_windows_program_is_the_default(self):
        result = self.ask(self.serve(segments_text("base")), "get", ADDRESS, "--platform", "windows")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.entries(), [f"BW1W120/fn/{ADDRESS}.md"])
        self.assertNotIn("platform:", (self.root / self.entries()[0]).read_text())

    def test_each_other_program_is_refused(self):
        programs = {
            "base": [],
            "base-mac": ["--platform", "mac"],
            "creature-isle": ["--game", "creature-isle"],
            "creature-isle-mac": ["--game", "creature-isle", "--platform", "mac"],
        }
        for served in programs:
            for wanted, options in programs.items():
                if wanted == served:
                    continue
                for command in (["get", ADDRESS], ["xrefs", ADDRESS, "--write"], ["program"]):
                    bridge = self.serve(segments_text(served))
                    result = self.ask(bridge, *command, *options)
                    self.assertEqual(result.returncode, 3, (served, wanted, command))
                    self.assertIn(f"REFUSED: the bridge serves {served}, not {wanted}", result.stderr)
                    self.assertEqual(set(bridge.asked), {"segments"})
        self.assertEqual(self.entries(), [])

    def test_a_mac_program_with_one_segment_moved_is_refused(self):
        moved = segments_text("base-mac").replace("PackedData: 109c7b77", "PackedData: 109c7b80")
        self.assertNotEqual(moved, segments_text("base-mac"))
        self.assertEqual(self.ask(self.serve(moved), "get", ADDRESS, "--platform", "mac").returncode, 3)
        self.assertEqual(self.entries(), [])

    def test_an_unknown_platform_is_an_error_before_any_request(self):
        bridge = self.serve(segments_text("base-mac"))
        for name in ("Mac", "macos", "pef", "linux"):
            result = self.ask(bridge, "get", ADDRESS, "--platform", name)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("unknown platform", result.stderr)
        self.assertEqual(bridge.asked, [])

    def test_a_library_never_selects_a_mac_program(self):
        bridge = self.serve(segments_text("creature-isle-mac"))
        result = self.ask(bridge, "program", GHCAT_BINARY="CreatureIsleMac")
        self.assertIn("use --game creature-isle --platform mac", result.stderr)
        result = self.ask(bridge, "program", "--platform", "mac", GHCAT_BINARY="QMixer")
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(bridge.asked, [])

    def test_a_windows_entry_in_a_mac_folder_is_an_error(self):
        self.ask(self.serve(segments_text("base")), "get", ADDRESS)
        text = (self.root / f"BW1W120/fn/{ADDRESS}.md").read_text(encoding="utf-8")
        wrong = self.root / "BW1M119" / "fn" / f"{ADDRESS}.md"
        wrong.parent.mkdir(parents=True)
        wrong.write_text(text.replace('binary: "BW1W120"', 'binary: "BW1M119"'), encoding="utf-8")
        for command in (["get", ADDRESS], ["note", ADDRESS, "--comment", "text"]):
            result = self.ask(None, *command, "--platform", "mac")
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("wrong folder", result.stderr)

    def test_the_identity_of_a_mac_program_file(self):
        program = bytearray(0x200)
        program[:12] = b"Joy!peffpwpc"
        struct.pack_into(">H", program, 32, 3)
        sections = (
            (0, 0x1234, 0x1234, 0x1234, 0x100, 0, 4),  # code: name, total, unpacked, length, offset, kind, alignment
            (0, 0x3000, 0x2001, 0x80, 0x180, 2, 4),  # data that the loader unpacks, with zeros after it
            (0, 0, 0, 0x40, 0xC0, 4, 4),  # the loader section, which Ghidra does not load
        )
        for i, (_, total, unpacked, length, offset, kind, align) in enumerate(sections):
            struct.pack_into(
                ">iIIIIIBBBB", program, 40 + 28 * i, -1, 0, total, unpacked, length, offset, kind, 1, align, 0
            )
        struct.pack_into(">I", program, 0xC0 + 28, 3)  # three imported symbols
        file = self.folder / "Small"
        file.write_bytes(program)
        result = self.ask(None, "identity", str(file))
        self.assertEqual(
            json.loads(result.stdout)["segments"],
            {"Code": "0x10000000", "PackedData": "0x10001240", "PackedData#2": "0x10003241", "IMPORTS": "0x10004240"},
        )
        program[8:12] = b"m68k"
        file.write_bytes(program)
        self.assertNotEqual(self.ask(None, "identity", str(file)).returncode, 0)


if __name__ == "__main__":
    unittest.main()
