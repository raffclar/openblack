#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Tests of how the server check reads the record and the commands of a game that loads a land or a saved world"""

import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import server_check  # noqa: E402


def write_lines(folder, name, values):
    path = os.path.join(folder, name)
    with open(path, "w", encoding="utf-8") as file:
        for value in values:
            file.write(json.dumps(value) + "\n")
    return path


def turn_record(turn, checksum):
    return {"turn": turn, "synced": {"checksum": checksum, "seed": 1, "parts": {"Transform": checksum}}}


class ServerCheckTest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()

    def tearDown(self):
        self.folder.cleanup()

    def test_checksums_stop_at_the_first_load(self):
        # The game plays turns 1 to 4, loads the world of turn 2 and plays turns 3 to 6 again
        records = [turn_record(turn, f"a{turn}") for turn in range(1, 5)]
        records += [turn_record(turn, f"b{turn}") for turn in range(3, 7)]
        path = write_lines(self.folder.name, "record.jsonl", records)
        self.assertEqual(server_check.game_checksums(path), {1: "a1", 2: "a2", 3: "a3", 4: "a4"})
        self.assertEqual(sorted(server_check.synced_records(path)), [1, 2, 3, 4])

    def test_checksums_of_a_game_with_no_load_are_all_kept(self):
        records = [{"turn": 0, "frame": 1}] + [turn_record(turn, f"a{turn}") for turn in range(1, 4)]
        path = write_lines(self.folder.name, "record.jsonl", records)
        self.assertEqual(server_check.game_checksums(path), {1: "a1", 2: "a2", 3: "a3"})

    def test_a_record_with_no_turn_does_not_stop_the_read(self):
        records = [turn_record(1, "a1"), {"frame": 5}, turn_record(2, "a2")]
        path = write_lines(self.folder.name, "record.jsonl", records)
        self.assertEqual(server_check.game_checksums(path), {1: "a1", 2: "a2"})

    def test_loads_in_the_commands(self):
        path = write_lines(self.folder.name, "commands.jsonl", [{"turn": t} for t in (1, 2, 3, 2, 3, 4)])
        self.assertEqual(server_check.turns_gone_back(path), [[3, 2]])
        self.assertEqual(server_check.turns_gone_back(os.path.join(self.folder.name, "none.jsonl")), [])

    def test_the_checksums_of_each_land_stay_apart(self):
        # The game plays turns 0 to 3, loads a land and plays turns 1 to 4 of it
        records = [{"turn": 0, "frame": 1}] + [turn_record(turn, f"a{turn}") for turn in range(0, 4)]
        records += [turn_record(turn, f"b{turn}") for turn in range(1, 5)]
        path = write_lines(self.folder.name, "record.jsonl", records)
        self.assertEqual(
            server_check.game_checksums_by_land(path),
            [{0: "a0", 1: "a1", 2: "a2", 3: "a3"}, {1: "b1", 2: "b2", 3: "b3", 4: "b4"}],
        )

    def test_the_server_log_gives_each_land(self):
        path = os.path.join(self.folder.name, "server.log")
        with open(path, "w", encoding="utf-8") as file:
            for turn, checksum in ((1, "1" * 16), (2, "2" * 16), (1, "3" * 16)):
                file.write(f"[game] [info] turn {turn} checksum {checksum}\n")
            file.write("[game] [info] another line\n")
        self.assertEqual(server_check.server_checksums_by_land(path), [{1: "1" * 16, 2: "2" * 16}, {1: "3" * 16}])

    def test_compare_stops_at_the_turns_given(self):
        server = {1: "a1", 2: "a2", 3: "a3", 4: "x4"}
        game = {1: "a1", 2: "a2", 3: "a3"}
        self.assertEqual(server_check.compare(server, game, 3), ([], [1, 2, 3]))
        self.assertEqual(server_check.compare(server, game, 4), ([4], [1, 2, 3, 4]))

    def test_the_input_first_closes_the_information_box(self):
        value = {"camera": {"yaw": 30}, "events": [{"frame": 10, "event": {"kind": "pointer"}}]}
        closed = server_check.input_closing_info_box(value)
        self.assertEqual(closed["camera"], {"yaw": 30})
        self.assertEqual(
            [(event["frame"], event["event"]["kind"]) for event in closed["events"]],
            [(3, "key_down"), (8, "key_up"), (10, "pointer")],
        )
        self.assertEqual(closed["events"][0]["event"]["key"], "Escape")
        # The input of the caller stays as it was
        self.assertEqual(len(value["events"]), 1)

    def test_a_list_input_closes_the_box_too(self):
        closed = server_check.input_closing_info_box([{"frame": 4, "event": {"kind": "pointer"}}])
        self.assertEqual([event["frame"] for event in closed], [1, 6, 4])

    def test_only_a_land_that_opens_the_box_is_known(self):
        self.assertTrue(server_check.land_opens_info_box("Playgrounds/TwoGods.txt"))
        self.assertTrue(server_check.land_opens_info_box("Playgrounds\\TwoGods.txt"))
        self.assertFalse(server_check.land_opens_info_box("Land1.txt"))


class WslServerTest(unittest.TestCase):
    def test_the_wsl_server_gets_the_off_value_by_default(self):
        saved = os.environ.pop("SENTRY_DSN", None)
        try:
            command = server_check.wsl_server_command("Ubuntu", "/root/ob/openblack-server", ["-n", "5"])
        finally:
            if saved is not None:
                os.environ["SENTRY_DSN"] = saved
        self.assertEqual(
            command, ["wsl", "-d", "Ubuntu", "--", "env", "SENTRY_DSN=off", "/root/ob/openblack-server", "-n", "5"]
        )

    def test_the_wsl_server_gets_the_value_that_the_caller_set(self):
        saved = os.environ.get("SENTRY_DSN")
        os.environ["SENTRY_DSN"] = "http://k@127.0.0.1:5/1"
        try:
            command = server_check.wsl_server_command("Ubuntu", "/srv/openblack-server", [])
        finally:
            if saved is None:
                os.environ.pop("SENTRY_DSN", None)
            else:
                os.environ["SENTRY_DSN"] = saved
        self.assertIn("SENTRY_DSN=http://k@127.0.0.1:5/1", command)


if __name__ == "__main__":
    unittest.main()
