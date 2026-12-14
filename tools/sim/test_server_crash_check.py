#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Tests of the commands and the result of the check of a server crash in the game container"""

import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import server_crash_check as check  # noqa: E402

FOLDERS = {"server": "/r/server", "state": "/r/state", "logs": "/r/logs", "sink": "/r/sink", "game": "/g"}


def value_after(command, option):
    """The value that follows the option in the command"""
    return command[command.index(option) + 1]


def values_of(command, option):
    """Each value that follows the option in the command"""
    return [command[index + 1] for index, word in enumerate(command) if word == option]


class Commands(unittest.TestCase):
    def test_the_server_has_the_limits_of_a_slot(self):
        command = check.server_command("server", "image", "sink", FOLDERS, 18433, "Playgrounds/TwoGods.txt")
        self.assertIn("--read-only", command)
        self.assertEqual(value_after(command, "--user"), "10002:10002")
        self.assertEqual(value_after(command, "--cap-drop"), "ALL")
        self.assertEqual(value_after(command, "--security-opt"), "no-new-privileges:true")
        self.assertIn("core=0:0", values_of(command, "--ulimit"))
        self.assertIn("noexec", value_after(command, "--tmpfs"))
        self.assertNotIn("--privileged", command)
        self.assertNotIn("--cap-add", command)
        self.assertFalse(any(word.startswith("seccomp") for word in values_of(command, "--security-opt")))

    def test_the_server_reaches_only_the_endpoint(self):
        command = check.server_command("server", "image", "sink", FOLDERS, 18433, "Playgrounds/TwoGods.txt")
        self.assertEqual(value_after(command, "--network"), "container:sink")
        self.assertIn(f"SENTRY_DSN=http://{check.SINK_KEY}@127.0.0.1:18433/1", values_of(command, "--env"))
        sink = check.sink_command("sink", "image", "/t/sentry_sink.py", "/r/sink", 18433)
        self.assertEqual(value_after(sink, "--network"), "none")

    def test_the_program_and_the_data_are_read_only(self):
        command = check.server_command("server", "image", "sink", FOLDERS, 18433, "Playgrounds/TwoGods.txt")
        volumes = values_of(command, "--volume")
        self.assertIn("/r/server:/opt/openblack-server:ro", volumes)
        self.assertIn("/g:/game:ro", volumes)
        self.assertIn("/r/logs:/var/log/bwgame/games", volumes)

    def test_the_log_and_the_reports_go_to_the_logs_volume(self):
        arguments = check.server_arguments("Playgrounds/TwoGods.txt")
        self.assertIn("--log-file=/var/log/bwgame/games/crash-check.log", arguments)
        self.assertIn("--start-level=Playgrounds/TwoGods.txt", arguments)

    def test_the_container_programs_compile(self):
        compile(check.LAUNCHER, "launcher", "exec")
        compile(check.PROCESSES, "processes", "exec")


class Result(unittest.TestCase):
    SNAPSHOT = {"processes": [{"pid": 1, "ppid": 0, "name": "python3.13"},
                              {"pid": 7, "ppid": 1, "name": "openblack-server"},
                              {"pid": 9, "ppid": 1, "name": "crashpad_handler"}],
                "ptrace_scope": "1"}

    def test_finds_the_processes(self):
        self.assertEqual(check.pid_of(self.SNAPSHOT["processes"], "openblack-server"), 7)
        self.assertIsNone(check.pid_of(self.SNAPSHOT["processes"], "other"))

    def test_a_minidump_with_the_signature_passes(self):
        lines = [{"type": "event"}, {"type": "minidump", "minidump_signature": True, "minidump_bytes": 9}]
        result = check.verdict(lines, self.SNAPSHOT)
        self.assertTrue(result["passed"])
        self.assertTrue(result["handler_started"])
        self.assertEqual(result["ptrace_scope"], "1")
        self.assertEqual(len(result["other_lines"]), 1)

    def test_no_minidump_fails(self):
        self.assertFalse(check.verdict([{"type": "event"}], self.SNAPSHOT)["passed"])
        self.assertFalse(check.verdict([{"type": "minidump", "minidump_signature": False}], None)["passed"])
        self.assertFalse(check.verdict([], None)["handler_started"])


if __name__ == "__main__":
    unittest.main()
