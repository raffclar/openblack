#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Tests of the compare of the server checksums of two net_check runs, of the hand deeds of a restarted server, and
of the check of a player who comes back with a new process (--rejoin-second-at)"""

import json
import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

try:
    import net_check  # noqa: E402
except ModuleNotFoundError:
    # net_check needs the cryptography package for the test tickets; the tests of its helpers wait for it
    net_check = None


def turns(count, changed=()):
    return {turn: f"{turn:016x}" if turn not in changed else "ffffffffffffffff" for turn in range(count + 1)}


@unittest.skipIf(net_check is None, "net_check needs the cryptography package")
class ServerAgainstRun(unittest.TestCase):
    def test_runs_with_the_same_checksums_are_the_same(self):
        result = net_check.server_against_run(turns(10), turns(10), 10)
        self.assertTrue(result["same"])
        self.assertEqual(result["compared"], 10)
        self.assertIsNone(result["first_different"])

    def test_the_first_and_last_different_turns_are_given(self):
        result = net_check.server_against_run(turns(10), turns(10, changed=(2, 3, 7)), 10)
        self.assertFalse(result["same"])
        self.assertEqual(result["same_turns"], 7)
        self.assertEqual(result["first_different"], 2)
        self.assertEqual(result["last_different"], 7)

    def test_the_turns_after_the_last_turn_of_the_clients_are_left_out(self):
        result = net_check.server_against_run(turns(12), turns(12, changed=(11, 12)), 10)
        self.assertTrue(result["same"])
        self.assertEqual(result["compared"], 10)

    def test_turn_0_is_left_out(self):
        result = net_check.server_against_run(turns(10, changed=(0,)), turns(10), 10)
        self.assertTrue(result["same"])

    def test_a_run_that_stopped_early_is_not_the_same(self):
        result = net_check.server_against_run(turns(10), turns(6), 10)
        self.assertFalse(result["same"])
        self.assertEqual(result["compared"], 6)

    def test_a_run_with_no_checksums_is_not_the_same(self):
        self.assertFalse(net_check.server_against_run(turns(10), {}, 10)["same"])


def deed(player, name, thing, turn):
    return f"[info] Hand deed: the hand of player {player} {name} thing {thing} at turn {turn}"


@unittest.skipIf(net_check is None, "net_check needs the cryptography package")
class RestartedServerDeeds(unittest.TestCase):
    def test_a_turn_that_both_servers_did_counts_its_deeds_one_time(self):
        first = [deed(0, "takes", 5, 900), deed(0, "throws", 5, 1004), deed(1, "scoops from", 7, 1006)]
        # The new server did again the turns from its snapshot of turn 1001, with other numbers for the things
        restarted = [deed(0, "throws", 50, 1004), deed(1, "scoops from", 70, 1006), deed(1, "throws", 71, 1100)]
        self.assertEqual(
            net_check.restarted_server_deeds(first, restarted),
            {0: {"takes": 1, "throws": 1}, 1: {"scoops": 1, "throws": 1}},
        )

    def test_a_deed_that_only_one_server_did_counts(self):
        # The first server stopped after it sent turn 1008 and before its world did it; the new server did it
        first = [deed(0, "takes", 5, 1002)]
        restarted = [deed(0, "takes", 5, 1002), deed(0, "throws", 5, 1008)]
        self.assertEqual(net_check.restarted_server_deeds(first, restarted), {0: {"takes": 1, "throws": 1}})

    def test_two_deeds_of_a_turn_count_two_times(self):
        first = [deed(0, "takes", 5, 1003), deed(0, "takes", 6, 1003)]
        restarted = [deed(0, "takes", 5, 1003), deed(0, "takes", 6, 1003)]
        self.assertEqual(net_check.restarted_server_deeds(first, restarted), {0: {"takes": 2}})

    def test_the_deeds_after_the_last_common_turn_are_left_out(self):
        first = [deed(0, "takes", 5, 10)]
        restarted = [deed(0, "takes", 5, 10), deed(0, "throws", 5, 20)]
        self.assertEqual(net_check.restarted_server_deeds(first, restarted, 15), {0: {"takes": 1}})

    def test_with_no_restart_only_the_first_log_counts(self):
        with tempfile.TemporaryDirectory() as folder:
            log = os.path.join(folder, "server.log")
            with open(log, "w", encoding="utf-8") as file:
                file.write(deed(2, "gives", 3, 40) + "\n")
            self.assertEqual(net_check.server_deeds_in_logs(log, None), {2: {"gives": 1}})
            self.assertEqual(
                net_check.server_deeds_in_logs(log, os.path.join(folder, "missing.log")), {2: {"gives": 1}}
            )
            again = os.path.join(folder, "server-restarted.log")
            with open(again, "w", encoding="utf-8") as file:
                file.write(deed(2, "gives", 3, 40) + "\n" + deed(2, "gives", 4, 41) + "\n")
            self.assertEqual(net_check.server_deeds_in_logs(log, again), {2: {"gives": 2}})


def world_state(folder, turn, section, presentation=(), draws=100):
    """Writes a world state with one system section and its map, as the game's --sim-world-states does"""
    os.makedirs(folder, exist_ok=True)
    name = b"magic"
    sections = struct.pack("<I", 1) + struct.pack("<I", len(name)) + name + struct.pack("<I", len(section)) + section
    data = b"OBSV" + struct.pack("<III", 4, 0, 1) + b"SYST" + struct.pack("<I", len(sections)) + sections
    with open(os.path.join(folder, f"world-{turn}.obsav"), "wb") as file:
        file.write(data)
    mapping = {
        "turn": turn,
        "syncedSeed": 1,
        "syncedDraws": draws,
        "waitingSounds": 0,
        "presentationParts": [],
        "sections": [{"name": "magic", "size": len(section), "presentation": [list(r) for r in presentation]}],
    }
    with open(os.path.join(folder, f"world-{turn}.json"), "w", encoding="utf-8") as file:
        json.dump(mapping, file)


