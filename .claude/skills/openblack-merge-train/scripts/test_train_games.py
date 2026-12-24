# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Unit tests of the game of a car, a batch and a registry row, on a made-up train folder and made-up repositories.

The tests of the shell scripts need bash. They do not run on Windows, where "bash" can be the one of WSL."""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPTS = Path(__file__).resolve().parent
TABLE = "# Table\n\n| # | Area | Where |\n|---|---|---|\n"
BASE_TABLES = ("docs/deviations.md", "docs/vanilla-bugs.md")
ISLE_TABLE = "docs/creature-isle/vanilla-bugs.md"


class Train(unittest.TestCase):
    """A main checkout with a remote of its own, and a train folder"""

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.train = self.folder / "train"
        (self.train / "prs").mkdir(parents=True)
        self.tree = self.folder / "main"
        settings = {
            "git": {"remote": "me", "mainBranch": "master", "githubRepo": "nobody/nothing"},
            "paths": {
                "mainCheckout": str(self.tree),
                "worktrees": str(self.folder / "worktrees"),
                "builds": str(self.folder / "builds"),
                "mergeTrain": str(self.train),
            },
            "tools": {"python": sys.executable, "obBuild": "/nonexistent"},
        }
        (self.folder / "settings.json").write_text(json.dumps(settings), encoding="utf-8")
        self.environment = dict(os.environ, OPENBLACK_CONFIG=str(self.folder / "settings.json"))
        for key in [k for k in self.environment if k.startswith("GIT_")]:
            del self.environment[key]

    def run_script(self, script, *args):
        program = [sys.executable] if script.endswith(".py") else ["bash"]
        command = [*program, SCRIPTS / script, *map(str, args)]
        return subprocess.run(command, env=self.environment, capture_output=True, text=True, cwd=self.folder)

    def git(self, *args, tree=None):
        command = ["git", "-C", str(tree or self.tree), *args]
        return subprocess.run(command, env=self.environment, capture_output=True, text=True, check=True).stdout.strip()

    def make_repository(self):
        subprocess.run(["git", "init", "-q", "--bare", self.folder / "remote.git"], check=True)
        subprocess.run(["git", "init", "-q", "-b", "master", self.tree], check=True)
        hooks = self.folder / "no-hooks"
        for key, value in (("user.name", "Test"), ("user.email", "test@example.com"), ("core.hooksPath", hooks)):
            self.git("config", key, str(value))
        self.git("remote", "add", "me", str(self.folder / "remote.git"))
        self.change({path: TABLE for path in (*BASE_TABLES, ISLE_TABLE)}, "Start")
        self.git("push", "-q", "me", "master")

    def change(self, files, subject):
        for name, text in files.items():
            (self.tree / name).parent.mkdir(parents=True, exist_ok=True)
            (self.tree / name).write_text(text, encoding="utf-8")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", subject)

    def lane(self, branch, files):
        self.git("checkout", "-q", "-b", branch, "master")
        self.change(files, f"Change of {branch}")
        self.git("push", "-q", "me", branch)
        self.git("checkout", "-q", "master")


class CarGame(Train):
    def setUp(self):
        super().setUp()
        (self.train / "queue_all.txt").write_text(
            "1 - old:old-lane-1 (no game in an old line)\n"
            "2 - named:named-lane-1 game=base (notes)\n"
            "3 - isle:ci-land-load-1 game=creature-isle (notes)\n"
            "4 - noname:ci-land-draw-1 (the writer forgot the game)\n"
            "5 - wrong:wrong-1 game=creature_isle (a wrong id)\n"
            "6 - tools:ci-labels-1 game=base (a branch of the tools)\n",
            encoding="utf-8",
        )

    def games(self, batch, *cars):
        result = self.run_script("car_game.py", self.train, batch, *cars)
        return result, [line.split("\t")[1:3] for line in result.stdout.splitlines()]

    def test_the_base_game_with_and_without_a_label(self):
        result, games = self.games("", "old:old-lane-1", "named:named-lane-1", "tools:ci-labels-1", "new:not-queued-1")
        self.assertEqual((result.returncode, games), (0, [["base", "BW"]] * 5), result.stderr)
        self.assertEqual(self.games("base", "old:old-lane-1")[1], [["base", "BW"]] * 2)

    def test_creature_isle_only_in_a_batch_that_says_so(self):
        result, games = self.games("creature-isle", "isle:ci-land-load-1", "old:old-lane-1")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(games, [["creature-isle", "CI"], ["creature-isle", "CI"], ["base", "BW"]])
        result, _ = self.games("", "old:old-lane-1", "isle:ci-land-load-1")
        self.assertEqual(result.returncode, 26)
        self.assertIn("the batch does not say game=creature-isle", result.stderr)

    def test_a_pr_body_names_the_game_too(self):
        (self.train / "prs" / "body.md").write_text("## A lane\n\nGame: creature-isle\n", encoding="utf-8")
        self.assertEqual(self.games("", "body:body-1")[0].returncode, 26)
        self.assertEqual(self.games("creature-isle", "body:body-1")[1][1], ["creature-isle", "CI"])
        (self.train / "prs" / "named.md").write_text("Game: creature-isle\n", encoding="utf-8")
        self.assertIn("two games", self.games("creature-isle", "named:named-lane-1")[0].stderr)

    def test_a_pr_body_can_use_the_label_form(self):
        body = self.train / "prs" / "label.md"
        for text, batch, game in (
            ("Game: Base game (BW).\n", "", ["base", "BW"]),
            ("Game: Base game (BW)\n", "creature-isle", ["base", "BW"]),
            ("Game: base.\n", "", ["base", "BW"]),
            ("Game: Creature Isle (CI).\n", "creature-isle", ["creature-isle", "CI"]),
        ):
            body.write_text(text, encoding="utf-8")
            result, games = self.games(batch, "label:label-1")
            self.assertEqual((result.returncode, games[1]), (0, game), (text, result.stderr))
        self.assertEqual(self.games("", "label:label-1")[0].returncode, 26)

    def test_an_unknown_label_form_is_an_error(self):
        body = self.train / "prs" / "label.md"
        for text in ("Game: Other game (OG).\n", "Game: Base game (CI).\n", "Game: Base\n"):
            body.write_text(text, encoding="utf-8")
            result, _ = self.games("", "label:label-1")
            self.assertEqual(result.returncode, 26, text)
            self.assertIn("unknown game", result.stderr)

    def test_an_unknown_game_or_a_forgotten_game_is_an_error(self):
        for batch, car, text in (
            ("CI", "old:old-lane-1", "unknown game 'CI'"),
            ("creature-isle", "wrong:wrong-1", "unknown game 'creature_isle'"),
            ("creature-isle", "noname:ci-land-draw-1", "but no game"),
        ):
            result, _ = self.games(batch, car)
            self.assertEqual(result.returncode, 26)
            self.assertIn(text, result.stderr)


@unittest.skipIf(os.name == "nt" or shutil.which("bash") is None, "no bash for the scripts")
class Batch(Train):
    """batch.sh up to its first build step: the build tool of the settings is not there, so the car stops there"""

    def setUp(self):
        super().setUp()
        self.make_repository()
        self.lane("ci-land-load-1", {ISLE_TABLE: TABLE + "| CI-1 | Land | the lane |\n"})
        self.lane("base-1", {"base.txt": "base\n"})
        self.queue = self.train / "queue_all.txt"
        self.queue.write_text("3 - isle:ci-land-load-1 game=creature-isle\n4 - base:base-1 (notes)\n", encoding="utf-8")

    def test_a_base_batch_refuses_the_car_before_any_work(self):
        result = self.run_script("batch.sh", 10, "aa", "base:base-1", "isle:ci-land-load-1")
        self.assertEqual(result.returncode, 26, result.stdout + result.stderr)
        self.assertFalse((self.folder / "worktrees" / "prm-wtbaa").exists())

    def test_the_two_kinds_of_batch_take_their_cars(self):
        result = self.run_script("batch.sh", 10, "ab", "base:base-1")
        self.assertIn("IN base\n", result.stdout, result.stderr)
        result = self.run_script("batch.sh", 11, "ac", "game=creature-isle", "isle:ci-land-load-1", "base:base-1")
        self.assertIn("IN isle\nIN base\n", result.stdout, result.stderr)

    def test_the_lines_of_the_pr(self):
        script = (
            f'source "{SCRIPTS}/common.sh"; split_game "$@"; check_games "${{CARS[@]}}"\n'
            'echo "title$(game_mark):"; game_line batch; for car in "${CARS[@]}"; do game_line "$car"; done'
        )

        def lines(*words):
            command = ["bash", "-uc", script, "test", *words]
            result = subprocess.run(command, env=self.environment, capture_output=True, text=True)
            return result.stdout.splitlines()

        self.assertEqual(lines("base:base-1"), ["title:", "Game: Base game (BW).", "Game: Base game (BW)."])
        self.assertEqual(
            lines("isle:ci-land-load-1", "game=creature-isle", "base:base-1"),
            ["title [CI]:", "Game: Creature Isle (CI).", "Game: Creature Isle (CI).", "Game: Base game (BW)."],
        )

    def test_the_lost_cars_show_the_game(self):
        self.queue.write_text("3 aa isle:ci-land-load-1 game=creature-isle\n4 aa base:base-1 (notes)\n")
        lines = self.run_script("check_lost.sh").stdout.splitlines()
        self.assertEqual(
            lines,
            ["NOT-IN-PRIORITY 3 aa isle:ci-land-load-1 game=creature-isle", "NOT-IN-PRIORITY 4 aa base:base-1"],
        )

    def test_two_lanes_with_the_same_row_number(self):
        self.lane("ci-land-draw-1", {ISLE_TABLE: TABLE + "| CI-1 | Land | the other lane |\n"})
        with self.queue.open("a") as queue:
            queue.write("5 - draw:ci-land-draw-1 game=creature-isle\n")
        cars = ("isle:ci-land-load-1", "draw:ci-land-draw-1")
        result = self.run_script("batch.sh", 12, "ad", "game=creature-isle", *cars)
        self.assertIn("RENUMBERED row CI-1 -> CI-2", result.stdout, result.stderr)
        tree = self.folder / "worktrees" / "prm-wtbad"
        rows = "| CI-1 | Land | the lane |\n| CI-2 | Land | the other lane |\n"
        self.assertEqual((tree / ISLE_TABLE).read_text(encoding="utf-8"), TABLE + rows)
        self.assertEqual((tree / BASE_TABLES[1]).read_text(encoding="utf-8"), TABLE)

    def test_a_hand_car_renumbers_the_row_of_its_own_table(self):
        self.lane(
            "ci-hand-1", {p: TABLE + f"| {n} | a | b |\n" for p, n in ((ISLE_TABLE, "CI-3"), (BASE_TABLES[1], 3))}
        )
        result = self.run_script("prep_hand.sh", "ae", "ci-hand-1", "CI-3:CI-5")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        tree = self.folder / "worktrees" / "prm-wtbae"
        self.assertIn("| CI-5 | a | b |", (tree / ISLE_TABLE).read_text(encoding="utf-8"))
        self.assertIn("| 3 | a | b |", (tree / BASE_TABLES[1]).read_text(encoding="utf-8"))
        self.assertEqual(self.run_script("post_hand.sh", "ae", "ci-hand-1", "3:CI-5").returncode, 4)


class Rows(Train):
    def resolve(self, path, base, branch, master):
        self.make_repository()
        self.git("checkout", "-q", "-b", "work")
        revisions = []
        for rows in (base, branch, master):
            (self.tree / path).write_text(TABLE + rows, encoding="utf-8")
            self.git("commit", "-q", "--allow-empty", "-am", "Rows")
            revisions.append(self.git("rev-parse", "HEAD"))
        result = self.run_script("resolve_deviations.py", self.tree, *revisions, path)
        return result, (self.tree / path).read_text(encoding="utf-8").removeprefix(TABLE)

    def test_the_base_table_keeps_its_numbers(self):
        result, rows = self.resolve(BASE_TABLES[0], "| 1 | a |\n", "| 1 | a |\n| 2 | b |\n", "| 1 | a |\n| 2 | c |\n")
        self.assertEqual(rows, "| 1 | a |\n| 2 | c |\n| 3 | b |\n", result.stdout)

    def test_the_first_row_of_an_empty_table(self):
        result, rows = self.resolve(ISLE_TABLE, "", "| CI-1 | a |\n", "")
        self.assertEqual((result.returncode, rows), (0, "| CI-1 | a |\n"), result.stderr)

    def test_a_row_in_the_table_of_the_other_game_is_an_error(self):
        for path, row in ((BASE_TABLES[0], "| CI-1 | a |\n"), (ISLE_TABLE, "| 1 | a |\n")):
            with self.subTest(path):
                result, _ = self.resolve(path, "", row, "")
                self.assertEqual(result.returncode, 3, result.stdout)
                shutil.rmtree(self.tree)
                shutil.rmtree(self.folder / "remote.git")

    def test_the_tables_of_this_repository_hold_only_rows_of_their_game(self):
        docs = SCRIPTS.parents[3] / "docs"
        for name in ("deviations.md", "vanilla-bugs.md"):
            self.assertNotRegex((docs / name).read_text(encoding="utf-8"), r"(?m)^\| *CI-\d")
            self.assertNotRegex((docs / "creature-isle" / name).read_text(encoding="utf-8"), r"(?m)^\| *\d")


if __name__ == "__main__":
    unittest.main()
