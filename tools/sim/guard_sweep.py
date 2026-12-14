#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""The guard sweep: the frame write guard over the testbed scenarios and the network lands, one game at a time.

The synced world must change only in the game turns. The game's frame write guard (--sim-frame-guard) writes a log line
the first time that a frame step changes a synced part. This tool runs the guard over each scenario and land, and tells
each change as one line: scenario, step, component, kind.

    python tools/sim/guard_sweep.py run --out OUT [--bin FOLDER] [--scenarios all|a,b|@file] [--lands all|land1,...]
                                        [--turns 80] [--land-turns 1000] [--fields] [--no-systems] [--draw-every 0] [--timeout 300]
    python tools/sim/guard_sweep.py summary OUT [--systems] [--json] [--items] [--fail]
    python tools/sim/guard_sweep.py --self-test

In a game alone the testbed runner makes and moves things in the debug window step. The guard does not tell the parts of
that step, but it tells each turn at which the step changed the synced world. The map files the runner's new things in the
next steps. The summary shows these map changes apart, as the known testbed runner class: they are not writes of the game.

In a game alone the temple is entered and left from the frame by the keys, the mouse, the multiplayer front end, the way
out and a key on a scroll (for example in the creature cave), as the original game does (deviation 81; the user's
answer TE-1). These writers change the saved state of the help text, the dialogue, the script and film owners and the
temple. The game names each of them as an allowed writer of its frame step, and logs their changes on lines of their own.
The summary shows these lines apart, as the known temple frame class. Any other change in the same step and part stays a
change. A network game has no allowed writers.

The kinds: rows (a frame step made or removed an entity), order (it added, removed or moved a row of a component, which
the value hash does not see), value (it changed the values of a component), field (with --fields: the field that
changed), draws (it drew a synced random number), system (it changed the saved state of a system; most of these hold
presentation state, so the summary shows them only with --systems).

A run can stop and go on again: a scenario with a finished record is not run again. Each game stops by itself at its
last turn or frame; a game that goes past the time limit is stopped by its own process id.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time
from collections import defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import sim_paths  # noqa: E402

GUARD_LINE = re.compile(
    r"Frame write guard: the frame step (\S+) changed the synced part (.+?) at turn (\d+)"
    r"(?: \(entity (\d+)\))?(?: \(values ([\d,]+)\))?\s*$"
)

# The network lands of the sweep: the arguments that choose each land. "land1" plays the first land as a game alone;
# the others play as a network game with computer gods only, as the AI soak does.
LANDS = {
    "land1": ["-s", "Land1.txt", "--skip-opening", "cow"],
    "land1_network": ["-s", "Land1.txt", "--skip-opening", "cow", "--sim-network-game", "--sim-gods-need-no-temple"],
    "twogods": [
        "-s",
        "Playgrounds/TwoGods.txt",
        "--skip-opening",
        "cow",
        "--sim-network-game",
        "--sim-all-computer-gods",
        "--sim-ai-seed",
        "1",
    ],
    "threegods": [
        "-s",
        "Playgrounds/ThreeGods.txt",
        "--skip-opening",
        "cow",
        "--sim-network-game",
        "--sim-all-computer-gods",
        "--sim-ai-seed",
        "1",
    ],
    "ring32": ["--gods-ring-map", "--sim-network-game", "--sim-all-computer-gods", "--sim-ai-seed", "1"],
}
ALLOWED_LINE = re.compile(
    r"Frame write guard: the allowed writer (.+?) changed the synced part (.+?) in the frame step "
    r"(\S+) at turn (\d+)\s*$"
)
TOOL_LINE = re.compile(r"Frame write guard: the tool step (\S+) changed the synced world at turn (\d+)\s*$")
# The parts that the map changes when it files a thing: after the testbed runner made or moved things, these changes are
# the runner's, not the game's
MAP_FILING = {"FixedOutline", "MapCellResident", "MapCellMover", "map"}
# A change of the map files the runner's things in the same turn or in the turn after it
RUNNER_TURNS = 1
LAND_PREFIX = "land:"
SCENARIO_ID = re.compile(r"^[a-z0-9_]+[.][a-z0-9_.]+$")
# The launch switches of the game: the game finds them anywhere on its command line after a "-" or a "/"
SWITCH_IN_PATH = re.compile(
    r"[-/\\](skirmish|newgame|multiplayer|land|convert|version|editor|noloadmusic|"
    r"preintrovideo|forceinetconn|noinetconn|settings:)",
    re.IGNORECASE,
)


