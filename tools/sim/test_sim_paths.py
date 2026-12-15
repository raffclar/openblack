#!/usr/bin/env python3
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Tests of the launch switch scan of the sim tools, and of the command lines they start the game with"""

import os
import subprocess
import sys
import tempfile
import unittest
import unittest.mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sim_paths  # noqa: E402


class LaunchSwitchScanTest(unittest.TestCase):
    def test_a_switch_after_a_dash_or_a_slash_counts_in_any_case(self):
        self.assertEqual(sim_paths.launch_switch_in("E:/builds/cg-skirmish-fights-1/bin"), "SKIRMISH")
        self.assertEqual(sim_paths.launch_switch_in("E:/runs/skirmish-3/log.txt"), "SKIRMISH")
        self.assertEqual(sim_paths.launch_switch_in("x -NewGame"), "NEWGAME")

    def test_a_backslash_and_a_double_dash_start_no_switch(self):
        self.assertIsNone(sim_paths.launch_switch_in("E:\builds\\skirmish\bin"))
        self.assertIsNone(sim_paths.launch_switch_in("--land"))
        self.assertIsNone(sim_paths.launch_switch_in("E:/openblack/builds/testtools-gaps-1/bin/Debug"))


class SwitchSafeCommandTest(unittest.TestCase):
    def test_the_command_line_holds_only_the_program_name(self):
        exe = os.path.join("E:/openblack/builds/cg-skirmish-fights-1/bin/Debug", "openblack.exe")
        executable, arguments = sim_paths.switch_safe_command([exe, "--background"], os.getcwd())
        self.assertEqual(executable, exe)
        self.assertEqual(arguments, ["openblack.exe", "--background"])

    def test_a_path_with_a_switch_changes_to_a_safe_form(self):
        with tempfile.TemporaryDirectory() as root:
            run = os.path.join(root, "cg-skirmish-fights-1", "run1")
            os.makedirs(run)
            log = run.replace("\\", "/") + "/game.log"
            _, arguments = sim_paths.switch_safe_command(
                ["openblack", "--log-file", log, f"--profile-folder={run}/profile"], run
            )
            self.assertEqual(arguments[2], "game.log")
            self.assertEqual(arguments[3], "--profile-folder=profile")
            self.assertTrue(all(sim_paths.launch_switch_in(argument) is None for argument in arguments))

    def test_a_program_name_with_no_folder_changes_to_its_path(self):
        # Only Windows programs have an extension: "python3.14" on Linux is a name with no extension
        name = os.path.basename(sys.executable)
        if os.name == "nt":
            name = os.path.splitext(name)[0]
        with unittest.mock.patch.dict(os.environ, {"PATH": os.path.dirname(sys.executable)}):
            executable, arguments = sim_paths.switch_safe_command([name, "--version"], os.getcwd())
        self.assertTrue(os.path.isabs(executable))
        self.assertTrue(os.path.exists(executable))
        self.assertEqual(arguments, [os.path.basename(executable), "--version"])

    def test_a_program_name_that_is_not_on_the_path_stays(self):
        executable, _ = sim_paths.switch_safe_command(["no-such-program-ob", "--version"], os.getcwd())
        self.assertEqual(executable, "no-such-program-ob")

    def test_the_folders_of_a_container_program_stay(self):
        mount = "E:/runs/island-landgen-1/server:/srv:ro"
        _, arguments = sim_paths.switch_safe_command(
            [
                "docker",
                "run",
                "-v",
                mount,
                f"--volume={mount}",
                "-w",
                "/out/server",
                "image",
                "/srv/openblack-server",
                "--log-file",
                "/out/server/log.txt",
            ],
            os.getcwd(),
        )
        self.assertEqual(arguments[2:7], ["-v", mount, f"--volume={mount}", "-w", "/out/server"])
        self.assertEqual(arguments[-2:], ["--log-file", "/out/server/log.txt"])

    def test_the_folders_of_a_game_option_named_as_a_container_option_still_change(self):
        with tempfile.TemporaryDirectory() as root:
            run = os.path.join(root, "flow-land-1")
            os.makedirs(run)
            _, arguments = sim_paths.switch_safe_command(["openblack", "-v", run.replace("\\", "/") + "/a.txt"], run)
            self.assertEqual(arguments[2], "a.txt")

    def test_arguments_that_are_not_paths_stay(self):
        _, arguments = sim_paths.switch_safe_command(["openblack", "-SKIRMISH", "--scenario", "a.b"], os.getcwd())
        self.assertEqual(arguments[1:], ["-SKIRMISH", "--scenario", "a.b"])

    @unittest.skipUnless(os.name == "nt", "the command line of the game is GetCommandLine on Windows only")
    def test_the_started_program_sees_the_safe_command_line(self):
        with tempfile.TemporaryDirectory() as root:
            run = os.path.join(root, "flow-skirmish-1")
            os.makedirs(run)
            script = "import ctypes;print(ctypes.windll.kernel32.GetCommandLineW())"
            executable, arguments = sim_paths.switch_safe_command([sys.executable, "-c", script], run)
            line = subprocess.run(
                arguments, executable=executable, cwd=run, capture_output=True, text=True, check=True
            ).stdout
            self.assertNotIn(os.path.dirname(sys.executable), line)


class CloseErrorReportsTest(unittest.TestCase):
    def test_a_run_without_an_address_gets_the_closed_address(self):
        with unittest.mock.patch.dict(os.environ, {}, clear=False):
            os.environ.pop("SENTRY_DSN", None)
            sim_paths.close_error_reports()
            self.assertEqual(os.environ["SENTRY_DSN"], sim_paths.NO_REPORTS_DSN)

    def test_an_empty_address_is_closed_too(self):
        with unittest.mock.patch.dict(os.environ, {"SENTRY_DSN": ""}):
            sim_paths.close_error_reports()
            self.assertEqual(os.environ["SENTRY_DSN"], sim_paths.NO_REPORTS_DSN)

    def test_the_closed_address_is_the_off_value(self):
        # The game stops all the reports for this value, also the reports to the DSN of the build
        self.assertEqual(sim_paths.NO_REPORTS_DSN, "off")

    def test_an_address_that_the_caller_set_stays(self):
        with unittest.mock.patch.dict(os.environ, {"SENTRY_DSN": "http://k@127.0.0.1:5/1"}):
            sim_paths.close_error_reports()
            self.assertEqual(os.environ["SENTRY_DSN"], "http://k@127.0.0.1:5/1")


if __name__ == "__main__":
    unittest.main()
