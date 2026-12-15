#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Tests of record_trace.py with made-up runs and logs, and a check of the runs file trace_runs.json. No test starts
Chrome or the game."""

import json
import pathlib
import sys
import unittest
import urllib.parse

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import make_tiers  # noqa: E402
import record_trace  # noqa: E402


def run(name, kind="later", scenario=None, **fields):
    return {"name": name, "kind": kind, "scenario": scenario or name, "args": "", "seconds": 10, **fields}


class RunsFileTest(unittest.TestCase):
    def test_bad_runs_fail(self):
        cases = [
            "{}",
            "[]",
            json.dumps([{"kind": "start", "scenario": "a", "seconds": 1}]),
            json.dumps([run("a"), run("a")]),
            json.dumps([run("a", kind="soon")]),
            json.dumps([run("a", seconds=0)]),
            json.dumps([run("a", args=3)]),
            json.dumps([run("a", actions="")]),
            json.dumps([run("a", prepare={"args": ""})]),
            json.dumps([run("a", pre_click=4)]),
        ]
        for text in cases:
            with self.subTest(text=text), self.assertRaises(record_trace.RunError):
                record_trace.load_runs(text)

    def test_the_runs_file_is_correct(self):
        runs = record_trace.load_runs(record_trace.RUNS_FILE.read_text(encoding="utf-8"))
        names = {item["name"] for item in runs}
        for item in runs:
            for part in (item, item.get("prepare", {})):
                if part.get("actions"):
                    self.assertTrue((record_trace.REPOSITORY / part["actions"]).is_file(), part["actions"])
                    steps = json.loads((record_trace.REPOSITORY / part["actions"]).read_text(encoding="utf-8"))
                    self.assertTrue(all("at" in step and "do" in step for step in steps), part["actions"])
            # A play run of a later land has the scenario of the land, so that the page finds its files by that name
            if item["name"].endswith("-play") and item["kind"] == "later":
                land = item["name"][: -len("-play")]
                self.assertIn(land, names)
                self.assertEqual(item["scenario"], land)
        # The runs file has a returning player and a play run with input on each land and map
        self.assertTrue(any("prepare" in item and item["kind"] == "start" for item in runs))
        for item in runs:
            if item["kind"] == "later" and not item["name"].endswith("-play"):
                self.assertIn(f"{item['name']}-play", names)

    def test_the_traces_of_the_committed_tiers_come_first(self):
        # The runs file makes the committed tiers file again while it has only the traces that the tiers file names
        runs = record_trace.load_runs(record_trace.RUNS_FILE.read_text(encoding="utf-8"))
        made_from = json.loads(record_trace.TIERS_FILE.read_text(encoding="utf-8"))["made_from"]
        named = {pathlib.PurePosixPath(name).stem for names in made_from.values() for name in names}
        start, later, _ = record_trace.tiers_arguments(runs, pathlib.Path("traces"), lambda path: path.stem in named)
        self.assertEqual([path.as_posix() for path in start], made_from["start"])
        self.assertEqual([path.as_posix() for path in later], made_from["later"])


class RecordTraceTest(unittest.TestCase):
    def test_page_url_keeps_a_quoted_path(self):
        url = record_trace.page_url(8794, '-s "Online Maps/mpm_2p_1.map" -n 5', "mpm_2p_1")
        query = urllib.parse.parse_qs(urllib.parse.urlsplit(url).query)
        self.assertEqual(query, {"recordAssetTrace": ["mpm_2p_1"], "args": ['-s "Online Maps/mpm_2p_1.map" -n 5']})
        self.assertNotIn(" ", url)
        self.assertEqual(record_trace.page_url(1, ""), "http://127.0.0.1:1/index.html")

    def test_chrome_arguments(self):
        options = {"chrome": "chrome", "game_folder": "game", "gpu": True, "keep": True, "trace": True}
        part = run("a", actions="tools/x.json", seconds=12)
        arguments = record_trace.chrome_arguments(part, "url", "out", options)
        self.assertEqual(arguments[:4], ["chrome", "url", "12", "out"])
        self.assertEqual(arguments[arguments.index("--pre-click") + 1], record_trace.PRE_CLICK)
        self.assertEqual(arguments[arguments.index("--actions") + 1], str(record_trace.REPOSITORY / "tools/x.json"))
        self.assertIn("--keep-profile", arguments)
        self.assertIn("--gpu", arguments)
        self.assertEqual(arguments[arguments.index("--eval") + 1], record_trace.TRACE_EXPRESSION)
        # A prepare run keeps no profile of a run before it, and gives no trace
        plain = record_trace.chrome_arguments(
            run("a", pre_click=None), "url", "out", {"chrome": "chrome", "game_folder": "game"}
        )
        for absent in ("--keep-profile", "--eval", "--pre-click", "--actions", "--gpu"):
            self.assertNotIn(absent, plain)

    def test_trace_from_log(self):
        trace = {
            "format": 1,
            "scenario": "land2",
            "marks": [],
            "reads": [
                {"path": "Data/a.lnd", "size": 4, "block": 0, "phase": 3, "t": 1.5},
                {"path": "Data/b.raw", "size": 4, "block": 0, "phase": 4, "t": 2.5},
                {"path": "Data/c.raw", "size": 4, "block": 0, "phase": 4, "t": 3.5},
            ],
        }
        lines = ["clicked #play", f"eval: {json.dumps(json.dumps(trace))}"]
        found = record_trace.trace_from_log(lines)
        self.assertEqual(found, trace)
        self.assertEqual(record_trace.phase_counts(found), [["land-load", 1], ["land-soon", 2]])
        text = record_trace.trace_text(found)
        self.assertEqual(json.loads(text), trace)
        # One line for each read
        self.assertEqual(text.count("\n  {"), 3)
        for bad in ([], ['eval: "no trace"'], ['eval: "not json"'], ['eval: "{}"']):
            with self.subTest(bad=bad), self.assertRaises(record_trace.RunError):
                record_trace.trace_from_log(bad)

    def test_tiers_arguments_follow_the_runs(self):
        runs = [
            run("land1-new-player", "start"),
            run("land2"),
            run("land1-returning", "start"),
            run("land2-play", scenario="land2"),
            run("land3"),
        ]
        present = {"land1-new-player", "land2", "land1-returning", "land2-play"}
        start, later, missing = record_trace.tiers_arguments(runs, pathlib.Path("t"), lambda path: path.stem in present)
        self.assertEqual([path.stem for path in start], ["land1-new-player", "land1-returning"])
        self.assertEqual([path.stem for path in later], ["land2", "land2-play"])
        self.assertEqual(missing, ["land3"])

    def test_two_traces_of_one_land_give_one_list(self):
        # The run with no input and the play run of a land have the same scenario: the page gets the files of both
        def trace(scenario, reads):
            return {
                "format": 1,
                "scenario": scenario,
                "build": "test",
                "block_size": 1024,
                "phases": make_tiers.PHASES[: make_tiers.TRACE_PHASES],
                "marks": [],
                "reads": [{"path": path, "size": 10, "block": 0, "phase": phase, "t": t} for path, phase, t in reads],
            }

        start = trace("land1", [("Data/logo.bik", 0, 1.0)])
        still = trace("land2", [("Data/Landscape/Land2.lnd", 3, 1.0), ("Data/Textures/a.raw", 4, 2.0)])
        play = trace(
            "land2",
            [("Data/Landscape/Land2.lnd", 3, 1.0), ("Data/Textures/b.raw", 4, 5.0), ("Data/Textures/a.raw", 4, 6.0)],
        )
        tiers = make_tiers.make_tiers([start], [still, play], 1024, {})
        self.assertEqual(
            tiers["lands"], {"land2": ["data/landscape/land2.lnd", "data/textures/a.raw", "data/textures/b.raw"]}
        )
        self.assertEqual(tiers["files"]["data/textures/b.raw"]["phase"], make_tiers.LATER_PHASE)


if __name__ == "__main__":
    unittest.main()