def kind_of(part):
    """The kind and the component of a part that the guard names"""
    if part == "entities":
        return "rows", "-"
    if part == "synced random draws":
        return "draws", "-"
    if part.startswith("order of "):
        return "order", part[len("order of ") :]
    if part.startswith("system "):
        return "system", part[len("system ") :]
    if "." in part:
        return "field", part
    return "value", part


def parse_log(lines):
    """The guard's changes in the lines of a game log, in the order of the log"""
    changes = []
    for line in lines:
        match = GUARD_LINE.search(line)
        if not match:
            continue
        kind, component = kind_of(match.group(2))
        changes.append(
            {
                "step": match.group(1),
                "part": match.group(2),
                "kind": kind,
                "component": component,
                "turn": int(match.group(3)),
                "entity": int(match.group(4)) if match.group(4) else None,
                "values": match.group(5),
            }
        )
    return changes


def parse_allowed(lines):
    """The changes of the allowed writers of the game (the temple of a game alone) in the lines of a game log"""
    allowed = []
    for line in lines:
        match = ALLOWED_LINE.search(line)
        if match:
            kind, component = kind_of(match.group(2))
            allowed.append(
                {
                    "writer": match.group(1),
                    "part": match.group(2),
                    "kind": kind,
                    "component": component,
                    "step": match.group(3),
                    "turn": int(match.group(4)),
                }
            )
    return allowed


def parse_tool_turns(lines):
    """The turns at which a step of the tools, as the testbed runner in the debug windows, changed the synced world"""
    turns = []
    for line in lines:
        match = TOOL_LINE.search(line)
        if match:
            turns.append(int(match.group(2)))
    return turns


def from_runner(change, tool_turns):
    """Whether a change is the map that files the things of the testbed runner"""
    component = change["component"].split(".")[0]
    if change["kind"] not in ("value", "order", "field", "system") or component not in MAP_FILING:
        return False
    return any(0 <= change["turn"] - turn <= RUNNER_TURNS for turn in tool_turns)


def scenario_ids(game, argument):
    """The scenarios of the sweep: all of the game's scenarios, a list with commas, or the lines of a file (@file)"""
    if not argument:
        return []
    if argument == "all":
        output = subprocess.run(
            [game, "--list-scenarios"], capture_output=True, text=True, check=True, stdin=subprocess.DEVNULL
        ).stdout
        # The game writes its banner first; an id is a facet and a name with a dot between them
        return [line.strip() for line in output.splitlines() if SCENARIO_ID.match(line.strip())]
    if argument.startswith("@"):
        with open(argument[1:], encoding="utf-8") as file:
            return [line.strip() for line in file if line.strip() and not line.startswith("#")]
    return [item for item in argument.split(",") if item]


def land_names(argument):
    """The lands of the sweep: all of them or a list with commas"""
    if not argument:
        return []
    names = list(LANDS) if argument == "all" else [item for item in argument.split(",") if item]
    unknown = [name for name in names if name not in LANDS]
    if unknown:
        raise SystemExit(f"unknown lands {unknown}; the lands are {list(LANDS)}")
    return names


