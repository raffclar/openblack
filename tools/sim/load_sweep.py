#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Checks that a loaded world continues as the world that was saved, at many turns of one game.

The tool does this with the dedicated server:

    reference   One server plays the land and never loads. It writes the checksum parts of each turn (--record) and its
                world state at each turn of the sweep (--world-states).
    loads       Other servers load each kept world state and play --after turns after it (--load-worlds). Each load
                starts from the state of the reference, so a difference at one turn does not change the next loads.

The synced checksum of each turn after a load must be the checksum of the same turn of the reference. The report names
each load that parts, its first different turn, the parts that differ there, and the systems whose saved state did not
read.

    python tools/sim/load_sweep.py --bin <folder of openblack-server> --out /tmp/sweep \\
        --land Playgrounds/TwoGods.txt --first 7 --last 3000 --every 7 --jobs 3
    python tools/sim/load_sweep.py --bin <folder> --out /tmp/known --land Playgrounds/TwoGods.txt --network \\
        --reference <net_check out>/server

With --network, the server plays in its network role with no player, so the worlds are those of a game on the internet. A
world of a game for one player keeps when the creature's file was written last (CreatureFileSave). Each load changes it,
so give --ignore CreatureFileSave without --network.

With --reference, the tool does not play the reference: it takes record.jsonl and world-states from this folder, such as
the server folder of net_check.py --hash-parts --world-states. Add --network then too.

