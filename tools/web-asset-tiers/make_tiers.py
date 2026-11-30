#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Makes the tiers of the game files of the web page (web/page/asset-tiers.json) from the traces of the game.

The web page records a trace with the page parameter recordAssetTrace (web/page/launcher-asset-trace.js). A trace
gives the first read of each block of each game file, with the phase of the game: boot, pre-intro, startup, land-load
or land-soon. The page gets the files of the phases before land-soon before the game starts, and the other files
later.

Usage:
  make_tiers.py --out <asset-tiers.json> --start <trace.json> ... [--later <trace.json> ...]
  make_tiers.py --check <asset-tiers.json>

A start trace goes from the start of the game to the first land. Each file of a start trace gets the first phase in
which a start trace reads it. A later trace is the trace of another land or a network map: its files that no start
trace reads get the phase "later", and the tiers file lists them under the name of the scenario of the trace. The page
gets them when the game goes to that land or map. A file that no trace reads has the phase "background": it is not in
the tiers file.

Only a music bank and the mesh pack get the phase of each block. The music reads one part of a bank while it plays. The
web game reads the index of the mesh pack (Data/AllMeshes.g3d) at the start, and each picture of the pack when it first
draws it: it draws a stand-in until the picture arrives. Thus the blocks of the first run of reads of the mesh pack (the
blocks of the index, one after the other) keep their phase, and the other blocks of the pack that a start trace reads
get the phase land-soon. The page gets each other file whole in its first phase, so that no sample of the dialogue or
of the sound effects waits for the site when it first plays. A music bank that the game starts with a film comes before
the film in its phase, because the film plays while its blocks arrive, but the music must be there at the first frame.

The web game streams the raw textures of Data/Textures that are larger than 4096 bytes: it draws a stand-in until each
texture arrives (src/Resources/StreamedArt.h). A streamed texture that a start trace reads gets the phase land-soon, so
that the page gets it after the start. The textures with an alpha that only the draw uses (the leash, the marks of the
vortices, the flow over the hand, and the sheets of the gestures and of the dots) also stream. The game loads some raw
textures directly and waits for them, so these keep the phase of their first read (DIRECT_TEXTURES).

--check makes the tiers again from the traces that the tiers file names, and fails when the file is not the same.

