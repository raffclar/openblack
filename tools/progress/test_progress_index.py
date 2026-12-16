# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Tests of the two index tools with a made-up progress folder: the total is the total of the base game."""

import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent


class ProgressIndex(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name) / "progress"
        self.other_index = Path(temp.name) / "other.md"
        self.write("hand/grab.md", ["done", "partial", "n/a"])
        self.write("story/lands.md", ["done", "todo"])

    def write(self, name, rows):
        path = self.folder / name
        path.parent.mkdir(parents=True, exist_ok=True)
        table = "".join(f"| Row {i} | {status} | notes |\n" for i, status in enumerate(rows))
        path.write_text(f"# {path.stem}\n\n| Behaviour | Status | Notes |\n|---|---|---|\n{table}", encoding="utf-8")

    def indexes(self):
        """The text of the index that each tool makes"""
        environment = dict(os.environ, OB_PROGRESS_ROOT=str(self.folder))
        for command in (["progress_index_regen.py", self.folder], ["index.py", "round", self.other_index]):
            subprocess.run([sys.executable, HERE / command[0], *command[1:]], env=environment, check=True, stdout=-3)
        return [(self.folder / "INDEX.md").read_text("utf-8"), self.other_index.read_text("utf-8")]

    def test_creature_isle_has_its_own_score_and_leaves_the_total(self):
        before = self.indexes()
        self.write("creature_isle/story.md", ["done", "todo", "todo", "todo"])
        for old, new in zip(before, self.indexes()):
            totals = [re.search(r"^\*\*Overall: .*$", text, re.M)[0] for text in (old, new)]
            self.assertEqual(*totals)
            self.assertIn("2 done, 1 partial, 1 todo, 1 n/a across 5 rows in 2 files", totals[0])
            self.assertRegex(
                new, r"Creature Isle \(CI\), not in the total .* 1 done, .* 3 todo, .* 4 rows in 1 files — 25%"
            )
            self.assertNotIn("| [creature_isle](creature_isle/) |", new)
            self.assertIn("## [creature_isle](creature_isle/) — 25%", new)
            # Without the parts of Creature Isle, the index is the one of before
            rest = re.sub(r"\*\*Creature Isle.*\n\n|\n## \[creature_isle\](?:.*\n)+?(?=\n|\Z)\n(?:\|.*\n)+", "", new)
            self.assertEqual(rest, old)


if __name__ == "__main__":
    unittest.main()