The result is sweep.json in the folder of --out. The exit code is 0 when no load parts, 1 when a load parts and 2 when a
world did not load, a turn is missing or a server stopped early.
"""

import argparse
import collections
import concurrent.futures
import json
import os
import re
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import sim_paths  # noqa: E402
import sim_report  # noqa: E402

LOADED = re.compile(r"The kept world state of turn (\d+) loaded: (true|false)")
# The public half of a key that signs no ticket
NO_PLAYER_KEY = "k4.public." + "A" * 43
NOT_READ = re.compile(r"The saved state of the system (\S+) does not read")


def synced_turns(record):
    """The synced part of each line of a run record, as (turn, synced) pairs in the order of the file"""
    with open(record, encoding="utf-8") as file:
        for line in file:
            if not line.strip():
                continue
            value = json.loads(line)
            synced = value.get("synced")
            if isinstance(synced, dict) and "turn" in value:
                yield int(value["turn"]), synced


def loads_of_log(log):
    """Each load of a server log: (turn, whether it loaded, the systems whose saved state did not read)"""
    loads = []
    unread = []
    with open(log, encoding="utf-8", errors="replace") as file:
        for line in file:
            if match := NOT_READ.search(line):
                unread.append(match[1])
            elif match := LOADED.search(line):
                loads.append((int(match[1]), match[2] == "true", unread))
                unread = []
    return loads


def different_parts(ours, theirs, ignored=()):
    """The names of the parts, and of the seed, the draws, the land and the music, that differ"""
    mine, other = ours.get("parts", {}), theirs.get("parts", {})
    names = sorted(
        name for name in mine.keys() | other.keys() if name not in ignored and mine.get(name) != other.get(name)
    )
    return names + [key for key in ("seed", "draws", "land", "script_music") if ours.get(key) != theirs.get(key)]


def compare(reference, loads, turns, after, ignored=()):
    """The result of each load. The turns are the synced turns of the loads run, in its order. A turn parts when its
    checksum is different and a part that is not ignored differs."""
    results = []
    # The first record of the run can be of its start, before the first load
    starts = iter(turns)
    waiting = next(starts, None)
    for world, loaded, unread in loads:
        result = {"turn": world, "loaded": loaded, "unread": unread, "compared": 0, "parted": None, "parts": []}
        results.append(result)
        if not loaded:
            continue
        while waiting is not None and waiting[0] != world + 1:
            waiting = next(starts, None)
        expected = world + 1
        while waiting is not None and waiting[0] == expected and expected <= world + after:
            turn, synced = waiting
            waiting = next(starts, None)
            expected += 1
            if turn not in reference:
                continue
            result["compared"] += 1
            if result["parted"] is not None or synced.get("checksum") == reference[turn].get("checksum"):
                continue
            parts = different_parts(synced, reference[turn], ignored)
            if parts or not ignored:
                result["parted"] = turn
                result["parts"] = parts
    return results


def summary_of(results, last, after):
    """The counts of the sweep. A load is complete when each turn after it that the reference has was compared."""
    parted = [result for result in results if result["parted"] is not None]
    incomplete = [
        result["turn"]
        for result in results
        if not result["loaded"] or result["compared"] < min(after, last - result["turn"])
    ]
    groups = collections.Counter(", ".join(result["parts"]) for result in parted)
    return {
        "loads": len(results),
        "parted": len(parted),
        "incomplete": incomplete,
        "unread": sum(1 for result in results if result["unread"]),
        "unread_and_parted": sum(1 for result in parted if result["unread"]),
        "parts": dict(groups.most_common()),
    }


def server_command(options, log, record):
    """The arguments that the reference and the loads have in common"""
    command = [os.path.join(options.bin, "openblack-server"), "-g", options.game_path, "-s", options.land]
    command += ["--seed", str(options.seed), "--fast", "-l", log, "--record", record]
    if options.all_computer_gods:
        command.append("--all-computer-gods")
    return command + sim_report.gods_need_no_temple_args(True, land=options.land) + options.server_args.split()


def run(command, folder):
    """Plays one server in its own folder, and gives its exit code"""
    environment = dict(os.environ, SENTRY_DSN="off")
    with open(os.path.join(folder, "out.txt"), "w", encoding="utf-8") as out:
        return subprocess.run(command, cwd=folder, stdout=out, stderr=out, env=environment, check=False).returncode


def empty_folder(*parts):
    folder = os.path.abspath(os.path.join(*parts))
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    return folder


def play_reference(options):
    folder = empty_folder(options.out, "reference")
    turns = ",".join(str(turn) for turn in range(options.first, options.last + 1, options.every))
    command = server_command(options, os.path.join(folder, "server.log"), os.path.join(folder, "record.jsonl"))
    command += ["-n", str(options.last + options.after)]
    if options.network:
        # The network role with no player: the room needs a file of ticket keys, but nobody joins
        keys = os.path.join(folder, "ticket-keys.json")
        with open(keys, "w", encoding="utf-8") as file:
            json.dump({"keys": [{"kid": "sweep", "use": "current", "public_key": NO_PLAYER_KEY}]}, file)
        command += ["--listen", "127.0.0.1:0", "--gods", "0", "--server-id", "sweep", "--ticket-keys", keys]
        command += ["--snapshot-every", "0"]
    command += ["--world-states", os.path.join(folder, "world-states"), "--world-state-turns", turns]
    return folder, run(command, folder)


def play_loads(options, job, files):
    folder = empty_folder(options.out, f"loads{job}")
    worlds = empty_folder(folder, "worlds")
    for file in files:
        os.symlink(file, os.path.join(worlds, os.path.basename(file)))
    log, record = os.path.join(folder, "server.log"), os.path.join(folder, "record.jsonl")
    command = server_command(options, log, record)
    command += ["--load-worlds", worlds, "--load-worlds-turns", str(options.after)]
    if options.network:
        command.append("--load-worlds-network")
    code = run(command, folder)
    return loads_of_log(log), list(synced_turns(record)), code


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--bin", required=True, help="the folder of openblack-server")
    parser.add_argument("--game-path", default=sim_paths.DEFAULT_GAME_PATH)
    parser.add_argument("--out", required=True)
    parser.add_argument("--land", default="Playgrounds/TwoGods.txt")
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--first", type=int, default=7, help="the turn of the first world state")
    parser.add_argument("--last", type=int, default=3000, help="the turn after which the sweep makes no world state")
    parser.add_argument("--every", type=int, default=7, help="the turns between two world states")
    parser.add_argument("--after", type=int, default=60, help="the turns that play after each load")
    parser.add_argument("--jobs", type=int, default=1, help="the servers that load at the same time")
    parser.add_argument("--all-computer-gods", action=argparse.BooleanOptionalAction, default=True)
    parser.add_argument("--reference", default=None, help="the folder of a reference that played before")
    parser.add_argument("--network", action="store_true", help="the game is a network game, with no player")
    parser.add_argument("--ignore", default="", help="parts (comma separated) that do not count, as CreatureFileSave")
    parser.add_argument("--server-args", default="", help="more arguments for each server")
    options = parser.parse_args(argv)
    options.bin = os.path.abspath(options.bin)
    os.makedirs(options.out, exist_ok=True)

    codes = []
    reference_folder = options.reference
    if reference_folder is None:
        reference_folder, code = play_reference(options)
        codes.append(code)
    reference = dict(synced_turns(os.path.join(reference_folder, "record.jsonl")))
    states = os.path.abspath(os.path.join(reference_folder, "world-states"))
    files = sorted(
        (os.path.join(states, name) for name in os.listdir(states) if name.endswith(".obsav")),
        key=lambda path: int(re.search(r"(\d+)\.obsav$", path)[1]),
    )
    if not files or not reference:
        print("The reference has no world states or no turns", file=sys.stderr)
        return 2

    ignored = {name for name in options.ignore.split(",") if name}
    jobs = max(1, min(options.jobs, len(files)))
    results = []
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        for loads, turns, code in pool.map(lambda job: play_loads(options, job, files[job::jobs]), range(jobs)):
            results += compare(reference, loads, turns, options.after, ignored)
            codes.append(code)
    results.sort(key=lambda result: result["turn"])
    summary = summary_of(results, max(reference), options.after)
    summary["missing_loads"] = len(files) - len(results)
    summary["exit_codes"] = codes
    with open(os.path.join(options.out, "sweep.json"), "w", encoding="utf-8") as file:
        json.dump({"summary": summary, "loads": results}, file, indent=1)
    for result in results:
        if result["parted"] is not None or not result["loaded"]:
            parts = ", ".join(result["parts"][:8])
            print(f"load {result['turn']} parts at {result['parted']}: {parts} unread {result['unread']}")
    print(json.dumps(summary, indent=1))
    if summary["incomplete"] or summary["missing_loads"] or any(codes):
        return 2
    return 1 if summary["parted"] else 0


if __name__ == "__main__":
    sys.exit(main())
