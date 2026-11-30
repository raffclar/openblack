#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Tests of make_tiers.py with made-up traces, and the check that web/page/asset-tiers.json is the output of its traces."""

import json
import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import make_tiers  # noqa: E402

BLOCK = 1024 * 1024
REPOSITORY = pathlib.Path(__file__).resolve().parents[2]
COMMITTED = REPOSITORY / "web" / "page" / "asset-tiers.json"


def trace(scenario, reads):
    return {
        "format": 1, "scenario": scenario, "build": "test", "block_size": BLOCK,
        "phases": make_tiers.PHASES[:make_tiers.TRACE_PHASES], "marks": [],
        "reads": [{"path": path, "size": size, "block": block, "phase": phase, "t": t}
                  for path, size, block, phase, t in reads],
    }


class MakeTiersTest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.folder.name)

    def tearDown(self):
        self.folder.cleanup()

    def write(self, name, value):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(value), encoding="utf-8")
        return path

    def test_phase_order_and_blocks(self):
        new_player = trace("land1-new-player", [
            ("Data/logo.bik", 10, 0, 0, 1.0),
            ("Data/pre_intro.bik", 10, 0, 1, 2.0),
            ("Scripts/Late.txt", 10, 0, 4, 3.0),
            ("Audio/Music/a.sad", 3 * BLOCK, 0, 2, 4.0),
            ("Data/tips.bik", 10, 0, 2, 5.0),
            ("Audio/Music/a.sad", 3 * BLOCK, 2, 4, 6.0),
            ("Data/Big.g3d", 2 * BLOCK, 0, 2, 7.0),
            ("Data/Big.g3d", 2 * BLOCK, 1, 2, 7.5),
        ])
        # A returning player reads the late script at the start: the earlier phase wins
        returning = trace("land1-returning", [
            ("scripts/late.txt", 10, 0, 0, 0.5),
        ])
        land2 = trace("land2", [
            ("Data/Landscape/Land2.lnd", 10, 0, 3, 1.0),
            ("Data/logo.bik", 10, 0, 0, 1.5),
            ("Data/Landscape/Land2.fot", 10, 0, 3, 2.0),
        ])
        out = self.root / "page" / "asset-tiers.json"
        paths = [self.write("page/traces/a.json", new_player), self.write("page/traces/b.json", returning)]
        later = [self.write("page/traces/land2.json", land2)]
        tiers = json.loads(make_tiers.build(out, paths, later))
        files = tiers["files"]
        self.assertEqual(tiers["start_phases"], 4)
        self.assertEqual(tiers["made_from"], {"start": ["traces/a.json", "traces/b.json"], "later": ["traces/land2.json"]})
        self.assertEqual(files["data/logo.bik"], {"phase": 0, "order": 0})
        self.assertEqual(files["data/pre_intro.bik"], {"phase": 1, "order": 0})
        self.assertEqual(files["scripts/late.txt"], {"phase": 0, "order": 1})
        # The music bank: block 0 at the startup, block 2 in play, block 1 never
        self.assertEqual(files["audio/music/a.sad"], {"phase": 2, "order": 0, "blocks": [[2, 0, 1], [4, 2, 1]]})
        # A file that the startup reads whole has no blocks
        self.assertEqual(files["data/big.g3d"], {"phase": 2, "order": 2})
        self.assertEqual(files["data/tips.bik"]["order"], 1)
        # The landscape of land 2 is "later", the logo is a start file already
        self.assertEqual(tiers["lands"], {"land2": ["data/landscape/land2.lnd", "data/landscape/land2.fot"]})
        self.assertEqual(files["data/landscape/land2.lnd"], {"phase": 5, "order": 0})

    def test_only_music_banks_get_blocks(self):
        start = trace("land1", [
            ("Audio/Dialogue/SpellDialogue.sad", 3 * BLOCK, 0, 2, 1.0),
            ("Audio/Dialogue/SpellDialogue.sad", 3 * BLOCK, 1, 3, 2.0),
            ("Audio/SFX/Creature/BApe.sad", 3 * BLOCK, 0, 2, 3.0),
            ("Audio/Music/Align/Good.sad", 3 * BLOCK, 0, 2, 4.0),
            ("Audio/Music/Align/Good.sad", 3 * BLOCK, 2, 2, 5.0),
        ])
        out = self.root / "asset-tiers.json"
        files = json.loads(make_tiers.build(out, [self.write("traces/a.json", start)], []))["files"]
        # The dialogue and the sound effects come whole in the first phase in which the game reads them
        self.assertEqual(files["audio/dialogue/spelldialogue.sad"], {"phase": 2, "order": 0})
        self.assertEqual(files["audio/sfx/creature/bape.sad"], {"phase": 2, "order": 1})
        self.assertEqual(files["audio/music/align/good.sad"],
                         {"phase": 2, "order": 2, "blocks": [[2, 0, 1], [2, 2, 1]]})

    def test_mesh_pack_pictures_come_after_the_start(self):
        # The index of the pack (blocks 5 and 6) first, one block after the other, then the pictures (blocks 0 to 5)
        size = 7 * BLOCK
        start = trace("land1", [
            ("Data/AllMeshes.g3d", size, 5, 2, 1.0),
            ("Data/AllMeshes.g3d", size, 6, 2, 1.1),
            ("Data/AllMeshes.g3d", size, 0, 2, 3.0),
            ("Data/AllMeshes.g3d", size, 5, 2, 3.5),
            ("Data/AllMeshes.g3d", size, 1, 2, 4.0),
            ("Data/AllMeshes.g3d", size, 2, 3, 5.0),
        ])
        out = self.root / "asset-tiers.json"
        files = json.loads(make_tiers.build(out, [self.write("traces/a.json", start)], []))["files"]
        self.assertEqual(files["data/allmeshes.g3d"], {"phase": 2, "order": 0, "blocks": [[4, 0, 3], [2, 5, 2]]})
        # A read of the whole pack in one run keeps the pack whole
        whole = trace("land1", [
            ("Data/AllMeshes.g3d", 2 * BLOCK, 0, 2, 1.0),
            ("Data/AllMeshes.g3d", 2 * BLOCK, 1, 2, 1.1),
        ])
        files = json.loads(make_tiers.build(out, [self.write("traces/b.json", whole)], []))["files"]
        self.assertEqual(files["data/allmeshes.g3d"], {"phase": 2, "order": 0})

    def test_index_run(self):
        self.assertEqual(make_tiers.index_run({5: (0, 1.0), 6: (0, 1.1), 0: (0, 2.0), 7: (0, 3.0)}), {5, 6})
        self.assertEqual(make_tiers.index_run({0: (0, 1.0), 1: (0, 1.0), 2: (0, 1.0)}), {0, 1, 2})
        self.assertEqual(make_tiers.index_run({}), set())

    def test_film_music_comes_before_its_film(self):
        start = trace("land1", [
            ("Data/logo.bik", 10, 0, 0, 1.0),
            ("Data/pre_intro.bik", 2 * BLOCK, 0, 1, 100.0),
            ("Data/pre_intro.bik", 2 * BLOCK, 1, 1, 100.1),
            ("Audio/Music/Intro/trailer.sad", 10, 0, 1, 133.0),
            ("Data/tips.bik", 10, 0, 2, 5000.0),
            # The music that starts more than FILM_MUSIC_MS after a film is not the music of the film
            ("Audio/Music/Intro/intro.sad", 10, 0, 2, 5000.0 + make_tiers.FILM_MUSIC_MS + 1),
            # A film of another phase does not move the music
            ("Audio/Music/Late.sad", 10, 0, 3, 5000.5),
        ])
        out = self.root / "asset-tiers.json"
        files = json.loads(make_tiers.build(out, [self.write("traces/a.json", start)], []))["files"]
        self.assertEqual(files["audio/music/intro/trailer.sad"], {"phase": 1, "order": 0})
        self.assertEqual(files["data/pre_intro.bik"], {"phase": 1, "order": 1})
        self.assertEqual(files["data/tips.bik"], {"phase": 2, "order": 0})
        self.assertEqual(files["audio/music/intro/intro.sad"], {"phase": 2, "order": 1})
        self.assertEqual(files["audio/music/late.sad"], {"phase": 3, "order": 0})

    def test_streamed_textures_come_after_the_start(self):
        large = make_tiers.STREAMED_TEXTURE_MIN_BYTES + 1
        start = trace("land1", [
            ("Data/Textures/Bark.raw", large, 0, 2, 1.0),
            ("Data/Textures/Barka.raw", large, 0, 2, 2.0),
            # A small grey picture whose texels the game reads does not stream
            ("Data/Textures/Smallbump.raw", make_tiers.STREAMED_TEXTURE_MIN_BYTES, 0, 2, 3.0),
            # The game loads the sky directly and waits for it
            ("Data/Textures/Sky.raw", large, 0, 2, 4.0),
            ("Data/Textures/Skya.raw", large, 0, 3, 5.0),
            # Only the raw textures of Data/Textures stream
            ("Data/Textures/Sub/Rock.raw", large, 0, 2, 6.0),
            ("Data/Rock.raw", large, 0, 2, 7.0),
            ("Data/Textures/Rock.tga", large, 0, 2, 8.0),
            ("Data/Textures/Moss.raw", large, 0, 3, 9.0),
            ("Scripts/Late.txt", 10, 0, 4, 0.5),
        ])
        land2 = trace("land2", [("Data/Textures/Land2Only.raw", large, 0, 3, 1.0)])
        out = self.root / "asset-tiers.json"
        tiers = json.loads(make_tiers.build(out, [self.write("traces/a.json", start)],
                                            [self.write("traces/land2.json", land2)]))
        files = tiers["files"]
        soon = make_tiers.PHASES.index("land-soon")
        self.assertEqual(soon, tiers["start_phases"])
        # The streamed textures come after the start, in the order of the first reads
        self.assertEqual(files["scripts/late.txt"], {"phase": soon, "order": 0})
        self.assertEqual(files["data/textures/bark.raw"], {"phase": soon, "order": 1})
        self.assertEqual(files["data/textures/barka.raw"], {"phase": soon, "order": 2})
        self.assertEqual(files["data/textures/moss.raw"], {"phase": soon, "order": 3})
        self.assertEqual(files["data/textures/smallbump.raw"]["phase"], 2)
        self.assertEqual(files["data/textures/sky.raw"]["phase"], 2)
        self.assertEqual(files["data/textures/skya.raw"]["phase"], 3)
        self.assertEqual(files["data/textures/sub/rock.raw"]["phase"], 2)
        self.assertEqual(files["data/rock.raw"]["phase"], 2)
        self.assertEqual(files["data/textures/rock.tga"]["phase"], 2)
        # A texture of a later trace stays later
        self.assertEqual(files["data/textures/land2only.raw"]["phase"], make_tiers.LATER_PHASE)

    def test_direct_textures_are_raw_texture_stems(self):
        for stem in make_tiers.DIRECT_TEXTURES:
            self.assertTrue(make_tiers.STREAMED_TEXTURE.match(f"data/textures/{stem}.raw"), stem)
            self.assertFalse(make_tiers.streams_late(f"data/textures/{stem}.raw", 1 << 20), stem)
        # The 19 textures that the game loads directly, and the texture that it never loads
        self.assertEqual(len(make_tiers.DIRECT_TEXTURES), 20)

    def test_drawn_textures_with_an_alpha_stream(self):
        # The game draws these through the streamed load, so they come after the start
        for stem in ["leash", "leasha", "s_gesture0", "s_gesture0a", "s_gesture1", "s_gesture1a", "s_spritesheet2",
                     "s_spritesheet2a", "s_hand_flow", "s_hand_flowa", "s_vortexbasealphacopy", "s_vortexbasealphacopya",
                     "s_vortexbasemultiring", "s_vortexbasemultiringa", "s_volcano_base", "s_volcano_basea",
                     "s_volcano_base_alpha", "s_volcano_base_alphaa"]:
            self.assertTrue(make_tiers.streams_late(f"data/textures/{stem}.raw", 1 << 16), stem)

    def test_check_finds_a_stale_file(self):
        out = self.root / "asset-tiers.json"
        start = self.write("traces/a.json", trace("land1", [("Data/a.txt", 10, 0, 0, 1.0)]))
        self.assertEqual(make_tiers.main(["--out", str(out), "--start", str(start)]), 0)
        self.assertEqual(make_tiers.main(["--check", str(out)]), 0)
        self.write("traces/a.json", trace("land1", [("Data/a.txt", 10, 0, 2, 1.0)]))
        self.assertEqual(make_tiers.main(["--check", str(out)]), 1)

    def test_incorrect_trace(self):
        bad = trace("land1", [("Data/a.txt", 10, 0, 7, 1.0)])
        path = self.write("traces/bad.json", bad)
        with self.assertRaises(make_tiers.TraceError):
            make_tiers.read_trace(path)
        other = trace("land1", [])
        other["phases"] = ["boot"]
        with self.assertRaises(make_tiers.TraceError):
            make_tiers.read_trace(self.write("traces/other.json", other))

    @unittest.skipUnless(COMMITTED.exists(), "the page has no tiers file yet")
    def test_committed_tiers_are_the_output_of_their_traces(self):
        committed = COMMITTED
        self.assertEqual(make_tiers.main(["--check", str(committed)]), 0)


if __name__ == "__main__":
    unittest.main()