@unittest.skipIf(net_check is None, "net_check needs the cryptography package")
class WorldStatesAgainstServer(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.server = os.path.join(self.folder.name, "server")
        self.client = os.path.join(self.folder.name, "client1")

    def tearDown(self):
        self.folder.cleanup()

    def states(self, who, turn, section, presentation=(), draws=100):
        world_state(os.path.join(who, net_check.WORLD_STATES_FOLDER), turn, section, presentation, draws)

    def test_the_turn_list_reads_as_the_game_reads_it(self):
        self.assertEqual(net_check.world_state_turns("250"), [250])
        self.assertEqual(net_check.world_state_turns("100,250"), [100, 250])
        for text in ("", "100,", "a", "-1", "4294967296", "1 2"):
            self.assertIsNone(net_check.world_state_turns(text), text)

    def test_world_states_with_the_same_synced_parts_are_the_same(self):
        for turn in (100, 250):
            self.states(self.server, turn, b"\x01\x02", presentation=[(1, 2)])
            self.states(self.client, turn, b"\x01\x09", presentation=[(1, 2)])
        result = net_check.world_states_against_server(self.server, self.client, [100, 250])
        self.assertTrue(result["same"])
        self.assertEqual([r["turn"] for r in result["turns"]], [100, 250])
        self.assertEqual(result["turns"][0]["waiting_sounds"], [0, 0])

    def test_a_synced_byte_that_differs_is_not_the_same(self):
        self.states(self.server, 250, b"\x01\x02")
        self.states(self.client, 250, b"\x01\x03")
        result = net_check.world_states_against_server(self.server, self.client, [250])
        self.assertFalse(result["same"])
        self.assertIn("magic", result["turns"][0]["difference"]["SYST"])

    def test_the_synced_draws_count(self):
        self.states(self.server, 250, b"\x01", draws=100)
        self.states(self.client, 250, b"\x01", draws=101)
        self.assertFalse(net_check.world_states_against_server(self.server, self.client, [250])["same"])

    def test_a_world_state_that_one_computer_did_not_write_is_not_the_same(self):
        self.states(self.server, 250, b"\x01")
        result = net_check.world_states_against_server(self.server, self.client, [250])
        self.assertFalse(result["same"])
        self.assertEqual(result["turns"][0]["missing"], ["client"])

    def test_the_world_state_of_a_turn_comes_from_the_first_folder_that_has_it(self):
        # The new process of a player that came back has the later turns; the first process has the earlier turns
        back = os.path.join(self.folder.name, "client2-back")
        for turn in (100, 250):
            self.states(self.server, turn, b"")
        self.states(self.client, 100, b"")
        self.states(back, 250, b"")
        self.states(self.client, 250, b"")
        result = net_check.world_states_against_server(self.server, [back, self.client], [100, 250])
        self.assertTrue(result["same"])
        self.assertFalse(net_check.world_states_against_server(self.server, self.client, [250])["same"])

    def test_a_map_that_does_not_fit_its_world_state_is_not_the_same(self):
        self.states(self.server, 250, b"\x01")
        self.states(self.client, 250, b"\x01")
        path = os.path.join(self.client, net_check.WORLD_STATES_FOLDER, "world-250.json")
        with open(path, encoding="utf-8") as file:
            mapping = json.load(file)
        mapping["sections"][0]["size"] = 5
        with open(path, "w", encoding="utf-8") as file:
            json.dump(mapping, file)
        result = net_check.world_states_against_server(self.server, self.client, [250])
        self.assertFalse(result["same"])
        self.assertIn("unread", result["turns"][0]["difference"])


@unittest.skipIf(net_check is None, "net_check needs the cryptography package")
class ServerGone(unittest.TestCase):
    def test_the_time_starts_at_the_first_stop_and_stays(self):
        self.assertIsNone(net_check.server_gone_since(True, None, 5.0))
        self.assertEqual(net_check.server_gone_since(False, None, 5.0), 5.0)
        self.assertEqual(net_check.server_gone_since(False, 5.0, 9.0), 5.0)

    def test_a_server_that_runs_again_clears_the_time(self):
        self.assertIsNone(net_check.server_gone_since(True, 5.0, 9.0))


@unittest.skipIf(net_check is None, "net_check needs the cryptography package")
class TurnsOfTwoLands(unittest.TestCase):
    """A command of a scenario loads a land before turn 10: the turns of the new land go on after the old land's"""

    def test_the_server_checksums_of_the_new_land_follow_the_old_land(self):
        lines = [f"turn {turn} checksum {turn:016x}" for turn in range(1, 11)]
        lines.append("Before turn 10, the world of the server loaded a land: the turns start again at turn 0")
        lines += [f"turn {turn} checksum {turn + 100:016x}" for turn in range(1, 4)]
        turns = net_check.game_turns_in_lines(lines, net_check.SERVER_LAND_AGAIN)
        self.assertEqual(sorted(turns), list(range(1, 14)))
        self.assertEqual(turns[10], f"{10:016x}")
        self.assertEqual(turns[11], f"{101:016x}")

    def test_the_server_checksums_stop_at_the_first_land_change_of_the_editor(self):
        lines = [f"turn {turn} checksum {turn:016x}" for turn in range(5, 8)]
        lines.append(
            "After turn 7, the player of god 0 started the room again on the land Land1.txt: the game starts again"
        )
        lines += [f"turn {turn} checksum {turn + 100:016x}" for turn in range(1, 4)]
        with tempfile.TemporaryDirectory() as folder:
            log = os.path.join(folder, "server.log")
            with open(log, "w", encoding="utf-8") as file:
                file.write(chr(10).join(lines) + chr(10))
            whole = net_check.server_checksums(log)
            cut = net_check.server_checksums(log, "started the room again on the land")
        self.assertEqual(sorted(whole), [1, 2, 3, 5, 6, 7])
        self.assertEqual(sorted(cut), [5, 6, 7])
        self.assertEqual(cut[5], f"{5:016x}")

    def test_a_land_change_after_a_restart_of_the_server_is_in_the_log_of_the_new_server(self):
        with tempfile.TemporaryDirectory() as folder:
            old = os.path.join(folder, "server.log")
            new = os.path.join(folder, "server-restarted.log")
            client = os.path.join(folder, "client.log")
            with open(old, "w", encoding="utf-8") as file:
                file.write(
                    "After turn 3, the player of god 0 started the room again on the land landgen:7: x" + chr(10)
                )
            with open(new, "w", encoding="utf-8") as file:
                file.write(
                    "After turn 9, the player of god 0 started the room again on the land Land1.txt: x" + chr(10)
                )
            with open(client, "w", encoding="utf-8") as file:
                file.write("net: The game server started the game again on the land a" + chr(10))
                file.write("net: The game server started the game again on the land b" + chr(10))
            self.assertFalse(net_check.world_change_lines(old, [client])["same"])
            self.assertTrue(net_check.world_change_lines(old, [client], new)["same"])

    def test_the_record_of_a_client_falls_to_the_turns_of_the_new_land(self):
        with tempfile.TemporaryDirectory() as folder:
            with open(os.path.join(folder, "client.log"), "w", encoding="utf-8") as log:
                log.write(
                    "Before turn 10, the world of the game server loaded a land: its turns start again at turn 0\n"
                )
                log.write("Before turn 10, the world loaded the land of the game server: the turns go on from turn 0\n")
            record = os.path.join(folder, "record.jsonl")
            with open(record, "w", encoding="utf-8") as file:
                # A client that catches up keeps only the last turn of each frame
                for turn, checksum in ((8, "a"), (10, "b"), (2, "c"), (3, "d")):
                    file.write(json.dumps({"turn": turn, "synced": {"checksum": checksum}}) + "\n")
            self.assertEqual(net_check.record_checksums(record), {8: "a", 10: "b", 12: "c", 13: "d"})

    def test_a_record_with_no_land_keeps_its_turns(self):
        with tempfile.TemporaryDirectory() as folder:
            record = os.path.join(folder, "record.jsonl")
            with open(record, "w", encoding="utf-8") as file:
                for turn in (5, 6, 2):
                    file.write(json.dumps({"turn": turn, "synced": {"checksum": str(turn)}}) + "\n")
            self.assertEqual(net_check.record_checksums(record), {5: "5", 6: "6", 2: "2"})

    def test_a_part_after_the_land_is_at_the_turn_of_the_game(self):
        with tempfile.TemporaryDirectory() as folder:
            log = os.path.join(folder, "client.log")
            with open(log, "w", encoding="utf-8") as file:
                file.write(
                    "Before turn 10, the world loaded the land of the game server: the turns go on from turn 0\n"
                )
                file.write("The world parts from the server's world at turn 4 (this 1, server 2)\n")
            self.assertEqual(net_check.session_part_turns(log), [14])


@unittest.skipIf(net_check is None, "net_check needs the cryptography package")
class LinuxServerCommand(unittest.TestCase):
    def test_the_paths_and_the_listen_address_change_for_the_container(self):
        out, game, linux = os.path.abspath("E:/out"), os.path.abspath("C:/game"), os.path.abspath("E:/srv")
        command = [
            "server.exe",
            "-g",
            game,
            "-l",
            os.path.join(out, "server", "server.log"),
            "--listen",
            "127.0.0.1:0",
            f"--profile-folder={os.path.join(out, 'profile')}",
            "-s",
            "Land1.txt",
        ]
        result = net_check.linux_server_command(command, linux, "image:1", out, game, "test-name")
        inner = result[result.index("image:1") + 1 :]
        self.assertEqual(inner[:5], ["/srv/openblack-server", "-g", "/game", "-l", "/out/server/server.log"])
        port = inner[6].split(":")[1]
        self.assertEqual(inner[6], f"0.0.0.0:{port}")
        self.assertIn(f"127.0.0.1:{port}:{port}", result)
        self.assertEqual(inner[7:], ["--profile-folder=/out/profile", "-s", "Land1.txt"])

    def test_the_container_gets_a_closed_report_address_by_default(self):
        saved = os.environ.pop("SENTRY_DSN", None)
        try:
            result = net_check.linux_server_command(["server.exe"], "E:/srv", "image:1", "E:/out", "C:/game", "n")
        finally:
            if saved is not None:
                os.environ["SENTRY_DSN"] = saved
        self.assertIn(f"SENTRY_DSN={net_check.NO_REPORTS_DSN}", result)

    def test_the_probe_asks_the_server_for_its_version_with_a_developer_option(self):
        result = net_check.linux_server_tools_probe("E:/srv", "image:1")
        inner = result[result.index("image:1") + 1 :]
        self.assertEqual(inner, ["/srv/openblack-server", "--seed", "1", "--version"])
        self.assertIn(f"{os.path.abspath('E:/srv')}:/srv:ro", result)

    def test_a_shipping_server_has_no_developer_tools(self):
        output = (
            "This build has no developer tools: it ignores the option --seed\nopenblack-server 0.1.0 (build id abc)\n"
        )
        self.assertIs(net_check.developer_tools_of_probe(0, output), False)

    def test_a_server_with_the_developer_tools_takes_the_option(self):
        self.assertIs(net_check.developer_tools_of_probe(0, "openblack-server 0.1.0 (build id abc)\n"), True)

    def test_a_server_that_did_not_answer_is_not_known(self):
        self.assertIsNone(net_check.developer_tools_of_probe(125, "Unable to find image 'image:1' locally\n"))
        self.assertIsNone(net_check.developer_tools_of_probe(0, ""))


def rejoin_server_lines(back_at=500, defeated=False):
    lines = ["The player of slot 1 lost the connection; the god waits"]
    if back_at is not None:
        lines.append(f"The player of god 1 comes back at turn {back_at}")
    if defeated:
        lines.append("The player of slot 1 did not come back: the god is defeated")
    return lines


def rejoin_back_lines(compared=1499, same=1499, part_at=None):
    lines = [
        "Joined the game server as god in slot 1",
        f"Network game: {compared} turns compared with the server, {same} the same",
    ]
    if part_at is not None:
        lines.append(f"The world parts from the server's world at turn {part_at}")
    return lines


@unittest.skipIf(net_check is None, "net_check needs the cryptography package")
class Rejoin(unittest.TestCase):
    def back_turns(self, first, last, changed=()):
        return {turn: f"{turn:016x}" if turn not in changed else "ffffffffffffffff" for turn in range(first, last + 1)}

    def test_a_new_process_in_step_to_the_last_turn_passes(self):
        result = net_check.rejoin_result(
            rejoin_server_lines(), turns(1999), self.back_turns(501, 1999), rejoin_back_lines(), 1, 1999
        )
        self.assertTrue(result["passed"])
        self.assertEqual(result["back_at_turn"], 500)
        self.assertEqual(result["first_compared"], 501)
        self.assertEqual(result["compared"], 1499)

    def test_a_different_turn_after_the_rejoin_fails(self):
        result = net_check.rejoin_result(
            rejoin_server_lines(), turns(1999), self.back_turns(501, 1999, changed=(800,)), rejoin_back_lines(), 1, 1999
        )
        self.assertFalse(result["passed"])
        self.assertEqual(result["different"], [800])

    def test_a_god_that_the_server_defeated_fails(self):
        result = net_check.rejoin_result(
            rejoin_server_lines(defeated=True), turns(1999), self.back_turns(501, 1999), rejoin_back_lines(), 1, 1999
        )
        self.assertFalse(result["passed"])
        self.assertTrue(result["defeated"])

    def test_the_defeat_after_the_last_turn_does_not_count(self):
        lines = rejoin_server_lines() + [f"turn {turn} checksum {turn:016x}" for turn in range(1, 2004)]
        lines += [
            "The player of slot 1 lost the connection; the god waits",
            "The player of slot 1 did not come back: the god is defeated",
        ]
        result = net_check.rejoin_result(lines, turns(2003), self.back_turns(501, 1999), rejoin_back_lines(), 1, 1999)
        self.assertTrue(result["passed"])
        self.assertEqual(result["defeated"], [])
        self.assertEqual(result["away"], ["The player of slot 1 lost the connection; the god waits"])

    def test_with_no_checksums_of_the_server_the_session_counts_decide(self):
        result = net_check.rejoin_result(
            rejoin_server_lines(594), {}, self.back_turns(595, 2000), rejoin_back_lines(1400, 1400), 1, 1999
        )
        self.assertTrue(result["passed"])
        self.assertFalse(result["server_checksums"])
        result = net_check.rejoin_result(
            rejoin_server_lines(594), {}, self.back_turns(595, 2000), rejoin_back_lines(1400, 1399), 1, 1999
        )
        self.assertFalse(result["passed"])
        result = net_check.rejoin_result(
            rejoin_server_lines(594), {}, self.back_turns(595, 2000), rejoin_back_lines(600, 600), 1, 1999
        )
        self.assertFalse(result["passed"])

    def test_a_player_that_the_server_did_not_take_back_fails(self):
        result = net_check.rejoin_result(
            rejoin_server_lines(back_at=None), turns(1999), {}, ["The game server refused the join: replay"], 1, 1999
        )
        self.assertFalse(result["passed"])
        self.assertIsNone(result["back_at_turn"])
        self.assertEqual(result["refused"], ["The game server refused the join: replay"])

    def test_a_new_process_that_stops_before_the_last_turn_fails(self):
        result = net_check.rejoin_result(
            rejoin_server_lines(), turns(1999), self.back_turns(501, 1200), rejoin_back_lines(699, 699), 1, 1999
        )
        self.assertFalse(result["passed"])
        self.assertFalse(result["reached_last_turn"])

    def test_a_session_that_parts_fails(self):
        result = net_check.rejoin_result(
            rejoin_server_lines(), turns(1999), self.back_turns(501, 1999), rejoin_back_lines(part_at=900), 1, 1999
        )
        self.assertFalse(result["passed"])
        self.assertEqual(result["parts"], [900])

    def test_the_comes_back_line_of_another_slot_does_not_count(self):
        lines = ["The player of god 0 comes back at turn 500"]
        result = net_check.rejoin_result(lines, turns(1999), self.back_turns(501, 1999), rejoin_back_lines(), 1, 1999)
        self.assertFalse(result["passed"])

    def test_the_new_process_writes_its_files_into_its_own_folder(self):
        command = [
            "openblack.exe",
            "-l",
            "a/client.log",
            "--sim-record",
            "a/record.jsonl",
            "--join-ticket-file",
            "a/join_ticket.txt",
            "--sim-trace-draws",
            "a/draws.tsv",
            "--sim-still-hand",
            "--background",
        ]
        again = net_check.rejoin_command(command, "b", "b/join_ticket.txt")
        self.assertEqual(
            again,
            [
                "openblack.exe",
                "-l",
                os.path.join("b", "client.log"),
                "--sim-record",
                os.path.join("b", "record.jsonl"),
                "--join-ticket-file",
                "b/join_ticket.txt",
                "--sim-trace-draws",
                os.path.join("b", "draws.tsv"),
                "--sim-still-hand",
                "--background",
            ],
        )
        self.assertEqual(command[2], "a/client.log")

    def test_the_options_of_the_rejoin(self):
        problem = net_check.rejoin_option_problem
        self.assertIsNone(problem(500, 5, 10, 2000, 2, False, False))
        self.assertIn("second client", problem(500, 5, 10, 2000, 1, False, False))
        self.assertIn("--stop-second-after", problem(500, 5, 10, 2000, 2, True, False))
        self.assertIn("--scenario", problem(500, 5, 10, 2000, 2, False, True))
        self.assertIn("multiple of 100", problem(550, 5, 10, 2000, 2, False, False))
        self.assertIn("multiple of 100", problem(2000, 5, 10, 2000, 2, False, False))
        self.assertIn("--come-back-seconds", problem(500, 10, 10, 2000, 2, False, False))


@unittest.skipIf(net_check is None, "net_check needs the cryptography package")
class SessionJudgement(unittest.TestCase):
    """A client against the Linux server: no checksum line for each turn, so the session counts and the server's summary
    of the slot are the compare"""

    @staticmethod
    def server_lines(
        slot0="2000 checksums compared, 2000 the same, first different none",
        slot1="2000 checksums compared, 2000 the same, first different none",
    ):
        return [
            "[game] [info] Slot 0: 1900 checksums compared, 1900 the same",
            f"[game] [info] [DedicatedServer.cpp:2002] Network game: slot 0: commands [1x10 1x24], {slot0}, 0 resumes",
            f"[game] [info] [DedicatedServer.cpp:2002] Network game: slot 1: commands [14x10 51x36], {slot1}, 1 resumes",
        ]

    def test_a_good_run_is_the_same(self):
        for slot in (0, 1):
            result = net_check.session_judgement(self.server_lines(), slot, (1999, 1999, 0), 1999)
            self.assertTrue(result["ok"], result)

    def test_the_summary_of_each_slot_is_read(self):
        lines = self.server_lines(slot1="1912 checksums compared, 1912 the same, first different none")
        self.assertEqual(net_check.server_slot_summaries(lines), {0: (2000, 2000, None), 1: (1912, 1912, None)})

    def test_a_client_that_differs_is_not_the_same(self):
        result = net_check.session_judgement(self.server_lines(), 0, (1999, 1990, 0), 1999)
        self.assertFalse(result["ok"])
        self.assertFalse(result["session_same"])

    def test_a_desync_in_the_summary_of_the_server_is_not_the_same(self):
        lines = self.server_lines(slot1="2000 checksums compared, 1700 the same, first different 1234")
        self.assertTrue(net_check.session_judgement(lines, 0, (1999, 1999, 0), 1999)["ok"])
        result = net_check.session_judgement(lines, 1, (1999, 1999, 0), 1999)
        self.assertFalse(result["ok"])
        self.assertFalse(result["server_same"])
        self.assertEqual(result["server_slot"], (2000, 1700, "1234"))

    def test_a_first_different_turn_with_all_the_same_is_not_the_same(self):
        lines = self.server_lines(slot0="2000 checksums compared, 2000 the same, first different 55")
        self.assertFalse(net_check.session_judgement(lines, 0, (1999, 1999, 0), 1999)["ok"])

    def test_no_summary_or_no_counts_is_not_the_same(self):
        self.assertFalse(net_check.session_judgement([], 0, (1999, 1999, 0), 1999)["ok"])
        self.assertFalse(net_check.session_judgement(self.server_lines(), 0, None, 1999)["ok"])
        self.assertFalse(net_check.session_judgement(self.server_lines(), 5, (1999, 1999, 0), 1999)["ok"])

    def test_a_client_that_compared_few_turns_is_not_the_same(self):
        result = net_check.session_judgement(self.server_lines(), 0, (300, 300, 0), 1999)
        self.assertFalse(result["enough"])
        self.assertFalse(result["ok"])


@unittest.skipIf(net_check is None, "net_check needs the cryptography package")
class ServerSilences(unittest.TestCase):
    def test_the_pauses_name_the_server_or_a_client(self):
        pauses = net_check.parse_pauses(["server:200:5", "2:300:20.5"])
        self.assertEqual(
            [(p["who"], p["turn"], p["seconds"]) for p in pauses], [("server", 200, 5.0), ("2", 300, 20.5)]
        )
        with self.assertRaises(ValueError):
            net_check.parse_pauses(["web:200:5"])

    def test_the_silences_of_a_client_log(self):
        with tempfile.TemporaryDirectory() as folder:
            log = os.path.join(folder, "client.log")
            with open(log, "w", encoding="utf-8") as file:
                file.write(
                    "[w] net: No message from the server for 409 ms: the hand and the camera stop\n"
                    "[w] net: No message from the server for 50 s on an open socket: the client tries to come back\n"
                    "[i] net: The silence of the server ended after 30044 ms (0 commands of the player in it)\n"
                )
            seen = net_check.silence_lines(log)
        self.assertEqual(seen["starts"], 1)
        self.assertEqual(seen["limit"], 1)
        self.assertEqual(seen["ends"], [{"after_ms": 30044, "commands": 0}])


@unittest.skipIf(net_check is None, "net_check needs the cryptography package")
class LandgenHashLines(unittest.TestCase):
    """The case island-landgen: each client must have the hash of each generated land of the server"""

    def write(self, folder, name, lines):
        path = os.path.join(folder, name)
        with open(path, "w", encoding="utf-8") as file:
            file.write("".join(line + "\n" for line in lines))
        return path

    def test_clients_with_the_hash_of_the_server_are_the_same(self):
        with tempfile.TemporaryDirectory() as folder:
            server = self.write(folder, "server.log", ["The server's generated land has the hash 0123456789abcdef"])
            client = self.write(
                folder, "client.log", ["The generated land has the hash of the game server: 0123456789abcdef"]
            )
            self.assertTrue(net_check.landgen_hash_lines(server, [client, client])["same"])

    def test_a_client_that_refused_its_land_is_not_the_same(self):
        with tempfile.TemporaryDirectory() as folder:
            server = self.write(folder, "server.log", ["The server's generated land has the hash 0123456789abcdef"])
            good = self.write(
                folder, "good.log", ["The generated land has the hash of the game server: 0123456789abcdef"]
            )
            bad = self.write(folder, "bad.log", ["The generated land is not the land of the game server: other hash"])
            self.assertFalse(net_check.landgen_hash_lines(server, [good, bad])["same"])
            # A server with no generated land is not a check that passed
            empty = self.write(folder, "empty.log", [])
            self.assertFalse(net_check.landgen_hash_lines(empty, [good])["same"])


@unittest.skipIf(net_check is None, "net_check needs the cryptography package")
class WindowSizeChanges(unittest.TestCase):
    def write_log(self, folder, lines):
        log = os.path.join(folder, "client.log")
        with open(log, "w", encoding="utf-8") as file:
            file.write("".join(line + "\n" for line in lines))
        return log

    def test_a_log_with_no_change_of_the_window_gives_no_line(self):
        with tempfile.TemporaryDirectory() as folder:
            log = self.write_log(folder, ["[game] [info] net: Network game: 100 turns compared with the server"])
            self.assertEqual(net_check.window_size_changes(log), [])

    def test_each_change_of_the_window_gives_one_line(self):
        with tempfile.TemporaryDirectory() as folder:
            log = self.write_log(
                folder,
                [
                    "[game] [info] [GameView.cpp:327] The game draws at the new window size 2076x1143",
                    "[game] [info] net: Network game: 400 turns compared with the server, 400 the same",
                    "[game] [info] [GameView.cpp:327] The game draws at the new window size 216x1355",
                ],
            )
            changes = net_check.window_size_changes(log)
            self.assertEqual(len(changes), 2)
            self.assertTrue(changes[1].endswith("216x1355"))

    def test_a_missing_log_gives_no_line(self):
        with tempfile.TemporaryDirectory() as folder:
            self.assertEqual(net_check.window_size_changes(os.path.join(folder, "client.log")), [])

    def test_the_exit_code_of_an_input_that_is_not_judged_is_not_a_pass_or_a_fault(self):
        self.assertNotIn(net_check.EXIT_INPUT_NOT_JUDGED, (0, 1))


if __name__ == "__main__":
    unittest.main()
