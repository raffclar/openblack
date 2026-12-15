# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
"""Unit tests of gate_checks.py with fake console text, fake logs and pictures made in memory.

python -I test_gate_checks.py
"""

import os
import sys
import types
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gate_checks  # noqa: E402

# The console of the black screen build (web 551d052b4 on WebGPU), shortened
BLACK_CONSOLE = """14:43:50.001 [log warning] The powerPreference option is currently ignored when calling requestAdapter() on Windows.
14:43:52.400 [log warning] [Invalid CommandBuffer] is invalid due to a previous error.
 - While calling [Queue].Submit([[Invalid CommandBuffer]])
14:43:52.411 [log warning] WebGPU: too many warnings, no more warnings will be reported to the console for this GPUDevice.
"""
GOOD_CONSOLE = """14:44:55.933 [log error] Failed to load resource: the server responded with a status of 404 (File not found) <http://127.0.0.1:8771/developer-tools.txt>
14:44:57.829 [log warning] The powerPreference option is currently ignored when calling requestAdapter() on Windows.
15:08:20.182 [log warning] WebGL: INVALID_ENUM: getInternalformatParameter: invalid internalformat
14:47:36.739 [shot] question.png
"""


class ConsoleTest(unittest.TestCase):
    def test_black_screen_console_fails(self):
        names = {name for name, _ in gate_checks.console_faults(BLACK_CONSOLE)}
        self.assertEqual(names, {"WebGPU validation"})

    def test_good_console_passes(self):
        self.assertEqual(gate_checks.console_faults(GOOD_CONSOLE), [])

    def test_other_faults(self):
        text = (
            "1 [exception worker] Uncaught RuntimeError: unreachable\n"
            "2 [error] the game stopped\n"
            "3 [log error] Failed to load resource: 404 <http://x/openblack.wasm>\n"
            "4 [log warning] WebGL: INVALID_OPERATION: drawElements: no buffer\n"
            "5 [log warning] Failed to construct 'Worker': the script cannot load\n"
        )
        names = [name for name, _ in gate_checks.console_faults(text)]
        self.assertEqual(
            names, ["uncaught exception", "console error", "console error", "WebGL error", "worker load error"]
        )

    def test_failed_requests(self):
        log = (
            'serve: "GET /index.html HTTP/1.1" 200 -\n'
            'serve: "GET /developer-tools.txt HTTP/1.1" 404 -\n'
            'serve: "GET /openblack.wasm HTTP/1.1" 404 -\n'
        )
        self.assertEqual(gate_checks.failed_requests(log), ["/openblack.wasm 404"])


class PictureTest(unittest.TestCase):
    def picture(self, colour):
        from PIL import Image

        picture = Image.new("RGB", (1280, 1024), colour)
        picture.paste((20, 20, 20), (0, 0, 1280, 22))
        return picture

    def test_black_picture_fails(self):
        ok, detail = gate_checks.land_check(gate_checks.picture_measures(self.picture((0, 0, 0))))
        self.assertFalse(ok)
        self.assertIn("lit 0%", detail)

    def test_land_picture_passes(self):
        from PIL import Image

        picture = self.picture((90, 150, 210))
        picture.paste((110, 140, 60), (0, 500, 1280, 1024))
        measures = gate_checks.picture_measures(picture)
        self.assertTrue(gate_checks.land_check(measures)[0])
        self.assertTrue(gate_checks.land_check(measures, measures)[0])
        other = gate_checks.picture_measures(self.picture((200, 0, 200)))
        self.assertFalse(gate_checks.land_check(measures, other)[0])
        self.assertIsInstance(picture, Image.Image)

    def test_sea_only_is_not_land(self):
        self.assertFalse(gate_checks.land_check(gate_checks.picture_measures(self.picture((40, 120, 170))))[0])


class ProgramNameTest(unittest.TestCase):
    def test_suffix_on_windows_only(self):
        self.assertEqual(gate_checks.program_name("openblack", True), "openblack.exe")
        self.assertEqual(gate_checks.program_name("openblack-server", False), "openblack-server")


