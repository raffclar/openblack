#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Tests of the compare of the loads with the reference, on records made here"""

import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import load_sweep  # noqa: E402


def synced(checksum, **parts):
    return {"checksum": checksum, "parts": parts, "seed": 1, "draws": 2}


class LoadSweepTest(unittest.TestCase):
    def setUp(self):
        self.reference = {turn: synced(f"c{turn}", Transform="t", TurnAngles="a") for turn in range(1, 12)}

    def test_loads_with_the_same_turns_do_not_part(self):
        # The turns of the second load start before the last turn of the first load
        turns = [(turn, self.reference[turn]) for turn in (3, 4, 5, 4, 5, 6)]
        results = load_sweep.compare(self.reference, [(2, True, []), (3, True, [])], turns, 3)
        self.assertEqual([result["parted"] for result in results], [None, None])
        self.assertEqual([result["compared"] for result in results], [3, 3])
        self.assertEqual(load_sweep.summary_of(results, 11, 3)["incomplete"], [])

    def test_a_load_names_its_first_different_turn_and_parts(self):
        other = synced("x", Transform="t", TurnAngles="b")
        turns = [(3, self.reference[3]), (4, other), (5, other), (6, self.reference[6])]
        results = load_sweep.compare(self.reference, [(2, True, ["dynamics"]), (5, True, [])], turns, 3)
        self.assertEqual(results[0]["parted"], 4)
        self.assertEqual(results[0]["parts"], ["TurnAngles"])
        self.assertIsNone(results[1]["parted"])
        summary = load_sweep.summary_of(results, 11, 3)
        self.assertEqual((summary["parted"], summary["unread_and_parted"]), (1, 1))
        # The run stopped two turns before the end of the second load
        self.assertEqual(summary["incomplete"], [5])

    def test_an_ignored_part_does_not_hide_the_others(self):
        counter = synced("x", Transform="t", TurnAngles="a", CreatureFileSave="n")
        both = synced("y", Transform="t", TurnAngles="b", CreatureFileSave="n")
        results = load_sweep.compare(
            self.reference, [(2, True, [])], [(3, counter), (4, both)], 2, {"CreatureFileSave"}
        )
        self.assertEqual((results[0]["parted"], results[0]["parts"]), (4, ["TurnAngles"]))

    def test_the_log_gives_the_loads_and_what_did_not_read(self):
        with tempfile.TemporaryDirectory() as folder:
            log = os.path.join(folder, "server.log")
            with open(log, "w", encoding="utf-8") as file:
                file.write("[game] The saved state of the system dynamics does not read\n")
                file.write("[game] The kept world state of turn 7 loaded: true\n")
                file.write("[game] The kept world state of turn 14 loaded: false\n")
            self.assertEqual(load_sweep.loads_of_log(log), [(7, True, ["dynamics"]), (14, False, [])])


if __name__ == "__main__":
    unittest.main()
