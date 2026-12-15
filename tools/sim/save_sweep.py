#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Round trips of the saved world over many testbed scenarios, or over a land, in one run of the game.

At each check the game is held, and three round trips follow with no frame and no turn between:

    world state   the world state that a game server sends is made, loaded and made again (saves.world_state_round_trip).
                  The two states must have the same bytes: a server snapshot and a rejoin load world states. The one
                  exception is a player in the temple: the load ends the visit (see save_diff.TEMPLE_VISIT_SECTIONS).
                  The world state keeps the altitudes of the land that the world changed (the LALT block).
    saved game    the game saves (A), loads A and saves (B), loads B and saves (C). Each load of a saved game starts a
                  game, as the game does: the player takes the alignment that the profile keeps, and the statistics
                  note the start again (see save_diff.GAME_START). Each load also makes each creature again from its
                  record and its mind file (see save_diff.CREATURE_RELOAD). B and C can differ only by the new
                  creatures; A and B can differ only by the start of a game and the new creatures. A saved game keeps
                  the altitudes that the world changed (the LALT block, deviation 168), as a world state does.

With --after N, each check also compares the world at the save with the world right after its load, and the game after
them:

    hash          ecs.hash with no ids at the save and right after the load of A must be the same. The hash leaves out
                  the things that each frame moves, also while the game is held, so they are not the state of the world
                  at a turn (HASH_EXCLUDE): the hand eases towards the pointer, and the glow of a script's highlight
                  stays between the highlight and the camera.
    turns         the same hash at the end of each of N turns after the save, and of N turns after the load of A, must be
                  the same. The game then sends no reports of its hand and its view (--sim-no-hand-reports): these
                  reports carry the camera, which moves at each frame, so they are input of the player and not state of
                  the world. With --hand-reports the game sends them all the same: the first report after a load
                  starts from the loaded camera and from the reports that the loaded world keeps, so on a still camera
                  the checksums are the same too. The tool also gives the first turn where the checksums of the synced
                  world differ. On a land with no computer god they are the same. Elsewhere they can differ, as each
                  load starts the mind of each computer god again and the sounds go (see save_diff.GAME_START): the
                  entities that the world makes after the load can then get other ids.

    python tools/sim/save_sweep.py --exe <openblack> --out E:/runs/sweep --scenarios all --turns 100
    python tools/sim/save_sweep.py --exe <openblack> --out E:/runs/land1 --land Land1.txt --at 0,500,2000
    python tools/sim/save_sweep.py --exe <openblack> --out E:/runs/land2 --land Land2.txt --at 50 --after 30

