#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Tests of the summary and the comparison of simulation runs, on records made here"""

import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import sim_report  # noqa: E402


def record(turn, stage=0, flags=None, hash_value="a", state="s", turn_ms=1.0, plan="Eat"):
    return {
        "type": "record",
        "turn": turn,
        "turns": 100,
        "turn_ms": turn_ms,
        "turn_ms_max": turn_ms * 2,
        "frame_ms": 0.5,
        "frame_ms_max": 1.0,
        "memory_mb": 100.0 + turn / 1000,
        "entities": 10,
        "hash": hash_value,
        "flags": flags or [],
        "wall_s": turn / 100,
        "creature": {
            "stage": stage,
            "age": turn // 1000,
            "size": 1.0,
            "hunger": 0.5,
            "tiredness": 0.1,
            "health": 1.0,
            "alignment": 0.0,
            "plan": {"action": plan},
            "activity": "Acting on a desire",
            "beliefs": {"count": 3},
            "state_hash": state,
        },
    }


def lines(items):
    return [json.dumps(item) for item in items]


class ReadTests(unittest.TestCase):
    def test_a_cut_last_line_is_left_out(self):
        text = lines([{"type": "start", "seed": 4}, record(100)]) + ['{"type": "rec']
        start, records, end = sim_report.read_records(text)
        self.assertEqual(start["seed"], 4)
        self.assertEqual(len(records), 1)
        self.assertIsNone(end)


class SummaryTests(unittest.TestCase):
    def test_a_clean_run_is_stable(self):
        start = {"type": "start", "seed": 1, "fast": True, "frame_ms": 20, "every": 100}
        records = [record(100), record(200, stage=1), record(300, stage=1)]
        end = {"type": "end", "turn": 300, "wall_s": 2.0, "longest": [{"key": "plan:Eat", "turns": 200, "limit": None}]}
        result = sim_report.summary(start, records, end, ["[info] all well"], 0)
        self.assertEqual(result["verdict"], "stable")
        self.assertEqual(result["stages"], {"0": 100, "1": 200})
        self.assertAlmostEqual(result["turns_per_second"], 100.0)
        self.assertAlmostEqual(result["times_real_time"], 10.0)
        self.assertEqual(result["plans"], {"Eat": 3})
        self.assertIn("Verdict: **stable**", sim_report.markdown(result))

    def test_the_processor_time_of_the_turns_shows_when_the_records_have_it(self):
        records = [record(100), record(200), record(300)]
        end = {"type": "end", "turn": 300, "wall_s": 2.0}
        self.assertIsNone(sim_report.summary(None, records, end, [], 0)["turn_cpu_ms_start"])
        self.assertNotIn("Turn processor time", sim_report.markdown(sim_report.summary(None, records, end, [], 0)))
        for item, cpu in zip(records, (0.5, 0.5, 2.0)):
            item["turn_cpu_ms"] = cpu
        result = sim_report.summary(None, records, end, [], 0)
        self.assertAlmostEqual(result["turn_cpu_ms_start"], 0.5)
        self.assertAlmostEqual(result["turn_cpu_ms_end"], 2.0)
        self.assertIn("Turn processor time 0.500 ms at the start, 2.000 ms at the end", sim_report.markdown(result))

    def test_flags_errors_and_crashes_are_problems(self):
        flag = {"kind": "growth", "what": "list:beliefs", "turn": 200, "detail": "grew"}
        records = [record(100), record(200, flags=[flag])]
        end = {"type": "end", "turn": 200, "wall_s": 1.0}
        self.assertEqual(sim_report.summary(None, records, end, [], 0)["verdict"], "problems")
        clean = [record(100), record(200)]
        log = ["[2026] [game] [error] the file is missing"]
        result = sim_report.summary(None, clean, end, log, 0)
        self.assertEqual(result["log"]["counts"], {"error": 1})
        self.assertEqual(result["verdict"], "problems")
        self.assertEqual(sim_report.summary(None, clean, end, [], 3)["verdict"], "problems")
        self.assertEqual(sim_report.summary(None, clean, None, [], 0)["verdict"], "problems")

    def test_a_lost_game_ends_the_run_and_the_report_tells_it(self):
        records = [record(100), record(200)]
        end = {"type": "end", "turn": 250, "wall_s": 1.0, "game_over": True}
        result = sim_report.summary(None, records, end, [], 0)
        self.assertTrue(result["game_over"])
        self.assertIn("The game is over", sim_report.markdown(result))
        played_on = sim_report.summary(None, records, {"type": "end", "turn": 200, "wall_s": 1.0}, [], 0)
        self.assertFalse(played_on["game_over"])
        self.assertNotIn("The game is over", sim_report.markdown(played_on))

    def test_asserts_count_at_any_level(self):
        log = ["[warning] Assertion failed: x", "[warning] the creature is hungry"]
        self.assertEqual(sim_report.scan_log(log)["counts"], {"assert": 1})


