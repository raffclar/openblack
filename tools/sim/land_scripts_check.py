#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Loads each land of the game folder and checks that its land script has no error.

The lands are the .txt files of Scripts and Scripts/Playgrounds that load a landscape, and the .map files of Online
Maps. The game loads one land at a time in the fast mode, draws nothing and stops after some turns. The check fails for
a land that logs a script error, that ends with an error code, or that does not get to the turn. The check skips a script
whose landscape file is not in the game folder, such as comp.txt and dance.txt of the game: no player can load it.

The report also gives the notes of each land, which do not fail the check: the commands that the game does not know and
the creature files that did not open.

    python tools/sim/land_scripts_check.py --out E:/runs/lands
    python tools/sim/land_scripts_check.py --lands "Playgrounds/ThreeGods.txt" "Online Maps/mpm_3p_1.map"
"""

import argparse
import glob
import os
import re
import subprocess
import sys
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import sim_paths  # noqa: E402

ERROR = re.compile(
    r"Error in the (?:map )?script\b.*|Map script line .* failed: .*|The map script .* loads no landscape.*"
)
NOTE = re.compile(r"skipping unknown command \w+|No creature made from the mind file .*")
LANDSCAPE = re.compile(rb'^\s*LOAD_LANDSCAPE\s*\(\s*"([^"]*)"', re.IGNORECASE | re.MULTILINE)


def has_file(root, relative):
    """Whether a file is in a folder, for a path with "\\" or "/" and in any letter case"""
    found = root
    for part in relative.replace("\\", "/").split("/"):
        if part in ("", "."):
            continue
        names = os.listdir(found) if os.path.isdir(found) else []
        match = next((name for name in names if name.lower() == part.lower()), None)
        if match is None:
            return False
        found = os.path.join(found, match)
    return True


def find_lands(game_path):
    """The lands of the game folder, each as the game's -s argument takes it, and the scripts with no landscape file"""
    scripts = os.path.join(game_path, "Scripts")
    lands = []
    skipped = []
    for folder in (scripts, os.path.join(scripts, "Playgrounds")):
        for path in sorted(glob.glob(os.path.join(glob.escape(folder), "*.txt"))):
            with open(path, "rb") as file:
                landscape = LANDSCAPE.search(file.read())
            if landscape is None:
                continue
            there = has_file(game_path, landscape.group(1).decode("latin-1"))
            (lands if there else skipped).append(os.path.relpath(path, scripts).replace(os.sep, "/"))
    maps = sorted(glob.glob(os.path.join(glob.escape(game_path), "Online Maps", "*.map")))
    return lands + ["Online Maps/" + os.path.basename(path) for path in maps], skipped


def read_log(text):
    """The script errors and the counted notes of a log"""
    errors = [match.group(0).strip() for match in ERROR.finditer(text)]
    notes = Counter(match.group(0).strip() for match in NOTE.finditer(text))
    return errors, notes


def check_land(options, land, folder):
    """Loads one land. Gives its faults and its notes."""
    os.makedirs(folder, exist_ok=True)
    log = os.path.join(folder, "game.log")
    record = os.path.join(folder, "record.jsonl")
    for old in (log, record):
        if os.path.exists(old):
            os.remove(old)
    command = [
        options.exe,
        "-g",
        options.game_path,
        "-s",
        land,
        "--skip-logos",
        "--skip-opening",
        "cow",
        "--seed",
        "1",
        "--sim-fast",
        "--sim-frame-ms",
        "20",
        "--sim-until-turn",
        str(options.turns),
        "--sim-record",
        record,
        "--sim-record-every",
        str(options.turns),
        "-n",
        "4000000000",
        "-l",
        log,
        "--background",
        "--no-draw",
        "--profile-folder",
        os.path.join(folder, "profile"),
    ]
    try:
        code = subprocess.run(
            command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=options.limit, check=False
        ).returncode
    except subprocess.TimeoutExpired:
        code = f"none after {options.limit} s"
    text = ""
    if os.path.exists(log):
        with open(log, encoding="utf-8", errors="replace") as file:
            text = file.read()
    faults, notes = read_log(text)
    if code != 0:
        faults.append(f"exit code {code}")
    if not text:
        faults.append("no log")
    if not os.path.exists(record) or os.path.getsize(record) == 0:
        faults.append("no record of a turn")
    return faults, notes


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--lands", nargs="+", help="only these lands, as the -s argument of the game takes them")
    parser.add_argument("--turns", type=int, default=20, help="the turn to stop at")
    parser.add_argument("--limit", type=int, default=300, help="the time limit of each land in seconds")
    parser.add_argument("--config", default="RelWithDebInfo")
    parser.add_argument("--exe")
    parser.add_argument("--game-path", default=sim_paths.DEFAULT_GAME_PATH)
    parser.add_argument("--out", default=os.path.join(sim_paths.DEFAULT_RUNS, "land-scripts"))
    options = parser.parse_args()
    sim_paths.run_headless()
    sim_paths.close_error_reports()
    options.exe = options.exe or sim_paths.program(sim_paths.default_bin(options.config), "openblack")

    lands, skipped = (options.lands, []) if options.lands else find_lands(options.game_path)
    for land in skipped:
        print(f"skip {land}: its landscape is not in the game folder")
    failed = 0
    for land in lands:
        faults, notes = check_land(options, land, os.path.join(options.out, re.sub(r"\W+", "_", land)))
        failed += bool(faults)
        print(f"{'FAIL' if faults else 'ok  '} {land}", flush=True)
        for fault in faults:
            print(f"       {fault}")
        for note, count in notes.items():
            print(f"       note: {note} ({count})")
    print(f"{len(lands) - failed} of {len(lands)} lands have no script error")
    return 0 if lands and failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