The service (bwgame-service) keeps a copy of the tiers file (scripts/asset_tiers.json). Its install puts the small
files of each phase in the same packs, in the order of the game. After a change of the tiers file, run
scripts/sync_asset_tiers.py --page <this file> in the service. It copies the file and raises the install format of the
service, so that the next install makes the packs again.
"""

import argparse
import json
import math
import pathlib
import re
import sys

PHASES = ["boot", "pre-intro", "startup", "land-load", "land-soon", "later", "background"]
# The phases that a trace records, and the phases that come before the start of the game
TRACE_PHASES = 5
START_PHASES = PHASES.index("land-soon")
SOON_PHASE = PHASES.index("land-soon")
LATER_PHASE = PHASES.index("later")
TRACE_FORMAT = 1
TIERS_FORMAT = 1
# The music banks: files that get the phase of each block (the rule of the page, k_AssetHeaderRules)
MUSIC_BANK = re.compile(r"^audio/music/.*\.sad$")
# The mesh pack: the web game reads its index at the start and its pictures later (index_run)
MESH_PACK = re.compile(r"^data/allmeshes\.g3d$")
# The films (the rule of the page, k_AssetFilmRules)
FILM = re.compile(r"\.bik$")
# The time in milliseconds after the first read of a film in which the first read of a music bank shows that the game
# starts the music with the film. The game reads the bank after it opens the film, before the first frame.
FILM_MUSIC_MS = 1000
# The rank of a key: a music bank of a film comes before the film at the same time
FILM_MUSIC_RANK = 0
READ_RANK = 1
# The raw textures that the web game streams (the rule of the game, streamed_art::Streams): the textures of the folder
# Data/Textures that are larger than this number of bytes
STREAMED_TEXTURE = re.compile(r"^data/textures/([^/]+)\.raw$")
STREAMED_TEXTURE_MIN_BYTES = 64 * 64
# The raw textures of Data/Textures that the game loads directly, not through the streamed load, and the texture that
# the game never loads. The game waits for a direct load, so these textures stay in the phase of their first read.
DIRECT_TEXTURES = frozenset({
    # The front end and the loading screens show these at the first frames: the buttons, the backdrop, the glows and
    # arrows, the mice of the tooltips and the dots of the logo
    "atmos", "atmosa", "front_end_buttons", "front_end_buttonsa", "gatheringtext", "gatheringtexta", "mousehelp",
    "mousehelpa", "pin", "pina",
    # The sea shows at the first frame of each land
    "sky", "skya",
    # The game reads the texels of these: it makes the symbols of the players, the scrolls and the pictures of the
    # temple from them
    "originalchoosesymbol", "originalchoosesymbola", "playerssymbols", "playerssymbolsa", "challengescroll",
    "picturetexture", "picturetexturea",
    # The texture that the game never loads
    "s_iceenvmapgrey",
})


class TraceError(Exception):
    """A trace file that is not correct"""


def is_count(value):
    return isinstance(value, int) and not isinstance(value, bool) and value >= 0


def read_trace(path):
    """The trace in the file at the path, after a check of its fields"""
    try:
        trace = json.loads(pathlib.Path(path).read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        raise TraceError(f"{path}: {error}") from error
    if not isinstance(trace, dict) or trace.get("format") != TRACE_FORMAT:
        raise TraceError(f"{path}: the trace does not have the format {TRACE_FORMAT}")
    if trace.get("phases") != PHASES[:TRACE_PHASES]:
        raise TraceError(f"{path}: the trace has other phases: {trace.get('phases')}")
    if not is_count(trace.get("block_size")) or trace["block_size"] == 0:
        raise TraceError(f"{path}: the trace has no correct block size")
    if not isinstance(trace.get("scenario"), str) or not trace["scenario"]:
        raise TraceError(f"{path}: the trace has no scenario")
    reads = trace.get("reads")
    if not isinstance(reads, list):
        raise TraceError(f"{path}: the trace has no reads")
    for read in reads:
        if not (isinstance(read, dict) and isinstance(read.get("path"), str) and read["path"]
                and is_count(read.get("size")) and is_count(read.get("block"))
                and is_count(read.get("phase")) and read["phase"] < TRACE_PHASES
                and isinstance(read.get("t"), (int, float))):
            raise TraceError(f"{path}: the trace has a read that is not correct: {read}")
    return trace


def streams_late(lower, size):
    """Whether the web game draws a stand-in for the file until it arrives, so that the page can get it after the start.
    lower is the path of the file in lower case, and size its number of bytes."""
    match = STREAMED_TEXTURE.match(lower)
    return bool(match) and size > STREAMED_TEXTURE_MIN_BYTES and match.group(1) not in DIRECT_TEXTURES


def block_runs(blocks):
    """The blocks of a file as [phase, first block, number of blocks], for each run of blocks with the same phase"""
    runs = []
    for block in sorted(blocks):
        phase = blocks[block]
        if runs and runs[-1][0] == phase and runs[-1][1] + runs[-1][2] == block:
            runs[-1][2] += 1
        else:
            runs.append([phase, block, 1])
    return runs


def index_run(times):
    """The blocks of the first run of reads of a file. times gives the time of the first read of each block. The run
    starts at the block that the game reads first, and takes each next block in the order of the first reads while it
    is the block after the last block of the run."""
    run = []
    for block in sorted(times, key=lambda block: (times[block], block)):
        if run and block != run[-1] + 1:
            break
        run.append(block)
    return set(run)


def film_music_times(reads):
    """For each music bank that the game starts with a film, the phase and the time of the first read of the film. The
    music bank and the film have their first reads in the same phase, and the bank comes at most FILM_MUSIC_MS after the
    film."""
    first = {}
    for read in sorted(reads, key=lambda read: read["t"]):
        first.setdefault(read["path"].lower(), read)
    films = [read for lower, read in first.items() if FILM.search(lower)]
    times = {}
    for lower, read in first.items():
        if not MUSIC_BANK.match(lower):
            continue
        for film in films:
            if film["phase"] == read["phase"] and 0 <= read["t"] - film["t"] <= FILM_MUSIC_MS:
                times[lower] = min(times.get(lower, (film["phase"], film["t"])), (film["phase"], film["t"]))
    return times


def make_tiers(start, later, block_size, made_from):
    """The tiers as an object for the JSON file. start and later are lists of traces, in the order of the arguments."""
    files = {}
    for number, trace in enumerate(start):
        film_music = film_music_times(trace["reads"])
        for read in trace["reads"]:
            lower = read["path"].lower()
            phase = read["phase"]
            # A streamed texture comes after the start, in the order of its first read
            if phase < START_PHASES and streams_late(lower, read["size"]):
                phase = SOON_PHASE
            key = (phase, number, read["t"], READ_RANK)
            # The music bank of a film comes just before the film
            if lower in film_music and film_music[lower][0] == read["phase"]:
                key = (read["phase"], number, film_music[lower][1], FILM_MUSIC_RANK)
            entry = files.setdefault(lower, {"key": key, "size": read["size"], "blocks": {}})
            entry["key"] = min(entry["key"], key)
            blocks = entry["blocks"]
            blocks[read["block"]] = min(blocks.get(read["block"], phase), phase)
            times = entry.setdefault("times", {})
            times[read["block"]] = min(times.get(read["block"], (number, read["t"])), (number, read["t"]))
    # The pictures of the mesh pack come after the start: only the blocks of its index keep their phase
    for lower, entry in files.items():
        if MESH_PACK.match(lower) and entry.get("times"):
            run = index_run(entry["times"])
            for block, phase in entry["blocks"].items():
                if block not in run and phase < START_PHASES:
                    entry["blocks"][block] = SOON_PHASE
    lands = {}
    for number, trace in enumerate(later):
        paths = lands.setdefault(trace["scenario"].lower(), [])
        for read in sorted(trace["reads"], key=lambda read: read["t"]):
            lower = read["path"].lower()
            if lower in files and files[lower]["key"][0] != LATER_PHASE:
                continue
            if lower not in paths:
                paths.append(lower)
            key = (LATER_PHASE, len(start) + number, read["t"], READ_RANK)
            entry = files.setdefault(lower, {"key": key, "size": read["size"], "blocks": {}})
            entry["key"] = min(entry["key"], key)
    tiers = {}
    orders = [0] * len(PHASES)
    for lower, entry in sorted(files.items(), key=lambda item: (item[1]["key"], item[0])):
        phase = entry["key"][0]
        tier = {"phase": phase, "order": orders[phase]}
        orders[phase] += 1
        blocks = entry["blocks"]
        count = max(1, math.ceil(entry["size"] / block_size))
        # A music bank or the mesh pack that the start traces read in parts, or in more than one phase, keeps the phase
        # of each block
        partial = blocks and (len(blocks) < count or any(value != phase for value in blocks.values()))
        if partial and (MUSIC_BANK.match(lower) or MESH_PACK.match(lower)):
            tier["blocks"] = block_runs(blocks)
        tiers[lower] = tier
    return {
        "format": TIERS_FORMAT,
        "made_from": made_from,
        "phases": PHASES,
        "start_phases": START_PHASES,
        "block_size": block_size,
        "files": dict(sorted(tiers.items())),
        "lands": lands,
    }


def tiers_text(tiers):
    """The JSON text of the tiers, with one line for each file and each land, so that a change shows as few lines"""

    def compact(value):
        return json.dumps(value, sort_keys=True, separators=(", ", ": "))

    def table(entries):
        lines = [f"  {json.dumps(key)}: {compact(value)}" for key, value in entries.items()]
        return "{\n" + ",\n".join(lines) + "\n }" if lines else "{}"

    head = [f" {json.dumps(key)}: {compact(tiers[key])}" for key in sorted(tiers) if key not in ("files", "lands")]
    head.append(f' "files": {table(tiers["files"])}')
    head.append(f' "lands": {table(tiers["lands"])}')
    return "{\n" + ",\n".join(head) + "\n}\n"


def build(out, start_paths, later_paths):
    """The text of the tiers file at out, from the traces at the paths"""
    folder = pathlib.Path(out).resolve().parent
    start = [read_trace(path) for path in start_paths]
    later = [read_trace(path) for path in later_paths]
    sizes = {trace["block_size"] for trace in start + later}
    if len(sizes) != 1:
        raise TraceError(f"the traces have different block sizes: {sorted(sizes)}")

    def name(path):
        resolved = pathlib.Path(path).resolve()
        try:
            return resolved.relative_to(folder).as_posix()
        except ValueError:
            return resolved.as_posix()

    made_from = {"start": [name(path) for path in start_paths], "later": [name(path) for path in later_paths]}
    return tiers_text(make_tiers(start, later, sizes.pop(), made_from))


def main(arguments):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", help="the tiers file to write")
    parser.add_argument("--start", nargs="*", default=[], help="the traces from the start of the game to the first land")
    parser.add_argument("--later", nargs="*", default=[], help="the traces of the other lands and of the network maps")
    parser.add_argument("--check", help="the tiers file to make again from its traces and compare")
    options = parser.parse_args(arguments)
    try:
        if options.check:
            path = pathlib.Path(options.check)
            committed = path.read_text(encoding="utf-8")
            made_from = json.loads(committed)["made_from"]
            folder = path.resolve().parent
            text = build(path, [folder / name for name in made_from["start"]],
                         [folder / name for name in made_from["later"]])
            if text != committed:
                print(f"make_tiers: {path} is not the output of its traces. Make it again with --out.",
                      file=sys.stderr)
                return 1
            print(f"make_tiers: {path} is the output of its traces")
            return 0
        if not options.out or not options.start:
            parser.error("give --out and at least one --start trace, or --check")
        text = build(options.out, options.start, options.later)
        pathlib.Path(options.out).write_text(text, encoding="utf-8", newline="\n")
        tiers = json.loads(text)
        counts = [0] * len(PHASES)
        for tier in tiers["files"].values():
            counts[tier["phase"]] += 1
        summary = ", ".join(f"{name} {count}" for name, count in zip(PHASES, counts) if count)
        print(f"make_tiers: wrote {options.out}: {summary}")
        return 0
    except (TraceError, OSError, KeyError, ValueError) as error:
        print(f"make_tiers: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