class CompareTests(unittest.TestCase):
    def test_the_same_runs_agree(self):
        first = [record(100), record(200)]
        self.assertEqual(
            sim_report.compare(first, [record(100), record(200)]), {"same": True, "compared": 2, "turn": None}
        )

    def test_the_first_turn_that_differs_is_found(self):
        first = [record(100), record(200), record(300)]
        second = [record(100), record(200, hash_value="b"), record(300, state="t")]
        second[1]["hash_parts"] = {"Villager": "1"}
        first[1]["hash_parts"] = {"Villager": "2"}
        result = sim_report.compare(first, second)
        self.assertFalse(result["same"])
        self.assertEqual(result["turn"], 200)
        self.assertTrue(result["creature_same"])
        self.assertEqual(result["parts"], ["Villager"])

    def test_runs_with_other_draws_do_not_agree(self):
        first = [record(100), record(200)]
        second = [record(100), record(200)]
        for item in first + second:
            item["seeds"], item["draws"] = [7, 9], item["turn"] * 3
        self.assertTrue(sim_report.compare(first, second)["same"])
        second[1]["seeds"] = [8, 9]
        result = sim_report.compare(first, second)
        self.assertFalse(result["same"])
        self.assertEqual(result["turn"], 200)
        self.assertFalse(result["draws_same"])
        second[1]["seeds"], second[1]["draws"] = [7, 9], 601
        self.assertEqual(sim_report.compare(first, second)["draws"], [600, 601])

    def test_the_first_record_that_differs_names_its_fields(self):
        first = [record(100), record(200)]
        second = [record(100), record(200)]
        for item in first + second:
            item["seeds"], item["draws"], item["counts"] = [7, 9], 600, {"Villager": 3}
        second[1]["seeds"] = [7, 10]
        second[1]["counts"] = {"Villager": 4}
        result = sim_report.compare(first, second)
        self.assertEqual(result["differs"], ["counts", "seeds.local"])
        self.assertEqual(result["seeds"], [[7, 9], [7, 10]])
        self.assertEqual(result["counts"], {"Villager": [3, 4]})

    def test_runs_with_no_turn_in_common_do_not_agree(self):
        self.assertFalse(sim_report.compare([record(100)], [record(200)])["same"])

    def test_a_second_world_compares_with_the_second_world(self):
        # A scenario that loads a land after the first turns of the testbed starts its turns again
        first = [
            record(1, hash_value="t1"),
            record(2, hash_value="t2"),
            record(1, hash_value="l1"),
            record(2, hash_value="l2"),
        ]
        second = [dict(item) for item in first]
        self.assertEqual(sim_report.compare(first, second), {"same": True, "compared": 4, "turn": None})
        self.assertEqual(
            sim_report.compare_synced(
                [dict(item, synced={"hash": item["hash"]}) for item in first],
                [dict(item, synced={"hash": item["hash"]}) for item in second],
            )["compared"],
            4,
        )
        second[3] = record(2, hash_value="other")
        result = sim_report.compare(first, second)
        self.assertEqual((result["turn"], result["world"]), (2, 1))


def synced_record(turn, hash_value="s", local=9, drawn="d", parts=None):
    synced = {"hash": hash_value, "seed": 7, "draws": turn * 3}
    if parts is not None:
        synced["parts"] = parts
    return {"type": "record", "turn": turn, "hash": drawn, "seeds": [7, local], "synced": synced}