class ServerTest(unittest.TestCase):
    SERVER = (
        "[game] [info] [DedicatedServer.cpp:1577] Network game: slot 0 Player1: commands [6x10], "
        "300 checksums compared, 300 the same, first different none, 0 resumes\n"
    )
    CLIENT = "[game] [info] net: Network game: 300 turns compared with the server, 300 the same\n"

    def test_lockstep_passes(self):
        self.assertTrue(gate_checks.lockstep_check(self.SERVER, self.CLIENT, 300)[0])

    def test_lockstep_passes_with_no_player_name(self):
        server = self.SERVER.replace("slot 0 Player1: commands", "slot 0: commands")
        self.assertTrue(gate_checks.lockstep_check(server, self.CLIENT, 300)[0])
        server = server.replace("300 the same, first different none", "299 the same, first different 7")
        self.assertFalse(gate_checks.lockstep_check(server, self.CLIENT, 300)[0])

    INTERVAL = "[game] [info] The server and the clients compare the checksum of the world each 10 turns\n"

    def test_lockstep_with_an_interval_of_10_turns(self):
        server = self.INTERVAL + self.SERVER.replace(
            "300 checksums compared, 300 the same", "30 checksums compared, 30 the same"
        )
        client = self.CLIENT.replace(
            "300 turns compared with the server, 300 the same", "30 turns compared with the server, 30 the same"
        )
        self.assertTrue(gate_checks.lockstep_check(server, client, 300)[0])
        self.assertFalse(gate_checks.lockstep_check(server, self.CLIENT.replace("300", "29"), 300)[0])
        short = self.INTERVAL + self.SERVER.replace(
            "300 checksums compared, 300 the same", "29 checksums compared, 29 the same"
        )
        self.assertFalse(gate_checks.lockstep_check(short, client, 300)[0])

    def test_lockstep_without_an_interval_line_needs_every_turn(self):
        server = self.SERVER.replace("300 checksums compared, 300 the same", "30 checksums compared, 30 the same")
        client = self.CLIENT.replace(
            "300 turns compared with the server, 300 the same", "30 turns compared with the server, 30 the same"
        )
        self.assertFalse(gate_checks.lockstep_check(server, client, 300)[0])

    def test_lockstep_fails_on_a_part(self):
        server = self.SERVER.replace(
            "300 the same, first different none, 0 resumes", "0 the same, first different 1, 3 resumes"
        )
        self.assertFalse(gate_checks.lockstep_check(server, self.CLIENT, 300)[0])
        self.assertFalse(gate_checks.lockstep_check("", self.CLIENT, 300)[0])
        self.assertFalse(gate_checks.lockstep_check(self.SERVER, "", 300)[0])

    def test_build_id(self):
        self.assertEqual(
            gate_checks.build_id("openblack-server 0.1.0+9f73a40c4184 (build id 0.1.0+9f73a40c4184/codec36)"),
            "0.1.0+9f73a40c4184/codec36",
        )
        self.assertIsNone(gate_checks.build_id("no version"))

    def test_renderer_used(self):
        webgpu = "page: Adapter: WebGPU: vendor nvidia, architecture lovelace, device not given\n"
        webgl = "page: Adapter: WebGL 2: vendor Google Inc., renderer ANGLE\n"
        self.assertTrue(gate_checks.renderer_used(webgpu, "webgpu")[0])
        self.assertTrue(gate_checks.renderer_used(webgl, "webgl2")[0])
        self.assertFalse(gate_checks.renderer_used(webgl, "webgpu")[0])
        self.assertFalse(gate_checks.renderer_used("page: Adapter: WebGPU: no adapter\n", "webgpu")[0])
        self.assertFalse(gate_checks.renderer_used("", "webgpu")[0])
        # The browser gave an adapter, but the game still changed to WebGL 2
        fallback = webgpu + (
            "[2026-12-14 15:14:15.913] [graphics] [warning] [Renderer.cpp:476] The WebGPU renderer did not start. "
            "The game draws with OpenGL ES 3.0.\n"
        )
        self.assertEqual(
            gate_checks.renderer_used(fallback, "webgpu"),
            (False, "The WebGPU renderer did not start. The game draws with OpenGL ES 3.0."),
        )

    def test_question_answered(self):
        log = (
            "[2026-11-19 03:43:00.446] [game] [info] [GameActionMap.cpp:487] The page locked the pointer\n"
            "[2026-11-19 03:43:02.101] [game] [info] [GameMenus.cpp:323] The player answered the start-of-game "
            "question: answer 0\n"
        )
        self.assertEqual(
            gate_checks.question_answered(log), (True, "The player answered the start-of-game question: answer 0")
        )
        # The game stayed on the question: the click missed OK
        self.assertFalse(gate_checks.question_answered(log.splitlines()[0])[0])
        self.assertFalse(gate_checks.question_answered("")[0])

    def test_checklist_summary(self):
        self.assertEqual(
            gate_checks.checklist_summary(["PASS"] * 4 + ["STOP"] * 3), ("PASS: 4 of 7 items pass, 3 STOP", 0)
        )
        self.assertEqual(gate_checks.checklist_summary(["PASS", "PASS"]), ("PASS: 2 of 2 items pass", 0))
        self.assertEqual(
            gate_checks.checklist_summary(["PASS", "FAIL", "STOP"]), ("FAIL: 1 of 3 items pass, 1 FAIL, 1 STOP", 1)
        )
        self.assertEqual(gate_checks.checklist_summary(["FAIL"]), ("FAIL: 0 of 1 items pass, 1 FAIL", 1))


