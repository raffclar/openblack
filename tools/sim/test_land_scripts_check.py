#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Tests of land_scripts_check.py with a made-up game folder and made-up logs"""

import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import land_scripts_check  # noqa: E402


class LandScriptsCheckTest(unittest.TestCase):
    def test_finds_the_lands_and_no_other_script(self):
        with tempfile.TemporaryDirectory() as game:
            files = {
                "Scripts/LandA.txt": "VERSION(2.3)\nLOAD_LANDSCAPE(\".\\\\DATA\\\\a.lnd\")\n",
                "Scripts/InfoScript2.txt": "HELP_TEXT\n",
                "Scripts/Playgrounds/Two Gods.txt": "load_landscape(\"data/A.LND\")\n",
                "Scripts/Old.txt": 'LOAD_LANDSCAPE("devdata/old.led")\n',
                "Data/A.lnd": "x",
                "Online Maps/m.map": "x",
                "Online Maps/m.thm": "x",
            }
            for name, text in files.items():
                path = os.path.join(game, name)
                os.makedirs(os.path.dirname(path), exist_ok=True)
                with open(path, "w", encoding="utf-8") as file:
                    file.write(text)
            self.assertEqual(
                land_scripts_check.find_lands(game),
                (["LandA.txt", "Playgrounds/Two Gods.txt", "Online Maps/m.map"], ["Old.txt"]),
            )

    def test_reads_the_errors_and_counts_the_notes(self):
        errors, notes = land_scripts_check.read_log(
            "[scripting] Error in the map script Scripts/A.txt: too few arguments for CREATE_TOWN on line 3\n"
            "[scripting] LHScriptX: skipping unknown command CREATE_X on line 4\n"
            "[scripting] LHScriptX: skipping unknown command CREATE_X on line 5\n"
        )
        self.assertEqual(errors, ["Error in the map script Scripts/A.txt: too few arguments for CREATE_TOWN on line 3"])
        self.assertEqual(notes, {"skipping unknown command CREATE_X": 2})

    def test_a_clean_log_has_no_error(self):
        self.assertEqual(land_scripts_check.read_log("The land loaded\n"), ([], {}))


if __name__ == "__main__":
    unittest.main()
