# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Unit tests of the game settings of obconfig.py, with settings files that the test makes."""

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

OBCONFIG = Path(__file__).resolve().parent / "obconfig.py"


class Games(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.file = Path(folder.name) / "settings.json"

    def ask(self, settings, *args):
        self.file.write_text(json.dumps(settings), encoding="utf-8")
        environment = dict(os.environ, OPENBLACK_CONFIG=str(self.file))
        return subprocess.run([sys.executable, OBCONFIG, *args], env=environment, capture_output=True, text=True)

    def game(self, settings, name):
        result = self.ask(settings, "game", name)
        self.assertEqual(result.returncode, 0, result.stderr)
        return json.loads(result.stdout)

    def test_an_old_file_with_no_games_gives_the_base_game(self):
        old = {"paths": {"gameData": "/games/first"}, "tools": {"ghidraBinary": "MyProgram"}}
        base = self.game(old, "base")
        self.assertEqual((base["label"], base["gameData"]), ("BW", "/games/first"))
        self.assertEqual((base["ghidraBinary"], base["catalogue"]), ("MyProgram", "MyProgram"))
        self.assertEqual(self.ask(old, "get", "paths.gameData").stdout.strip(), "/games/first")
        self.assertIn("export OB_GAME_DATA=/games/first", self.ask(old, "shell").stdout)

    def test_creature_isle_has_settings_of_its_own(self):
        settings = {
            "paths": {"gameData": "/games/first"},
            "games": {"creature-isle": {"gameData": "/games/isle", "ghidraBinary": "Isle", "catalogue": "IsleNotes"}},
        }
        isle = self.game(settings, "creature-isle")
        self.assertEqual((isle["label"], isle["gameData"]), ("CI", "/games/isle"))
        self.assertEqual((isle["ghidraBinary"], isle["catalogue"]), ("Isle", "IsleNotes"))
        self.assertEqual(self.game(settings, "base")["gameData"], "/games/first")

    def test_creature_isle_with_no_folder_does_not_take_the_base_folder(self):
        self.assertEqual(self.game({"paths": {"gameData": "/games/first"}}, "creature-isle")["gameData"], "")

    def test_an_unknown_game_is_an_error(self):
        for name in ("CI", "creature_isle", "Base", "bw2"):
            result = self.ask({}, "game", name)
            self.assertEqual(result.returncode, 2, name)
            self.assertIn("unknown game", result.stderr)

    def test_a_local_file_cannot_add_a_game_or_change_a_label(self):
        for games in ({"creature_isle": {}}, {"creature-isle": {"label": "Isle"}}):
            self.assertEqual(self.ask({"games": games}, "games").returncode, 2, games)

    def test_two_different_folders_for_the_base_game_are_an_error(self):
        both = {"paths": {"gameData": "/games/first"}, "games": {"base": {"gameData": "/games/second"}}}
        self.assertEqual(self.ask(both, "get", "paths.gameData").returncode, 2)
        del both["paths"]
        self.assertEqual(self.ask(both, "get", "paths.gameData").stdout.strip(), "/games/second")


if __name__ == "__main__":
    unittest.main()