class CompareSyncedTests(unittest.TestCase):
    def test_other_local_draws_and_drawn_places_agree(self):
        first = [synced_record(1), synced_record(2)]
        other = [synced_record(1, local=4, drawn="x"), synced_record(2, local=5, drawn="y")]
        self.assertEqual(sim_report.compare_synced(first, other), {"same": True, "compared": 2, "turn": None})

    def test_the_first_synced_world_that_differs_names_its_parts(self):
        first = [synced_record(1, parts={"Villager": "1", "Tree": "2"}), synced_record(2, parts={"Villager": "1"})]
        other = [
            synced_record(1, parts={"Villager": "1", "Tree": "2"}),
            synced_record(2, hash_value="t", parts={"Villager": "3"}),
        ]
        result = sim_report.compare_synced(first, other)
        self.assertFalse(result["same"])
        self.assertEqual(result["turn"], 2)
        self.assertEqual(result["parts"], ["Villager"])

    def test_records_without_the_synced_world_do_not_agree(self):
        plain = {"type": "record", "turn": 1, "hash": "a"}
        self.assertFalse(sim_report.compare_synced([plain], [plain])["same"])


class CompareSavesTests(unittest.TestCase):
    def test_the_same_saves_agree(self):
        data = b"headECSW1234RCTX5678"
        self.assertEqual(sim_report.compare_saves(data, data), {})

    def test_each_block_counts_its_bytes_that_differ(self):
        first = b"headECSW1234RCTX5678"
        second = b"headECSW1934RCTX5600"
        self.assertEqual(sim_report.compare_saves(first, second), {"ECSW": 1, "RCTX": 2})

    def test_saves_of_other_sizes_say_so(self):
        self.assertEqual(sim_report.compare_saves(b"ECSW12", b"ECSW123"), {"size": [6, 7]})


class UnregisteredTests(unittest.TestCase):
    def test_a_log_line_gives_its_names(self):
        line = "[2026-10-25 12:00:00] [game] [error] unregistered component storage: Alpha, Beta"
        self.assertEqual(sim_report.unregistered_in_text([line]), {"Alpha", "Beta"})

    def test_a_record_gives_the_names_of_its_synced_part(self):
        line = json.dumps({"type": "record", "turn": 5, "synced": {"hash": "a", "unregistered": ["Alpha"]}})
        self.assertEqual(sim_report.unregistered_in_text([line]), {"Alpha"})

    def test_a_checksum_line_gives_its_names(self):
        line = '{"turn":1,"checksum":"0000000000000002","unregistered":["Alpha","Beta"]}'
        self.assertEqual(sim_report.unregistered_in_text([line]), {"Alpha", "Beta"})

    def test_a_flag_that_quotes_the_message_is_not_read_as_names(self):
        flag = {"kind": "Log", "what": "unregistered component storage: Alpha", "detail": "x"}
        line = json.dumps({"type": "record", "turn": 5, "flags": [flag]})
        self.assertEqual(sim_report.unregistered_in_text([line]), set())

    def test_a_clean_run_has_none(self):
        self.assertEqual(sim_report.unregistered_in_text(["[info] nothing", json.dumps(record(1))]), set())

    def test_a_missing_file_has_none(self):
        self.assertEqual(sim_report.unregistered_in_files("no/such/file.log", None), set())

    def test_the_summary_is_a_problem_when_a_log_has_a_name(self):
        result = sim_report.summary(
            {}, [record(10)], {"turn": 10}, ["[error] unregistered component storage: Alpha"], 0
        )
        self.assertEqual(result["unregistered"], ["Alpha"])
        self.assertEqual(result["verdict"], "problems")
        self.assertIn("unregistered component storage: Alpha", sim_report.markdown(result))

    def test_the_line_has_the_sorted_names(self):
        self.assertEqual(sim_report.unregistered_line({"Beta", "Alpha"}), "unregistered component storage: Alpha, Beta")


