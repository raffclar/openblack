#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Checks that a crash of the game server by a signal sends its minidump from crashpad_handler in the game container.

The script runs the server tar in the image of the game container, with the limits of a game slot of bwgame-service
(compose.yaml, x-game-slot): its own user, a read-only root, no capabilities, no-new-privileges, the default seccomp
profile, a process limit, no core files and a /tmp with no programs. The server writes its log to the logs volume, so
the reports that wait are in that volume, as on a slot.

    python tools/sim/server_crash_check.py --server-tar server-build.tar --game-path C:/games/bw --out E:/runs/crash

The steps:
1. Start the local capture endpoint (tools/sim/sentry_sink.py) in a container with no network.
2. Start the server in a second container that has only the network of the first container. Its SENTRY_DSN points to
   the endpoint on 127.0.0.1. The two containers can reach nothing else, thus no report gets to the live Sentry, also
   when the server uses the DSN of its build.
3. Wait for the server and for crashpad_handler in the server container.
4. Send SIGSEGV to the server.
5. Wait for a minidump line in <out>/sink/events.jsonl.

A small Python program in the server container starts the server and stays after the server ends, as the slot agent
does. Thus crashpad_handler can send the minidump after the crash.

The result is in <out>/result.json: "passed" is true when the endpoint got a minidump with the minidump signature. The
result also gives the processes before the signal, the value of the Yama ptrace scope in the container, the files of
the reports that wait (the .sentry-native folder) and the log of the container (<out>/container.log). The droplet has
the Yama scope of Ubuntu (1). crashpad_handler works with scope 1, because the server lets it trace the server.

