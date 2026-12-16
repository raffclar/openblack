#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Plays the games of a memory check with a sanitizer build of openblack and gives the reports of the sanitizers.

Configure the build with -DOPENBLACK_SANITIZE=address,undefined, in a build folder of its own. Each case is one game:
a story land or a map with computer gods that saves and loads on its way, the rooms of the temple, a change of land, or
one testbed scenario. Each game ends by itself, so that the check includes a clean exit. The sanitizers write their
reports to <out>/<case>/san.<pid> and <out>/<case>/san.errors.

    python tools/sim/sanitizer_games.py --exe <folder>/openblack --out <folder> land1 twogods temple change
    python tools/sim/sanitizer_games.py --exe <folder>/openblack --out <folder> --turns 1500 villagers.football_match
"""

import argparse
import glob
import json
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import sim_paths  # noqa: E402
import sim_run  # noqa: E402

# A sanitizer build is slow: a load of a land can take minutes
CALL_TIMEOUT = 900.0
START_TIMEOUT = 1800.0
# The cases that play a land: the land, the turns and the extra arguments of the game
LANDS = {
    **{f"land{n}": (f"Land{n}.txt", 3000, []) for n in range(1, 6)},
    "twogods": ("Playgrounds/TwoGods.txt", 6000, ["--sim-all-computer-gods", "--sim-ai-seed", "1"]),
    "threegods": ("Playgrounds/ThreeGods.txt", 6000, ["--sim-all-computer-gods", "--sim-ai-seed", "1"]),
}
# The rooms of the temple: the main room first, which opens the others
TEMPLE_ROOMS = (3, 0, 1, 2, 5, 6)


def step_to(game, until):
    """Steps the game to a turn, at most 100 turns in one step"""
    turn = game.call("game.state").get("turn", 0)
    while turn < until:
        # A script or a scenario can change the land in a step
        game.wait_ready(START_TIMEOUT)
        try:
            game.step_turns(min(100, until - turn))
        except RuntimeError as error:
            if "is loading" not in str(error):
                raise
        turn = game.call("game.state").get("turn", turn)
    return turn


def save_and_load(game):
    if not game.call("saves.save", {"slot": 1, "name": "check"}).get("saved"):
        raise RuntimeError("the save did not happen")
    game.call("saves.load", {"slot": 1})
    game.wait_ready(START_TIMEOUT)


def play_land(game, turns):
    step_to(game, turns // 2)
    save_and_load(game)
    return step_to(game, turns)


def play_temple(game, turns):
    step_to(game, 50)
    for room in TEMPLE_ROOMS:
        sim_run.enter_temple(game, room)
        game.step_frames(100)
    save_and_load(game)
    sim_run.enter_temple(game, sim_run.MAIN_ROOM)
    sim_run.leave_temple(game)
    return step_to(game, turns)


def play_change(game, turns):
    step_to(game, 200)
    # The story's own change of land, then fresh loads, also of a map with computer gods
    for land, how in (("Land2", "story"), ("Land3", "fresh"), ("Two Gods", "fresh"), ("Land1", "fresh")):
        game.call("level.load", {"name": land, "how": how})
        game.wait_ready(START_TIMEOUT)
        step_to(game, game.call("game.state").get("turn", 0) + turns // 4)
    return game.call("game.state").get("turn", 0)


def play_scenario(game, turns):
    # A scenario can pause the game by itself, and a step continues it
    turn = step_to(game, turns)
    print(json.dumps({"checks": game.call("game.scenario_checks")}), file=sys.stderr, flush=True)
    return turn


def arguments_of(case, options, folder):
    args = ["-g", options.game_path, "--skip-logos", "--seed", "1", "--inspect-port", "0", "--inspect-lock-input"]
    args += ["-l", os.path.join(folder, "game.log"), "-n", "4000000000", "--background", "--sim-frame-ms", "20"]
    args += ["--sim-fast", "--sim-draw-every", str(options.draw_every), "--sim-start-paused"]
    args += ["--profile-folder", os.path.join(folder, "profile")]
    turns, play = options.turns, play_scenario
    if case in LANDS:
        land, default_turns, extra = LANDS[case]
        turns, play = turns or default_turns, play_land
        args += ["-s", land, "--skip-opening", "cow", *extra]
    elif case in ("temple", "change"):
        turns, play = turns or 600, play_temple if case == "temple" else play_change
        args += ["-s", "Land1.txt", "--skip-opening", "cow"]
    else:
        turns = turns or 1500
        args += ["--scenario", case, "--scenario-hide-window"]
    return args, turns, play


def run_case(case, options):
    folder = os.path.join(options.out, case)
    os.makedirs(os.path.join(folder, "profile"), exist_ok=True)
    for old in glob.glob(os.path.join(folder, "san.*")):
        os.remove(old)
    log = os.path.join(folder, "san")
    # The sanitizer keeps its own signal handlers, because the crash handler of the game takes them over
    signals = "handle_segv=2:handle_abort=2:handle_sigbus=2:handle_sigfpe=2"
    os.environ["ASAN_OPTIONS"] = f"halt_on_error=0:detect_leaks={int(options.leaks)}:log_path={log}:{signals}"
    os.environ["UBSAN_OPTIONS"] = f"print_stacktrace=1:halt_on_error=0:log_path={log}"
    if options.suppressions:
        os.environ["UBSAN_OPTIONS"] += f":suppressions={os.path.join(options.suppressions, 'ubsan.txt')}"
        os.environ["LSAN_OPTIONS"] = f"suppressions={os.path.join(options.suppressions, 'lsan.txt')}"
    args, turns, play = arguments_of(case, options, folder)
    result = {"case": case, "wanted": turns, "turn": None, "exit_code": None, "error": None}
    began = time.monotonic()
    # The sanitizer of undefined behaviour writes to the error output, also with a log path
    with open(os.path.join(folder, "san.errors"), "wb") as errors:
        game = sim_run.Game(options.exe, args, folder, errors)
    try:
        game.connect(START_TIMEOUT)
        game.connection.timeout = CALL_TIMEOUT
        game.wait_ready(START_TIMEOUT)
        result["turn"] = play(game, turns)
        # The window closes as the player closes it, so that the game takes down all that it made. A game that the
        # inspector holds does not read the request, so the game runs on first.
        game.call("game.resume")
        game.process.terminate()
        result["exit_code"] = game.process.wait(timeout=CALL_TIMEOUT)
    except Exception as error:  # noqa: BLE001 - each fault of one game goes into its result, and the next game starts
        result["error"] = f"{type(error).__name__}: {error}"
        result["exit_code"] = game.process.poll()
    finally:
        game.stop()
    result["seconds"] = round(time.monotonic() - began)
    result["reports"] = reports_of(folder)
    with open(os.path.join(folder, "result.json"), "w", encoding="utf-8") as file:
        json.dump(result, file, indent=1)
    return result


def reports_of(folder):
    """The different reports of one game: the line that names the fault, and how many times it came"""
    found = {}
    for path in sorted(glob.glob(os.path.join(folder, "san.*"))):
        with open(path, encoding="utf-8", errors="replace") as file:
            for line in file:
                if "runtime error:" in line or "ERROR: AddressSanitizer" in line or "SUMMARY:" in line:
                    key = re.sub(r"0x[0-9a-f]+|==\d+==", "", line.strip())
                    found[key] = found.get(key, 0) + 1
    return found


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("cases", nargs="+", help=f"{', '.join(LANDS)}, temple, change, or the id of a scenario")
    parser.add_argument("--exe", required=True, help="the openblack program of the sanitizer build")
    parser.add_argument("--out", required=True)
    parser.add_argument("--turns", type=int, help="the turns of each game, in place of the turns of its case")
    parser.add_argument("--draw-every", type=int, default=25, help="draw one frame in this many")
    parser.add_argument("--leaks", action="store_true", help="also look for memory that nothing releases")
    parser.add_argument("--suppressions", help="a folder with ubsan.txt and lsan.txt")
    parser.add_argument("--game-path", default=sim_run.DEFAULT_GAME_PATH)
    options = parser.parse_args(argv)
    options.out = os.path.abspath(options.out)
    sim_paths.run_headless()
    sim_paths.close_error_reports()
    bad = 0
    for case in options.cases:
        result = run_case(case, options)
        print(json.dumps(result), flush=True)
        bad += bool(result["reports"]) or result["error"] is not None
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