class LeashCommands(unittest.TestCase):
    LINES = [
        "[game] [info] Leash command: player 1 presses the leash key at turn 300: creature 51 wears leash 2 of player 1, "
        "held in the hand",
        "[game] [info] Network game: 300 turns compared with the server, 300 the same",
        "[game] [info] Leash command: player 1 goes into the temple at turn 420: creature 51 wears no leash",
        "[game] [info] Leash command: player 0 presses the leash key at turn 500: the player has no creature",
    ]

    def test_gives_each_command_in_its_order(self):
        self.assertEqual(
            sim_report.leash_commands_in_text(self.LINES),
            [
                (300, 1, "presses the leash key", "creature 51 wears leash 2 of player 1, held in the hand"),
                (420, 1, "goes into the temple", "creature 51 wears no leash"),
                (500, 0, "presses the leash key", "the player has no creature"),
            ],
        )

    def test_a_command_after_the_last_common_turn_is_not_given(self):
        self.assertEqual([command[0] for command in sim_report.leash_commands_in_text(self.LINES, 499)], [300, 420])

    def test_an_observer_compares_from_the_turn_of_its_world(self):
        commands = sim_report.leash_commands_in_text(self.LINES)
        self.assertEqual([command[0] for command in sim_report.leash_commands_from_turn(commands, 420)], [420, 500])


class HandDeeds(unittest.TestCase):
    LINES = [
        "[game] [info] Hand deed: the hand of player 0 scoops from thing 140",
        "[game] [info] Hand deed: the hand of player 0 throws thing 900",
        "[game] [info] Hand deed: the hand of player 1 takes thing 77",
        "[game] [info] Hand deed: the hand of player 0 throws thing 901",
        "[game] [info] Network game: 100 turns compared with the server, 100 the same",
    ]

    def test_counts_each_deed_of_each_player(self):
        self.assertEqual(sim_report.hand_deeds_in_text(self.LINES), {0: {"scoops": 1, "throws": 2}, 1: {"takes": 1}})

    def test_a_gift_to_a_creature_is_a_deed_of_its_own(self):
        lines = [
            "[game] [info] Hand deed: the hand of player 0 takes thing 77 at turn 300",
            "[game] [info] Hand deed: the hand of player 0 gives thing 77 at turn 320",
        ]
        self.assertEqual(sim_report.hand_deeds_in_text(lines), {0: {"takes": 1, "gives": 1}})

    def test_a_deed_after_the_last_common_turn_is_not_counted(self):
        lines = [
            "[game] [info] Hand deed: the hand of player 1 takes thing 77 at turn 1990",
            "[game] [info] Hand deed: the hand of player 1 puts down thing 77 at turn 1995",
            "[game] [info] Hand deed: the hand of player 1 takes thing 78 at turn 2000",
            "[game] [info] Hand deed: the hand of player 1 takes thing 79",
        ]
        self.assertEqual(sim_report.hand_deeds_in_text(lines, 1999), {1: {"takes": 2, "puts_down": 1}})
        self.assertEqual(sim_report.hand_deeds_in_text(lines, 2000), {1: {"takes": 3, "puts_down": 1}})
        self.assertEqual(sim_report.hand_deeds_in_text(lines), {1: {"takes": 3, "puts_down": 1}})

    def test_a_deed_line_at_the_last_compared_turn_is_in_the_next_turn(self):
        # The server did the turn after checksum 2000 and put down at turn 2000. The client ended at checksum 2000.
        server = [
            "Hand deed: the hand of player 0 takes thing 42 at turn 1966",
            "Hand deed: the hand of player 0 puts down thing 42 at turn 2000",
        ]
        client = ["Hand deed: the hand of player 0 takes thing 42 at turn 1966"]
        self.assertEqual(sim_report.last_deed_turn(2000), 1999)
        self.assertIsNone(sim_report.last_deed_turn(None))
        until = sim_report.last_deed_turn(2000)
        self.assertEqual(sim_report.hand_deeds_in_text(server, until), sim_report.hand_deeds_in_text(client, until))
        self.assertNotEqual(sim_report.hand_deeds_in_text(server, 2000), sim_report.hand_deeds_in_text(client, 2000))

    def test_logs_that_part_only_after_the_last_turn_are_the_same(self):
        # The game plays on one turn after the last compared turn, and gods 2 to 4 put down at turn 101 there
        game = [
            "Hand deed: the hand of player 5 puts down thing 451 at turn 100",
            "Hand deed: the hand of player 2 puts down thing 259 at turn 101",
            "Hand deed: the hand of player 12 puts down thing 900 at turn 101",
        ]
        server = ["Hand deed: the hand of player 5 puts down thing 451 at turn 100"]
        with tempfile.TemporaryDirectory() as folder:
            paths = []
            for name, lines in (("game.log", game), ("server.log", server)):
                paths.append(os.path.join(folder, name))
                with open(paths[-1], "w", encoding="utf-8") as file:
                    file.write(chr(10).join(lines) + chr(10))
            first, second, same = sim_report.hand_deeds_of_both(paths[0], paths[1], 100)
            self.assertTrue(same)
            self.assertEqual(first, {5: {"puts_down": 1}})
            self.assertEqual(second, first)
            # Up to the later turn, the logs do part, also for a slot above 9
            first, second, same = sim_report.hand_deeds_of_both(paths[0], paths[1], 101)
            self.assertFalse(same)
            self.assertEqual(first[12], {"puts_down": 1})

    def test_a_missing_file_tells_of_no_deed(self):
        self.assertEqual(sim_report.hand_deeds_in_file(os.path.join(os.path.dirname(__file__), "no-such.log")), {})

    def test_missing_deeds_are_those_done_fewer_times_than_expected(self):
        deeds = {"scoops": 1, "throws": 2}
        self.assertEqual(sim_report.missing_deeds(deeds, {"scoops": 1, "throws": 1}), {})
        self.assertEqual(
            sim_report.missing_deeds(deeds, {"takes": 1, "throws": 3}), {"takes": [0, 1], "throws": [2, 3]}
        )