The script removes only the two containers that it started, by their names. --dry-run writes the docker commands and
starts nothing.
"""

import argparse
import json
import os
import subprocess
import sys
import tarfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sim_paths  # noqa: E402

# The image of the game slots in compose.yaml of bwgame-service
DEFAULT_IMAGE = (
    "gcr.io/distroless/python3-debian13@sha256:0db804f397ca31a1498c9d94c3c1df53fe49ac8007e5942b1cb547c1c3355c09"
)
# The key of the local endpoint, as net_check gives it. The endpoint accepts any key.
SINK_KEY = "0123456789abcdef0123456789abcdef"
SINK_PORT = 18433
SLOT_USER = "10002:10002"
SERVER_FOLDER = "/opt/openblack-server"
STATE_FOLDER = "/var/lib/openblack-server"
LOGS_FOLDER = "/var/log/bwgame/games"
GAME_FOLDER = "/game"
SINK_FOLDER = "/sink"
SINK_SCRIPT = "/opt/sink/sentry_sink.py"
DATABASE_FOLDER = ".sentry-native"
SERVER_NAME = "openblack-server"
HANDLER_NAME = "crashpad_handler"
SIGSEGV = 11

# Starts the server, writes its exit code and stays, so that crashpad_handler can continue after the crash
LAUNCHER = (
    "import subprocess, sys, time\n"
    "code = subprocess.call(sys.argv[1:])\n"
    "print('crash check: the server ended with', code, flush=True)\n"
    "time.sleep(3600)\n"
)

# Writes the processes of the container and the Yama ptrace scope as JSON
PROCESSES = (
    "import json, os\n"
    "found = []\n"
    "for entry in os.listdir('/proc'):\n"
    "    if not entry.isdigit():\n"
    "        continue\n"
    "    try:\n"
    "        argv = open('/proc/' + entry + '/cmdline', 'rb').read().split(b'\\0')\n"
    "        stat = open('/proc/' + entry + '/stat').read()\n"
    "    except OSError:\n"
    "        continue\n"
    "    parent = int(stat.rsplit(')', 1)[1].split()[1])\n"
    "    name = os.path.basename(argv[0].decode('utf-8', 'replace'))\n"
    "    found.append({'pid': int(entry), 'ppid': parent, 'name': name})\n"
    "try:\n"
    "    scope = open('/proc/sys/kernel/yama/ptrace_scope').read().strip()\n"
    "except OSError:\n"
    "    scope = None\n"
    "print(json.dumps({'processes': found, 'ptrace_scope': scope}))\n"
)


def sink_dsn(port):
    """The DSN of the local endpoint in the network of the sink container"""
    return f"http://{SINK_KEY}@127.0.0.1:{port}/1"


def slot_limits():
    """The docker run options of the limits of a game slot (compose.yaml, x-game-slot)"""
    return [
        "--user",
        SLOT_USER,
        "--read-only",
        "--cap-drop",
        "ALL",
        "--security-opt",
        "no-new-privileges:true",
        "--pids-limit",
        "128",
        "--memory",
        "1g",
        "--memory-swap",
        "1g",
        "--cpus",
        "0.9",
        "--ulimit",
        "nofile=1024:1024",
        "--ulimit",
        "core=0:0",
        "--tmpfs",
        "/tmp:size=16m,mode=1777,noexec,nosuid,nodev",
    ]


def sink_command(name, image, script, folder, port):
    """The docker command that starts the endpoint in a container with no network"""
    return [
        "docker",
        "run",
        "--detach",
        "--name",
        name,
        "--network",
        "none",
        *slot_limits(),
        "--volume",
        f"{script}:{SINK_SCRIPT}:ro",
        "--volume",
        f"{folder}:{SINK_FOLDER}",
        "--entrypoint",
        "/usr/bin/python3",
        image,
        SINK_SCRIPT,
        str(port),
        SINK_FOLDER,
    ]


def server_arguments(land):
    """The arguments of the server: a room on a land, with its log in the logs volume as on a slot"""
    return [
        f"--game-path={GAME_FOLDER}",
        f"--start-level={land}",
        "--listen=127.0.0.1:7650",
        "--room-name=Crash check",
        "--min-gods=1",
        f"--profile-folder={STATE_FOLDER}/profile",
        f"--log-file={LOGS_FOLDER}/crash-check.log",
    ]


def server_command(name, image, sink_name, folders, port, land):
    """The docker command that starts the server with the limits of a slot, in the network of the sink container
    only"""
    return [
        "docker",
        "run",
        "--detach",
        "--name",
        name,
        "--network",
        f"container:{sink_name}",
        *slot_limits(),
        "--workdir",
        STATE_FOLDER,
        "--env",
        f"SENTRY_DSN={sink_dsn(port)}",
        "--env",
        "PYTHONDONTWRITEBYTECODE=1",
        "--volume",
        f"{folders['server']}:{SERVER_FOLDER}:ro",
        "--volume",
        f"{folders['game']}:{GAME_FOLDER}:ro",
        "--volume",
        f"{folders['state']}:{STATE_FOLDER}",
        "--volume",
        f"{folders['logs']}:{LOGS_FOLDER}",
        "--entrypoint",
        "/usr/bin/python3",
        image,
        "-c",
        LAUNCHER,
        f"{SERVER_FOLDER}/{SERVER_NAME}",
        *server_arguments(land),
    ]


def pid_of(processes, name):
    """The process id of the first process with the program name, or None"""
    for process in processes:
        if process.get("name") == name:
            return process.get("pid")
    return None


def minidumps_in(lines):
    """The minidump lines of the endpoint"""
    return [line for line in lines if line.get("type") == "minidump"]


def verdict(lines, snapshot):
    """The result of the check from the lines of the endpoint and the processes before the signal"""
    processes = snapshot.get("processes", []) if snapshot else []
    minidumps = minidumps_in(lines)
    return {
        "passed": any(line.get("minidump_signature") for line in minidumps),
        "handler_started": pid_of(processes, HANDLER_NAME) is not None,
        "server_started": pid_of(processes, SERVER_NAME) is not None,
        "ptrace_scope": snapshot.get("ptrace_scope") if snapshot else None,
        "minidumps": minidumps,
        "other_lines": [line for line in lines if line.get("type") != "minidump"],
    }


def read_lines(path):
    """The JSON lines of the endpoint, or none when the file is not there"""
    if not os.path.isfile(path):
        return []
    with open(path, encoding="utf-8") as file:
        return [json.loads(text) for text in file if text.strip()]


def files_under(folder):
    """The files under the folder, relative to it, with their sizes"""
    found = []
    for root, _folders, names in os.walk(folder, followlinks=False):
        for name in names:
            path = os.path.join(root, name)
            found.append({"file": os.path.relpath(path, folder).replace(os.sep, "/"), "bytes": os.path.getsize(path)})
    return sorted(found, key=lambda entry: entry["file"])


def docker(command, check=True):
    """Runs a docker command and gives its output"""
    result = subprocess.run(command, capture_output=True, text=True, check=False)
    if check and result.returncode != 0:
        raise RuntimeError(f"{' '.join(command[:3])} failed: {result.stderr.strip()}")
    return result.stdout


def snapshot_of(container):
    """The processes and the Yama ptrace scope in the container, or None when the container does not answer"""
    result = subprocess.run(
        ["docker", "exec", container, "/usr/bin/python3", "-c", PROCESSES], capture_output=True, text=True, check=False
    )
    if result.returncode != 0:
        return None
    try:
        return json.loads(result.stdout)
    except ValueError:
        return None


def make_folders(out, server_tar, game_path):
    """The folders of the run: the extracted server, the state, the logs and the endpoint. The containers run as the
    slot user, thus the folders that they write are open to all users."""
    folders = {
        "server": os.path.join(out, "server"),
        "state": os.path.join(out, "state"),
        "logs": os.path.join(out, "logs"),
        "sink": os.path.join(out, "sink"),
        "game": game_path,
    }
    for key in ("server", "state", "logs", "sink"):
        os.makedirs(folders[key], exist_ok=True)
    for key in ("state", "logs", "sink"):
        os.chmod(folders[key], 0o777)
    with tarfile.open(server_tar) as archive:
        if hasattr(tarfile, "data_filter"):
            archive.extractall(folders["server"], filter="data")
        else:
            archive.extractall(folders["server"])
    return {key: os.path.abspath(value) for key, value in folders.items()}


def wait_for(test, seconds, step=1.0):
    """Calls the test until it gives a value or the time ends. Gives the last value."""
    end = time.monotonic() + seconds
    value = test()
    while not value and time.monotonic() < end:
        time.sleep(step)
        value = test()
    return value


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--server-tar",
        required=True,
        help="the server-build.tar of the deploy (openblack-server, crashpad_handler, version.txt)",
    )
    parser.add_argument("--game-path", required=True, help="the folder of the game's data")
    parser.add_argument("--out", required=True, help="a new folder for the run")
    parser.add_argument("--image", default=DEFAULT_IMAGE)
    parser.add_argument("--land", default="Playgrounds/TwoGods.txt")
    parser.add_argument("--port", type=int, default=SINK_PORT)
    parser.add_argument("--start-seconds", type=float, default=120)
    parser.add_argument("--report-seconds", type=float, default=120)
    parser.add_argument("--dry-run", action="store_true", help="write the docker commands and start nothing")
    options = parser.parse_args()

    out = os.path.abspath(options.out)
    tag = f"{os.getpid()}"
    sink_name = f"ob-crash-check-sink-{tag}"
    server_name = f"ob-crash-check-server-{tag}"
    script = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sentry_sink.py")
    if options.dry_run:
        folders = {
            "server": os.path.join(out, "server"),
            "state": os.path.join(out, "state"),
            "logs": os.path.join(out, "logs"),
            "sink": os.path.join(out, "sink"),
            "game": options.game_path,
        }
        print(" ".join(sink_command(sink_name, options.image, script, folders["sink"], options.port)))
        print(" ".join(server_command(server_name, options.image, sink_name, folders, options.port, options.land)))
        return 0
    if os.path.exists(out) and os.listdir(out):
        print(f"server_crash_check: {out} is not empty; give a new folder", file=sys.stderr)
        return 2

    folders = make_folders(out, options.server_tar, options.game_path)
    started = []
    snapshot = None
    try:
        docker(sink_command(sink_name, options.image, script, folders["sink"], options.port))
        started.append(sink_name)
        docker(server_command(server_name, options.image, sink_name, folders, options.port, options.land))
        started.append(server_name)

        def both_running():
            value = snapshot_of(server_name)
            if value and pid_of(value["processes"], SERVER_NAME) and pid_of(value["processes"], HANDLER_NAME):
                return value
            return None

        snapshot = wait_for(both_running, options.start_seconds) or snapshot_of(server_name)
        server_pid = pid_of(snapshot["processes"], SERVER_NAME) if snapshot else None
        if server_pid is not None:
            # The crashpad client in the server gets the signal first, then the crash handler of the game
            docker(
                [
                    "docker",
                    "exec",
                    server_name,
                    "/usr/bin/python3",
                    "-c",
                    f"import os; os.kill({int(server_pid)}, {SIGSEGV})",
                ]
            )
            events = os.path.join(folders["sink"], "events.jsonl")
            wait_for(lambda: minidumps_in(read_lines(events)), options.report_seconds)
    finally:
        if server_name in started:
            with open(os.path.join(out, "container.log"), "w", encoding="utf-8", newline="\n") as file:
                logs = subprocess.run(["docker", "logs", server_name], capture_output=True, text=True, check=False)
                file.write(logs.stdout + logs.stderr)
        for name in reversed(started):
            docker(["docker", "rm", "--force", name], check=False)

    result = verdict(read_lines(os.path.join(folders["sink"], "events.jsonl")), snapshot)
    result["processes"] = snapshot.get("processes") if snapshot else None
    result["waiting_reports"] = files_under(os.path.join(folders["logs"], DATABASE_FOLDER))
    with open(os.path.join(out, "result.json"), "w", encoding="utf-8", newline="\n") as file:
        json.dump(result, file, indent=2)
    print(json.dumps({key: result[key] for key in ("passed", "server_started", "handler_started", "ptrace_scope")}))
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    sim_paths.run_headless()
    sys.exit(main())
