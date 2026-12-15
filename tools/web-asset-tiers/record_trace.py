#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Records the traces of the web game that make the tiers of the game files (web/page/asset-tiers.json).

The file trace_runs.json beside this script lists the runs. Each run starts the web page in headless Chrome
(web/scripts/cdp-run.mjs) with the page parameter recordAssetTrace, gives the page the game folder, clicks Play and
sends the steps of input of its actions file. At the end, the script takes the trace from the page and writes it in the
format of web/page/traces.

A run can have a "prepare" run. The prepare run plays first in the same Chrome profile and records no trace. The
recorded run then keeps the profile, and with it the private storage of the site. The player of the recorded run is
then a returning player: the game has their profile from the prepare run.

Usage:
  record_trace.py list
  record_trace.py run <name> ... --page <page folder> --node <node> --chrome <chrome> --game-folder <folder>
                  --out <folder> [--port <port>] [--gpu] [--write]
  record_trace.py tiers [--check]

run writes the trace to <out>/<name>/trace.json, and with --write also to web/page/traces/<name>.json. tiers makes
web/page/asset-tiers.json again from the traces of all the runs (make_tiers.py), the start runs first in the order of
the runs file. A run whose trace file is not there yet is left out, with a note.

A run of the game takes minutes and starts Chrome. Run it only where the rules of the computer let a tool start the
game.
"""

import argparse
import json
import pathlib
import socket
import subprocess
import sys
import time
import urllib.parse

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import make_tiers  # noqa: E402

HERE = pathlib.Path(__file__).resolve().parent
REPOSITORY = HERE.parents[1]
RUNS_FILE = HERE / "trace_runs.json"
TRACES = REPOSITORY / "web" / "page" / "traces"
TIERS_FILE = REPOSITORY / "web" / "page" / "asset-tiers.json"
CDP_RUN = REPOSITORY / "web" / "scripts" / "cdp-run.mjs"
SERVE = REPOSITORY / "web" / "scripts" / "serve.py"
KINDS = ("start", "later")
# The default page element that opens the drop zone of the game folder, and the button that starts the game
PRE_CLICK = "#drop-zone"
PLAY_BUTTON = "#play"
# The expression that gives the text of the trace at the end of a run
TRACE_EXPRESSION = 'globalThis.openblackAssetTrace ? globalThis.openblackAssetTrace.text() : "no trace"'
EVAL_PREFIX = "eval: "
# The seconds that a run waits for the page server to answer
SERVE_WAIT_SECONDS = 30


class RunError(Exception):
    """A runs file, a run or a log that is not correct"""


def check_part(name, part, where):
    """Checks the fields of a run or of its prepare run"""
    if not isinstance(part.get("args", ""), str):
        raise RunError(f"{where}: the args of {name} are not a text")
    seconds = part.get("seconds")
    if not isinstance(seconds, (int, float)) or isinstance(seconds, bool) or seconds <= 0:
        raise RunError(f"{where}: {name} has no correct number of seconds")
    actions = part.get("actions")
    if actions is not None and (not isinstance(actions, str) or not actions):
        raise RunError(f"{where}: the actions of {name} are not a path")
    pre_click = part.get("pre_click", PRE_CLICK)
    if pre_click is not None and not isinstance(pre_click, str):
        raise RunError(f"{where}: the pre_click of {name} is not a text")


def load_runs(text, where="trace_runs.json"):
    """The runs of the runs file text, as a list, after a check of their fields"""
    try:
        runs = json.loads(text)
    except ValueError as error:
        raise RunError(f"{where}: {error}") from error
    if not isinstance(runs, list) or not runs:
        raise RunError(f"{where}: the file is not a list of runs")
    names = set()
    for run in runs:
        if not isinstance(run, dict) or not isinstance(run.get("name"), str) or not run["name"]:
            raise RunError(f"{where}: a run has no name: {run}")
        name = run["name"]
        if name in names:
            raise RunError(f"{where}: two runs have the name {name}")
        names.add(name)
        if run.get("kind") not in KINDS:
            raise RunError(f"{where}: {name} has no kind of {KINDS}")
        if not isinstance(run.get("scenario"), str) or not run["scenario"]:
            raise RunError(f"{where}: {name} has no scenario")
        check_part(name, run, where)
        if "prepare" in run:
            if not isinstance(run["prepare"], dict):
                raise RunError(f"{where}: the prepare run of {name} is not an object")
            check_part(f"the prepare run of {name}", run["prepare"], where)
    return runs


def find_run(runs, name):
    """The run with this name"""
    for run in runs:
        if run["name"] == name:
            return run
    raise RunError(f"no run has the name {name}")


def page_url(port, args, scenario=None):
    """The address of the page on this computer. With a scenario, the page records a trace with that name."""
    parameters = []
    if scenario is not None:
        parameters.append(("recordAssetTrace", scenario))
    if args:
        parameters.append(("args", args))
    query = urllib.parse.urlencode(parameters, quote_via=urllib.parse.quote)
    return f"http://127.0.0.1:{port}/index.html" + (f"?{query}" if query else "")


def chrome_arguments(part, url, out, options):
    """The arguments of cdp-run.mjs (after node and the script) for one run. keep is whether the run keeps the Chrome
    profile of the run before it, and trace whether the run gives the trace at its end."""
    arguments = [options["chrome"], url, str(part["seconds"]), str(out)]
    pre_click = part.get("pre_click", PRE_CLICK)
    if pre_click is not None:
        arguments += ["--pre-click", pre_click]
    arguments += ["--game-folder", options["game_folder"], "--click", PLAY_BUTTON, "--run-all-steps"]
    if options.get("gpu"):
        arguments.append("--gpu")
    if part.get("actions"):
        arguments += ["--actions", str(REPOSITORY / part["actions"])]
    if options.get("keep"):
        arguments.append("--keep-profile")
    if options.get("trace"):
        arguments += ["--eval", TRACE_EXPRESSION]
    return arguments


def trace_from_log(lines):
    """The trace in the eval line of the output of cdp-run.mjs, after a check of its fields"""
    text = None
    for line in lines:
        if line.startswith(EVAL_PREFIX):
            text = json.loads(line[len(EVAL_PREFIX) :])
    if text is None or not isinstance(text, str) or text == "no trace":
        raise RunError("the output of the run has no trace: was recordAssetTrace in the address?")
    try:
        trace = json.loads(text)
    except ValueError as error:
        raise RunError(f"the trace is not JSON: {error}") from error
    if not isinstance(trace, dict) or not isinstance(trace.get("reads"), list):
        raise RunError("the trace has no reads")
    return trace


def trace_text(trace):
    """The text of a trace file, with one line for each read, as the files of web/page/traces have it"""
    head = [f" {json.dumps(key)}: {json.dumps(trace[key])}" for key in trace if key != "reads"]
    reads = ",\n".join(f"  {json.dumps(read)}" for read in trace["reads"])
    return "{\n" + ",\n".join(head) + ',\n "reads": [\n' + reads + "\n ]\n}\n"


def phase_counts(trace):
    """The number of reads in each phase of a trace, as [[phase name, count]] in the order of the phases"""
    counts = [0] * make_tiers.TRACE_PHASES
    for read in trace["reads"]:
        counts[read["phase"]] += 1
    return [[make_tiers.PHASES[phase], count] for phase, count in enumerate(counts) if count]


def tiers_arguments(runs, traces, present):
    """The start and later trace paths for make_tiers.py, in the order of the runs file, and the names of the runs that
    have no trace file. present tells whether a path exists."""
    paths = {kind: [] for kind in KINDS}
    missing = []
    for run in runs:
        path = traces / f"{run['name']}.json"
        if present(path):
            paths[run["kind"]].append(path)
        else:
            missing.append(run["name"])
    return paths["start"], paths["later"], missing


def wait_for_port(port, seconds):
    """Whether the page server answers on the port before the seconds end"""
    until = time.monotonic() + seconds
    while time.monotonic() < until:
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=1):
                return True
        except OSError:
            time.sleep(0.2)
    return False


def run_chrome(node, arguments, log):
    """Runs cdp-run.mjs and writes its output to the log. Returns the lines of the output."""
    with open(log, "w", encoding="utf-8", newline="\n") as handle:
        process = subprocess.run(
            [node, str(CDP_RUN), *arguments],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            encoding="utf-8",
            errors="replace",
            check=False,
        )
        handle.write(process.stdout)
    return process.stdout.splitlines()


def record(run, options):
    """Records the trace of one run. Returns the trace."""
    out = pathlib.Path(options["out"]) / run["name"]
    out.mkdir(parents=True, exist_ok=True)
    server = subprocess.Popen(
        [sys.executable, "-I", str(SERVE), options["page"], str(options["port"])],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    try:
        if not wait_for_port(options["port"], SERVE_WAIT_SECONDS):
            raise RunError(f"the page server does not answer on port {options['port']}")
        keep = False
        if "prepare" in run:
            prepare = run["prepare"]
            url = page_url(options["port"], prepare.get("args", ""))
            print(f"record_trace: {run['name']}: prepare run {url}")
            run_chrome(
                options["node"],
                chrome_arguments(prepare, url, out, {**options, "keep": False, "trace": False}),
                out / "prepare.log",
            )
            keep = True
        url = page_url(options["port"], run.get("args", ""), run["scenario"])
        print(f"record_trace: {run['name']}: run {url}")
        lines = run_chrome(
            options["node"],
            chrome_arguments(run, url, out, {**options, "keep": keep, "trace": True}),
            out / "chrome.log",
        )
    finally:
        server.terminate()
        server.wait(timeout=30)
    trace = trace_from_log(lines)
    text = trace_text(trace)
    (out / "trace.json").write_text(text, encoding="utf-8", newline="\n")
    if options["write"]:
        (TRACES / f"{run['name']}.json").write_text(text, encoding="utf-8", newline="\n")
    marks = [mark.get("phase") for mark in trace.get("marks", [])]
    print(f"record_trace: {run['name']}: {len(trace['reads'])} reads, by phase {phase_counts(trace)}, marks {marks}")
    return trace


def main(arguments):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=["list", "run", "tiers"])
    parser.add_argument("names", nargs="*", help="the names of the runs to record")
    parser.add_argument("--runs", default=str(RUNS_FILE), help="the runs file")
    parser.add_argument("--page", help="the folder of the built web page")
    parser.add_argument("--node", help="the node program")
    parser.add_argument("--chrome", help="the Chrome program")
    parser.add_argument("--game-folder", help="the folder of the game files")
    parser.add_argument("--out", help="the folder for the logs and traces of the runs")
    parser.add_argument("--port", type=int, default=8794, help="the port of the page server")
    parser.add_argument("--gpu", action="store_true", help="use the graphics card")
    parser.add_argument("--write", action="store_true", help="also write each trace to web/page/traces")
    parser.add_argument("--check", action="store_true", help="with tiers, only compare the tiers file")
    options = parser.parse_args(arguments)
    try:
        runs = load_runs(pathlib.Path(options.runs).read_text(encoding="utf-8"), options.runs)
        if options.command == "list":
            for run in runs:
                prepare = " (returning: a prepare run first)" if "prepare" in run else ""
                print(
                    f"{run['name']}: {run['kind']}, scenario {run['scenario']}, args '{run.get('args', '')}', "
                    f"actions {run.get('actions')}{prepare}"
                )
            return 0
        if options.command == "tiers":
            if options.check:
                return make_tiers.main(["--check", str(TIERS_FILE)])
            start, later, missing = tiers_arguments(runs, TRACES, pathlib.Path.exists)
            for name in missing:
                print(f"record_trace: no trace file for {name} yet: left out", file=sys.stderr)
            return make_tiers.main(["--out", str(TIERS_FILE), "--start", *map(str, start), "--later", *map(str, later)])
        needed = {
            "page": options.page,
            "node": options.node,
            "chrome": options.chrome,
            "game_folder": options.game_folder,
            "out": options.out,
        }
        absent = [name for name, value in needed.items() if not value]
        if absent or not options.names:
            parser.error(f"run needs the names of the runs and {', '.join('--' + n.replace('_', '-') for n in absent)}")
        settings = {**needed, "port": options.port, "gpu": options.gpu, "write": options.write}
        for name in options.names:
            record(find_run(runs, name), settings)
        return 0
    except (RunError, OSError, subprocess.SubprocessError) as error:
        print(f"record_trace: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