class DecidedGameTests(unittest.TestCase):
    def test_the_first_decided_line_gives_the_turn(self):
        lines = [
            "[info] Turn 1: the god of player 2 is out of the game",
            "[info] [GameEndSystem.cpp:198] Turn 3: the god of player 0 is out of the game, and the game is decided",
            "[info] Turn 9: the god of player 1 is out of the game, and the game is decided",
        ]
        self.assertEqual(sim_report.decided_at_turn_in_text(lines), 3)
        self.assertIsNone(sim_report.decided_at_turn_in_text(["[info] Turn 4: a villager is born"]))

    def test_a_missing_log_tells_of_no_decision(self):
        self.assertIsNone(sim_report.decided_at_turn_in_file(os.path.join(tempfile.gettempdir(), "no-such-log.txt")))

    def test_an_input_on_a_game_decided_at_the_start_compares_nothing_of_the_hand(self):
        self.assertIsNotNone(sim_report.hand_input_on_decided_game(True, 1))
        self.assertIsNotNone(sim_report.hand_input_on_decided_game(True, 0))

    def test_a_still_hand_or_a_later_decision_is_no_problem(self):
        self.assertIsNone(sim_report.hand_input_on_decided_game(False, 1))
        self.assertIsNone(sim_report.hand_input_on_decided_game(True, None))
        self.assertIsNone(sim_report.hand_input_on_decided_game(True, 2))

    def test_the_end_of_the_game_gives_the_winner_and_the_ranks(self):
        lines = [
            "[12:00:01] [game] [info] Turn 600: the god of player 0 won the game\n",
            "[12:00:01] [game] [info] Turn 600: the god of player 0 ends the game in with a share of 1 at place 2\r\n",
            "[12:00:01] [game] [info] Turn 600: the god of player 1 ends the game out with a share of 0.5 at place 1\n",
            "[12:00:02] [game] [info] Turn 5: the god of player 1 is out of the game\n",
        ]
        self.assertEqual(
            sim_report.game_end_in_text(lines),
            [
                "Turn 600: the god of player 0 won the game",
                "Turn 600: the god of player 0 ends the game in with a share of 1 at place 2",
                "Turn 600: the god of player 1 ends the game out with a share of 0.5 at place 1",
            ],
        )
        self.assertEqual(sim_report.game_end_in_file(os.path.join(tempfile.gettempdir(), "no-such-log.txt")), [])


if __name__ == "__main__":
    unittest.main()