class PostDeployCheckTest(unittest.TestCase):
    """The post-deploy check runs signed out: no account file, no sign-in, no STOP for a missing account."""

    def test_no_account_items(self):
        import post_deploy_check

        source = open(post_deploy_check.__file__, encoding="utf-8").read()
        self.assertNotIn("test-accounts", source)
        self.assertNotIn("api/v1/sessions", source)
        self.assertFalse(hasattr(post_deploy_check, "signed_in_items"))

    def test_main_passes_with_fakes(self):
        import contextlib
        import io
        import tempfile

        import post_deploy_check as check

        check.results.clear()
        fake = types.SimpleNamespace(
            one_request=check.one_request, sentry_item=check.sentry_item, tar_version=check.tar_version
        )
        answers = {"/": (302, {"Location": "/account/login/"}, b""), "/play/openblack.wasm": (401, {}, b"")}
        check.one_request = lambda url, **_: answers[url.replace("https://site", "")]
        check.tar_version = lambda _path: "0123456789abcdef"
        check.sentry_item = lambda _since: check.item("Sentry: no new issue since the deploy", True, "none")
        out = io.StringIO()
        try:
            with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stdout(out):
                sys.argv = ["x", "--since", "2026-11-23T00:00:00Z", "--site", "https://site", "--tars", folder]
                code = check.main()
        finally:
            check.one_request, check.sentry_item, check.tar_version = (
                fake.one_request,
                fake.sentry_item,
                fake.tar_version,
            )
        text = out.getvalue()
        self.assertEqual(code, 0, text)
        self.assertNotIn("account", text.split("rollback note")[0].replace("/account/login/", ""))
        self.assertIn("PASS: 3 of 4 items pass, 1 STOP", text)  # the deploy log item has no log file


class DeployLogItemTest(unittest.TestCase):
    """The deploy log item asks for a game build id only when the deploy installs the game server."""

    SHA = "eeb5582ceebf822120016614aac3b345aef39c44"
    WEB = "web_build=20261126-232642-eeb5582ce\nevery check passed\n"
    SERVER = "server-nightly: game build id 0.1.0+eeb5582ceebf/codec45\n"

    def result(self, text):
        import post_deploy_check

        return post_deploy_check.deploy_log_result(text, self.SHA)

    def test_web_only_deploy_passes_with_no_game_build_id(self):
        name, state, detail = self.result(self.WEB)
        self.assertTrue(state, detail)
        self.assertIn("web build only", detail)

    def test_deploy_with_server_passes_with_the_game_build_id(self):
        _, state, detail = self.result(self.WEB + self.SERVER)
        self.assertTrue(state, detail)

    def test_deploy_with_server_fails_with_no_game_build_id(self):
        _, state, _ = self.result(self.WEB + "server-nightly: uploading\n")
        self.assertFalse(state)

    def test_deploy_with_server_fails_with_the_game_build_id_of_another_commit(self):
        _, state, _ = self.result(self.WEB + "server-nightly: game build id 0.1.0+993914abe000/codec45\n")
        self.assertFalse(state)

    def test_web_only_deploy_fails_when_the_workflow_did_not_pass(self):
        _, state, _ = self.result("web_build=20261126-232642-eeb5582ce\n")
        self.assertFalse(state)