def game_command(game, game_path, item, log, options):
    """The command line of one game of the sweep"""
    turns = options.land_turns if item.startswith(LAND_PREFIX) else options.turns
    frames = turns * max(1, 100 // max(1, options.frame_ms)) * 4 + 400
    command = [
        game,
        "-g",
        game_path,
        "--skip-logos",
        "--seed",
        "1",
        "--background",
        "-l",
        log,
        "-n",
        str(frames),
        "--sim-fast",
        "--sim-frame-ms",
        str(options.frame_ms),
        "--sim-draw-every",
        str(options.draw_every),
        "--sim-until-turn",
        str(turns),
        "--sim-frame-guard-fields" if options.fields else "--sim-frame-guard",
    ]
    if options.systems:
        command.append("--sim-frame-guard-systems")
    if item.startswith(LAND_PREFIX):
        command += LANDS[item[len(LAND_PREFIX) :]]
    else:
        command += ["--scenario", item, "--scenario-hide-window"]
        if options.network_game:
            command.append("--sim-network-game")
    return command


def folder_name(item):
    return item.replace(":", "_").replace("/", "_")


def run(options):
    game = sim_paths.program(options.bin or sim_paths.default_bin(options.config), "openblack")
    if not os.path.exists(game):
        print(f"no game at {game}")
        return 1
    for path in (game, options.game_path):
        if SWITCH_IN_PATH.search(os.path.abspath(path)):
            print(f"the path {path} has a launch switch of the game in it; choose another folder")
            return 1
    items = [LAND_PREFIX + name for name in land_names(options.lands)] + scenario_ids(game, options.scenarios)
    if options.limit:
        items = items[: options.limit]
    os.makedirs(options.out, exist_ok=True)
    with open(os.path.join(options.out, "sweep.json"), "w", encoding="utf-8") as file:
        json.dump(
            {
                "game": game,
                "turns": options.turns,
                "land_turns": options.land_turns,
                "frame_ms": options.frame_ms,
                "fields": options.fields,
                "systems": options.systems,
                "draw_every": options.draw_every,
                "items": len(items),
            },
            file,
        )
    environment = dict(os.environ)
    if "ALSOFT_CONF" not in environment:
        # No sound on the speakers: the null driver of OpenAL Soft
        silent = os.path.join(os.path.abspath(options.out), "alsoft-silent.ini")
        with open(silent, "w", encoding="utf-8") as file:
            file.write("[general]\ndrivers=null\n")
        environment["ALSOFT_CONF"] = silent
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    records = os.path.join(options.out, "records.jsonl")
    for index, item in enumerate(items):
        folder = os.path.join(options.out, folder_name(item))
        done = os.path.join(folder, "done.json")
        if os.path.exists(done):
            continue
        os.makedirs(folder, exist_ok=True)
        log = os.path.join(folder, "game.log")
        if os.path.exists(log):
            os.remove(log)
        started = time.monotonic()
        # The log path is relative to the game's folder: a folder such as multiplayer.page would put a launch switch
        # of the game after a "/" on its command line
        process = subprocess.Popen(
            game_command(game, options.game_path, item, "game.log", options),
            cwd=folder,
            env=environment,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            creationflags=flags,
        )
        with open(os.path.join(options.out, "pid.txt"), "w", encoding="utf-8") as file:
            file.write(str(process.pid))
        timed_out = False
        try:
            code = process.wait(timeout=options.timeout)
        except subprocess.TimeoutExpired:
            timed_out = True
            # Stop only this game, by its own process
            process.kill()
            code = process.wait()
        changes = []
        tool_turns = []
        allowed = []
        if os.path.exists(log):
            with open(log, encoding="utf-8", errors="replace") as file:
                lines = file.readlines()
            changes = parse_log(lines)
            tool_turns = parse_tool_turns(lines)
            allowed = parse_allowed(lines)
        record = {
            "item": item,
            "code": code,
            "timeout": timed_out,
            "seconds": round(time.monotonic() - started, 1),
            "changes": changes,
            "toolTurns": tool_turns,
            "allowed": allowed,
        }
        with open(done, "w", encoding="utf-8") as file:
            json.dump(record, file)
        with open(records, "a", encoding="utf-8") as file:
            file.write(json.dumps(record) + "\n")
        found = sum(1 for change in changes if change["kind"] != "system")
        print(
            f"[{index + 1}/{len(items)}] {item} exit {code}{' timeout' if timed_out else ''} {record['seconds']} s,"
            f" {found} changes",
            flush=True,
        )
        # The profile folder of each game is not needed
        shutil.rmtree(os.path.join(folder, "Profiles"), ignore_errors=True)
    return 0


def read_records(out):
    """The last record of each item of a sweep folder"""
    records = {}
    path = os.path.join(out, "records.jsonl")
    if os.path.exists(path):
        with open(path, encoding="utf-8") as file:
            for line in file:
                if line.strip():
                    record = json.loads(line)
                    records[record["item"]] = record
    return list(records.values())


def summarise(records, systems=False, runner=None, temple=None):
    """The lines of the summary: one for each scenario, step, component and kind, the first turn and the fields; the
    bad exits; and the count of the scenarios of each step, component and kind. The changes of the known testbed
    runner class go into the list runner, when it is given, and not into the lines. The changes of the allowed writers of
    the game (the known temple frame class) go into the list temple, when it is given. The game logs them apart, so they
    are never in the lines."""
    lines = []
    totals = defaultdict(list)
    bad = []
    for record in sorted(records, key=lambda r: r["item"]):
        if record["timeout"] or record["code"] != 0:
            bad.append(f"{record['item']} exit {record['code']}{' timeout' if record['timeout'] else ''}")
        grouped = {}
        tool_turns = record.get("toolTurns", [])
        runner_keys = set()
        if temple is not None:
            for change in record.get("allowed", []):
                if change["kind"] != "system" or systems:
                    temple.append(
                        f"{record['item']}  {change['step']}  {change['component']}  {change['kind']}"
                        f"  turn {change['turn']}  by {change['writer']}"
                    )
        for change in record["changes"]:
            if change["kind"] == "system" and not systems:
                continue
            if from_runner(change, tool_turns):
                component = change["component"].split(".")[0]
                key = (change["step"], component, change["kind"])
                if runner is not None and key not in runner_keys:
                    runner_keys.add(key)
                    runner.append(f"{record['item']}  {key[0]}  {key[1]}  {key[2]}  turn {change['turn']}")
                continue
            component = change["component"].split(".")[0] if change["kind"] == "field" else change["component"]
            key = (change["step"], component, change["kind"])
            entry = grouped.setdefault(key, {"turn": change["turn"], "entity": change["entity"], "fields": []})
            if change["kind"] == "field":
                entry["fields"].append(change["part"].split(".", 1)[1])
            elif change["values"]:
                entry["fields"].append("values " + change["values"])
        for (step, component, kind), entry in sorted(grouped.items()):
            detail = f" ({', '.join(entry['fields'])})" if entry["fields"] else ""
            where = f" entity {entry['entity']}" if entry["entity"] is not None else ""
            lines.append(f"{record['item']}  {step}  {component}  {kind}  turn {entry['turn']}{where}{detail}")
            totals[(step, component, kind)].append(record["item"])
    count = [
        f"{len(items):4}  {step}  {component}  {kind}  e.g. {', '.join(items[:3])}"
        for (step, component, kind), items in sorted(totals.items())
    ]
    return lines, bad, count


def summary(options):
    records = read_records(options.out)
    runner = []
    temple = []
    lines, bad, count = summarise(records, options.systems, runner, temple)
    if options.items:
        # The scenarios and lands with a change, one on each line, for a second sweep with --scenarios @file
        for item in sorted({line.split("  ", 1)[0] for line in lines}):
            print(item)
        return 0
    if options.json:
        print(json.dumps({"items": len(records), "changes": lines, "runner": runner, "temple": temple, "bad": bad}))
    else:
        runner_items = {line.split("  ", 1)[0] for line in runner}
        print(
            f"{len(records)} scenarios and lands; {len(lines)} changes"
            f"{'' if options.systems else ' (system parts left out)'}; {len(bad)} bad exits;"
            f" {len(runner_items)} scenarios with changes of the known testbed runner class"
        )
        for line in lines:
            print(line)
        if bad:
            print("bad exits:")
            for line in bad:
                print("  " + line)
        if count:
            print("by step, component and kind:")
            for line in count:
                print(line)
        if runner:
            print(
                "known testbed runner class (the runner made or moved things in the debug window step; the map files"
                " them in the next steps; not a write of the game):"
            )
            for line in runner:
                print("  " + line)
        if temple:
            print(
                "known temple frame class (the allowed writers of a game alone: the temple entry and exit, the"
                " multiplayer front end and a scroll key write from the frame, as the original game does; deviation 81):"
            )
            for line in temple:
                print("  " + line)
    return 1 if options.fail and (lines or bad) else 0


def self_test():
    log = [
        "[game] [warning] Frame write guard: the frame step Hand changed the synced part Transform at turn 12 (entity 7)",
        "[game] [warning] Frame write guard: the frame step Hand changed the synced part Transform.position at turn 12"
        " (entity 7)",
        "[game] [warning] Frame write guard: the frame step Entities changed the synced part order of Mesh at turn 3",
        "[game] [warning] Frame write guard: the frame step FrameEffects changed the synced part system snow at turn 1"
        " (values 0,2)",
        "[game] [warning] Frame write guard: the frame step Video changed the synced part entities at turn 5",
        "[game] [info] something else",
    ]
    changes = parse_log(log)
    assert [c["kind"] for c in changes] == ["value", "field", "order", "system", "rows"], changes
    assert changes[0]["entity"] == 7 and changes[2]["component"] == "Mesh" and changes[3]["values"] == "0,2"
    record = {"item": "a.b", "code": 0, "timeout": False, "seconds": 1.0, "changes": changes}
    lines, bad, count = summarise([record, {"item": "c.d", "code": 1, "timeout": True, "seconds": 9, "changes": []}])
    assert "a.b  Hand  Transform  field  turn 12 entity 7 (position)" in lines, lines
    assert "a.b  Entities  Mesh  order  turn 3" in lines, lines
    assert not any("snow" in line for line in lines) and bad == ["c.d exit 1 timeout"], (lines, bad)
    lines, _, _ = summarise([record], systems=True)
    assert "a.b  FrameEffects  snow  system  turn 1 (values 0,2)" in lines, lines
    assert kind_of("synced random draws") == ("draws", "-")
    # The map files the things that the testbed runner made at turn 5, in that turn and the turn after it
    tool_log = [
        "[game] [info] Frame write guard: the tool step DebugGui changed the synced world at turn 5",
        "[game] [warning] Frame write guard: the frame step Entities changed the synced part MapCellResident at turn 6",
        "[game] [warning] Frame write guard: the frame step Entities changed the synced part order of FixedOutline at turn 5",
        "[game] [warning] Frame write guard: the frame step Entities changed the synced part MapCellResident.cells at turn 5",
        "[game] [warning] Frame write guard: the frame step Entities changed the synced part Transform at turn 5",
        "[game] [warning] Frame write guard: the frame step Hand changed the synced part MapCellMover at turn 9",
    ]
    assert parse_tool_turns(tool_log) == [5]
    tool_record = {
        "item": "e.f",
        "code": 0,
        "timeout": False,
        "seconds": 1.0,
        "changes": parse_log(tool_log),
        "toolTurns": parse_tool_turns(tool_log),
    }
    runner = []
    lines, _, _ = summarise([tool_record], runner=runner)
    assert lines == ["e.f  Entities  Transform  value  turn 5", "e.f  Hand  MapCellMover  value  turn 9"], lines
    assert runner == [
        "e.f  Entities  MapCellResident  value  turn 6",
        "e.f  Entities  FixedOutline  order  turn 5",
        "e.f  Entities  MapCellResident  field  turn 5",
    ], runner
    # The temple of a game alone writes its systems from the frame, as the original game does. The game names these
    # writers. Any other write stays a change, also a write of the same system in the same step.
    temple_log = [
        "[game] [info] Frame write guard: the allowed writer temple exit changed the synced part system helpText in the"
        " frame step Temple at turn 21",
        "[game] [info] Frame write guard: the allowed writer multiplayer front end changed the synced part system temple"
        " in the frame step Interface at turn 15",
        "[game] [warning] Frame write guard: the frame step Hand changed the synced part system helpText at turn 4",
        "[game] [warning] Frame write guard: the frame step Temple changed the synced part Transform at turn 21",
        "[game] [warning] Frame write guard: the frame step Camera changed the synced part system dialogueControl at"
        " turn 10 (values 0)",
    ]
    temple_changes = parse_log(temple_log)
    temple_allowed = parse_allowed(temple_log)
    assert [c["writer"] for c in temple_allowed] == ["temple exit", "multiplayer front end"], temple_allowed
    assert not any(c["component"] == "temple" and c["step"] == "Interface" for c in temple_changes), temple_changes
    temple = []
    lines, _, _ = summarise(
        [
            {
                "item": "temple.visit_again",
                "code": 0,
                "timeout": False,
                "seconds": 1.0,
                "changes": temple_changes,
                "allowed": temple_allowed,
            }
        ],
        systems=True,
        temple=temple,
    )
    assert temple == [
        "temple.visit_again  Temple  helpText  system  turn 21  by temple exit",
        "temple.visit_again  Interface  temple  system  turn 15  by multiplayer front end",
    ], temple
    assert lines == [
        "temple.visit_again  Camera  dialogueControl  system  turn 10 (values 0)",
        "temple.visit_again  Hand  helpText  system  turn 4",
        "temple.visit_again  Temple  Transform  value  turn 21",
    ], lines
    temple = []
    lines, _, _ = summarise(
        [
            {
                "item": "temple.visit_again",
                "code": 0,
                "timeout": False,
                "seconds": 1.0,
                "changes": temple_changes,
                "allowed": temple_allowed,
            }
        ],
        temple=temple,
    )
    assert temple == [] and len(lines) == 1, (temple, lines)
    assert SWITCH_IN_PATH.search("/x/multiplayer.page") and SWITCH_IN_PATH.search("E:\\b\\-Land2")
    assert not SWITCH_IN_PATH.search("E:/openblack/builds/mp-guard-sweep-2/bin/openblack")
    print("self-test passed")
    return 0


def main():
    if "--self-test" in sys.argv[1:]:
        return self_test()
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    sweep = commands.add_parser("run", help="run the guard over the scenarios and lands")
    sweep.add_argument("--out", required=True)
    sweep.add_argument("--bin", help="the folder of the game; the build of this tree by default")
    sweep.add_argument("--config", default="RelWithDebInfo")
    sweep.add_argument("--game-path", default=sim_paths.DEFAULT_GAME_PATH)
    sweep.add_argument("--scenarios", default="all", help="all, a list with commas, @file, or empty for none")
    sweep.add_argument("--lands", default="all", help="all, a list with commas of " + ",".join(LANDS) + ", or empty")
    sweep.add_argument("--turns", type=int, default=80)
    sweep.add_argument("--land-turns", type=int, default=1000, help="the turns of each land")
    sweep.add_argument("--frame-ms", type=int, default=50)
    sweep.add_argument("--draw-every", type=int, default=0)
    sweep.add_argument("--fields", action="store_true", help="also tell the fields that changed (slower)")
    sweep.add_argument(
        "--no-systems", dest="systems", action="store_false", help="do not look at the saved state of the systems"
    )
    sweep.add_argument("--network-game", action="store_true", help="play the scenarios as a network game")
    sweep.add_argument("--timeout", type=int, default=300, help="the most seconds of one game")
    sweep.add_argument("--limit", type=int, default=0)
    report = commands.add_parser("summary", help="tell the changes of a sweep folder")
    report.add_argument("out")
    report.add_argument("--systems", action="store_true", help="also tell the changes of the systems' saved state")
    report.add_argument("--json", action="store_true")
    report.add_argument("--items", action="store_true", help="write only the scenarios that have a change")
    report.add_argument("--fail", action="store_true", help="exit 1 when a change or a bad exit is found")
    options = parser.parse_args()
    return run(options) if options.command == "run" else summary(options)


if __name__ == "__main__":
    sim_paths.run_headless()
    sys.exit(main())