The result is one line of JSON for each check in sweep.jsonl, and a summary in sweep.json. The exit code is 0 only when
every world state has the same bytes, the new creatures explain every difference of the second saved-game round trip,
and the start of a game and the new creatures explain every difference of the first saved-game round trip. With --after,
also the hashes of each check must be the same.
"""

import argparse
import glob
import json
import os
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "inspector"))
sys.path.insert(0, HERE)

import openblack_inspector_mcp as inspector  # noqa: E402
import save_diff  # noqa: E402
import sim_paths  # noqa: E402
import sim_run  # noqa: E402

# The slots of the three saves of a saved-game round trip: none of them is an autosave slot
SLOTS = (10, 11, 12)
# How long a step waits for the next turn before it holds the game where it is, in seconds
STILL_WAIT = 10.0
# How long one scenario and its check can take before the tool stops that game and starts a new one, in seconds
SCENARIO_WAIT = 600.0
# How long the tool waits for the writer of the game to put a save in its slot, in seconds
WRITE_TIMEOUT = 60.0
# The things that each frame moves, so the hash of the world at a turn leaves them out: the hand eases towards the
# pointer, and the glow of a script's highlight stays between the highlight and the camera
HASH_EXCLUDE = ("HandGrab", "ScriptHighlightGlow")


def game_arguments(options):
    args = [
        "-g",
        options.game_path,
        "--skip-logos",
        "--seed",
        str(options.seed),
        "--inspect-port",
        "0",
        "--background",
        "--sim-fast",
        "--sim-draw-every",
        "0",
        "--sim-frame-ms",
        "20",
        "--sim-start-paused",
        "-n",
        "4000000000",
    ]
    if options.land:
        args += ["-s", options.land]
        if options.opening:
            args += ["--skip-opening", options.opening]
    else:
        args.append("--testbed")
    if options.after > 0 and not getattr(options, "hand_reports", False):
        # The reports of the hand and the view carry the camera, which moves at each frame. Without them, the turns after
        # a load get the same commands as the turns after the save.
        args.append("--sim-no-hand-reports")
    return args + options.extra


def saved_world(out, slot, since):
    """The world file of a slot that the game wrote after the time since, when the writer has put it there"""
    deadline = time.monotonic() + WRITE_TIMEOUT
    while time.monotonic() < deadline:
        found = [
            path
            for path in glob.glob(os.path.join(out, "Profiles", "**", f"{slot}.obsav"), recursive=True)
            if os.path.getmtime(path) >= since
        ]
        if found:
            path = max(found, key=os.path.getmtime)
            with open(path, "rb") as file:
                return file.read()
        time.sleep(0.1)
    raise RuntimeError(f"the game wrote no world file for slot {slot}")


def has_component(game, name):
    """Whether the registry has the component: ecs.hash can leave out only a component that the registry has"""
    try:
        game.call("ecs.entities", {"component": name})
        return True
    except RuntimeError:
        return False


def world_hash(game):
    """The hash of where every entity is, with no ids and with none of the things that each frame moves"""
    exclude = [name for name in HASH_EXCLUDE if has_component(game, name)]
    return game.call("ecs.hash", {"ids": False, "exclude": exclude}).get("hash")


def turn_values(game, turns):
    """The turn, the checksum of the synced world and the world hash at the end of each of some turns"""
    game.call("players.checksum", {"on": True})
    values = []
    for _ in range(turns):
        if not play_turns(game, 1):
            break
        last = game.call("players.checksum")
        values.append([last.get("turn"), last.get("checksum"), world_hash(game)])
    return values


def first_different(first, second, column):
    """The first turn where a column of two lists of turn values differs, or None when it is the same"""
    for a, b in zip(first, second):
        if a[column] != b[column]:
            return a[0]
    if len(first) != len(second):
        shorter = first if len(first) < len(second) else second
        return shorter[-1][0] + 1 if shorter else 0
    return None


def check(game, options, name):
    """The three round trips of one check: the result of each comparison"""
    state = game.wait_ready()
    entry = {"check": name, "turn": state.get("turn")}
    folder = os.path.join(options.out, "states")
    os.makedirs(folder, exist_ok=True)
    first_path = os.path.abspath(os.path.join(folder, "first.obsav"))
    again_path = os.path.abspath(os.path.join(folder, "again.obsav"))
    # A load of a world state ends a visit of the player to the temple. A server never visits the temple.
    try:
        in_temple = bool(game.call("temple.interior").get("active"))
    except RuntimeError:
        # A game with no temple has no visit
        in_temple = False
    answer = game.call("saves.world_state_round_trip", {"first": first_path, "again": again_path})
    altitudes = 0
    if not answer.get("loaded") or not answer.get("written"):
        entry["world_state"] = {"error": answer}
    else:
        with open(first_path, "rb") as file_a, open(again_path, "rb") as file_b:
            first = file_a.read()
            differs = save_diff.compare_files(first, file_b.read())
        altitudes = save_diff.changed_altitudes(first)
        unexplained = save_diff.not_temple_visit(differs) if in_temple else save_diff.differing_parts(differs)
        entry["world_state"] = {
            "same": not unexplained,
            "parts": save_diff.differing_parts(differs),
            "in_temple": in_temple,
            "changed_altitudes": altitudes,
        }
        if differs and options.keep:
            entry["world_state"]["report"] = save_diff.text_report(differs)
    first_slot, second_slot, third_slot = SLOTS
    hashes = [world_hash(game)] if options.after > 0 else []
    since = time.time() - 1.0
    if not game.call("saves.save", {"slot": first_slot, "name": "sweep"}).get("saved"):
        entry["saved_game"] = {"error": "the first save did not happen"}
        return entry
    a = saved_world(options.out, first_slot, since)
    # The turns after the save with no load, to compare with the turns after the load
    no_load = turn_values(game, options.after) if options.after > 0 else []
    results = {}
    after_load = []
    for slot, into in ((first_slot, second_slot), (second_slot, third_slot)):
        since = time.time() - 1.0
        answer = game.call("saves.load_and_save", {"slot": slot, "into": into, "name": "sweep"})
        if not answer.get("loaded") or not answer.get("saved"):
            entry["saved_game"] = {"error": answer}
            return entry
        results[into] = saved_world(options.out, into, since)
        if options.after > 0 and slot == first_slot:
            hashes.append(world_hash(game))
            after_load = turn_values(game, options.after)
    if options.after > 0:
        different = first_different(no_load, after_load, 2)
        entry["after_load"] = {
            "hash_same": hashes[0] == hashes[1],
            "hashes": hashes,
            "turns": len(no_load),
            "same": different is None and len(no_load) == options.after,
            "first_different_turn": different,
            "first_different_checksum_turn": first_different(no_load, after_load, 1),
        }
    b, c = results[second_slot], results[third_slot]
    game_start = save_diff.compare_files(a, b)
    again = save_diff.compare_files(b, c)
    unexplained = save_diff.not_game_start_or_creature_reload(game_start)
    unexplained_again = save_diff.not_creature_reload(again)
    entry["saved_game"] = {
        "same": not unexplained_again and not unexplained,
        "parts": save_diff.differing_parts(again),
        "not_creature_reload": unexplained_again,
        "game_start": save_diff.differing_parts(game_start),
        "not_game_start": unexplained,
    }
    if options.keep:
        if again:
            entry["saved_game"]["report"] = save_diff.text_report(again)
        if game_start:
            entry["saved_game"]["game_start_report"] = save_diff.text_report(game_start)
    return entry


def scenario_ids(game, wanted):
    if wanted != "all":
        return [item for item in wanted.split(",") if item]
    # The list comes in pages
    ids = []
    cursor = None
    while True:
        request = {"query": "game.scenarios", "params": {}, "fields": ["id"], "limit": 1000}
        if cursor is not None:
            request["cursor"] = cursor
        answer = game.connection.request(request)
        if not answer.get("ok"):
            raise RuntimeError(f"game.scenarios: {answer.get('error')}")
        page = answer.get("result") or {}
        ids += [item["id"] for item in page.get("items", [])]
        cursor = page.get("next_cursor")
        if cursor is None:
            return ids


def play_turns(game, turns):
    """Plays some turns and holds the game there: whether the turns went by. A scenario that holds the clock, as the
    temple does, plays no turn; the game is then held where it is once no turn went by for a short time."""
    game.call("game.step", {"turns": turns})
    turn = None
    moved = time.monotonic()
    while time.monotonic() - moved < STILL_WAIT:
        if game.process.poll() is not None:
            raise RuntimeError("the game stopped in a step")
        state = game.call("game.state")
        if state.get("stepping") is None:
            return True
        if state.get("turn") != turn:
            turn = state.get("turn")
            moved = time.monotonic()
        time.sleep(0.05)
    game.call("game.pause")
    return False


def start(options):
    game = sim_run.Game(options.exe, game_arguments(options), options.out)
    game.connect()
    game.wait_ready()
    return game


def sweep(options, record):
    """Every check of the run: a fresh game takes over when one stops"""
    results = []
    game = start(options)
    try:
        if options.land:
            turn = game.call("game.state").get("turn", 0)
            for at in sorted(int(item) for item in options.at.split(",") if item.strip()):
                if at > turn and not game.step_turns(at - turn):
                    break
                turn = game.call("game.state").get("turn", turn)
                results.append(check(game, options, f"{options.land}@{at}"))
                record.write(json.dumps(results[-1]) + "\n")
                record.flush()
            return results
        scenarios = scenario_ids(game, options.scenarios)
        if options.start_at:
            scenarios = scenarios[scenarios.index(options.start_at) :]
        for scenario in scenarios:
            # A game that does not answer is stopped, and the next scenario starts in a new game
            watchdog = threading.Timer(SCENARIO_WAIT, game.process.kill)
            watchdog.start()
            try:
                game.call("game.scenario", {"id": scenario})
                game.wait_ready()
                played = play_turns(game, options.turns) if options.turns > 0 else True
                entry = check(game, options, scenario)
                if not played:
                    entry["held"] = True
            except (RuntimeError, OSError, inspector.GameError) as error:
                entry = {"check": scenario, "error": str(error)}
                if game.process.poll() is not None:
                    entry["exit_code"] = game.process.returncode
                game.stop()
                game = start(options)
            finally:
                watchdog.cancel()
            results.append(entry)
            record.write(json.dumps(entry) + "\n")
            record.flush()
            print(
                json.dumps(
                    {key: entry.get(key) for key in ("check", "turn", "error")}
                    | {
                        "world_state": (entry.get("world_state") or {}).get("same"),
                        "saved_game": (entry.get("saved_game") or {}).get("same"),
                    }
                ),
                flush=True,
            )
        return results
    finally:
        game.stop()


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--exe", default=None, help="the game; by default the Debug build of this worktree")
    parser.add_argument("--config", default="Debug")
    parser.add_argument("--game-path", default=sim_paths.DEFAULT_GAME_PATH)
    parser.add_argument("--out", required=True)
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--scenarios", default="all", help="'all' or a comma list of scenario ids")
    parser.add_argument("--turns", type=int, default=100, help="the turns each scenario plays before its check")
    parser.add_argument("--start-at", default=None, help="start at this scenario of the list")
    parser.add_argument("--land", default=None, help="check a land, as Land1.txt, in place of the scenarios")
    parser.add_argument("--opening", default=None, help="with --land: the opening to skip, as cow")
    parser.add_argument("--at", default="0,500,2000", help="with --land: the turns of the checks")
    parser.add_argument("--keep", action="store_true", help="keep the text report of each difference")
    parser.add_argument(
        "--after",
        type=int,
        default=0,
        help="also compare the hash at the save and after the load, and this many turn checksums",
    )
    parser.add_argument(
        "--hand-reports",
        action="store_true",
        help="with --after: the game sends the reports of its hand and its view after the save and the load",
    )
    parser.add_argument("extra", nargs="*", help="more arguments for the game, after --")
    options = parser.parse_args(argv)
    options.exe = options.exe or sim_run.default_exe(options.config)
    os.makedirs(options.out, exist_ok=True)
    with open(os.path.join(options.out, "sweep.jsonl"), "w", encoding="utf-8") as record:
        results = sweep(options, record)
    failed = [
        entry["check"]
        for entry in results
        if "error" in entry
        or not (entry.get("world_state") or {}).get("same")
        or not (entry.get("saved_game") or {}).get("same")
        or (options.after > 0 and not (entry.get("after_load") or {}).get("same"))
        or (options.after > 0 and not (entry.get("after_load") or {}).get("hash_same"))
    ]
    summary = {"checks": len(results), "failed": failed, "same": not failed}
    with open(os.path.join(options.out, "sweep.json"), "w", encoding="utf-8") as file:
        json.dump(summary, file, indent=1)
    print(json.dumps({"checks": len(results), "failed": len(failed), "same": not failed}))
    return 0 if not failed else 1


if __name__ == "__main__":
    sim_paths.run_headless()
    sys.exit(main())