class ServiceDeployLogTest(unittest.TestCase):
    """A log of the Deploy service workflow is checked for the service ref, with no game labels and no crash."""

    NEW = "d02813608a413a131a7c85dde81eecfc73ebefe6"
    OLD = "0123456789abcdef0123456789abcdef01234567"
    LOG = (
        "[Deploy service/plan] set-output:: service_sha=" + NEW + "\n"
        "[Deploy service/deploy   ]   | live_service_sha=" + OLD + "\n"
        "[Deploy service/deploy   ]   | every check passed\n[Deploy service/deploy   ] Job succeeded\n"
    )

    def test_detects_a_service_log_only(self):
        import post_deploy_check as check

        self.assertTrue(check.is_service_log(self.LOG))
        self.assertFalse(check.is_service_log("[Deploy game/deploy] web_build=20261126-232642-eeb5582ce\n"))
        self.assertFalse(check.is_service_log(None))

    def test_passes_with_the_service_ref_and_every_check_passed(self):
        import post_deploy_check as check

        _, state, detail = check.service_log_result(self.LOG, self.NEW[:9])
        self.assertTrue(state, detail)
        self.assertTrue(check.service_log_result(self.LOG)[1])

    def test_fails_for_another_ref_or_failed_checks_or_no_ref(self):
        import post_deploy_check as check

        self.assertFalse(check.service_log_result(self.LOG, self.OLD)[1])
        self.assertFalse(check.service_log_result(self.LOG.replace("every check passed", "a check failed"))[1])
        self.assertFalse(check.service_log_result(self.LOG.replace("Job succeeded", "Job failed"))[1])
        self.assertFalse(check.service_log_result("[Deploy service/plan] nothing\n")[1])

    def test_rollback_note_names_the_earlier_commit(self):
        import contextlib
        import io

        import post_deploy_check as check

        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            check.service_rollback_note(self.LOG)
            check.service_rollback_note(self.LOG.replace(self.OLD, self.NEW))
            check.service_rollback_note("[Deploy service/plan] nothing\n")
        text = out.getvalue()
        self.assertIn(self.OLD, text)
        self.assertIn("no earlier service commit", text)
        self.assertIn("names no service commit", text)

    def test_game_rollback_note_does_not_crash_without_a_commit(self):
        import contextlib
        import io

        import post_deploy_check as check

        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            check.rollback_note("E:/no/such/out", None)
        self.assertIn("no game rollback note", out.getvalue())

    def test_main_on_a_service_log_does_not_crash(self):
        import contextlib
        import io
        import tempfile

        import post_deploy_check as check

        check.results.clear()
        saved = check.one_request, check.sentry_item
        answers = {"/": (302, {"Location": "/account/login/"}, b""), "/play/openblack.wasm": (401, {}, b"")}
        check.one_request = lambda url, **_: answers[url.replace("https://site", "")]
        check.sentry_item = lambda _since: check.item("Sentry: no new issue since the deploy", True, "none")
        out = io.StringIO()
        try:
            with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stdout(out):
                log = os.path.join(folder, "act-service-live.log")
                with open(log, "w", encoding="utf-8") as handle:
                    handle.write(self.LOG)
                sys.argv = [
                    "x",
                    "--since",
                    "2026-11-30T00:00:00Z",
                    "--site",
                    "https://site",
                    "--tars",
                    os.path.join(folder, "none"),
                    "--deploy-log",
                    log,
                ]
                code = check.main()
        finally:
            check.one_request, check.sentry_item = saved
        text = out.getvalue()
        self.assertEqual(code, 0, text)
        self.assertIn("PASS: 4 of 4 items pass", text)
        self.assertIn("earlier service commit: " + self.OLD, text)


if __name__ == "__main__":
    try:
        import PIL  # noqa: F401
    except ImportError:
        print("no PIL: skip")
        sys.exit(77)
    unittest.main()
