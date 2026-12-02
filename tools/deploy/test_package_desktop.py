# Copyright (c) 2018-2026 openblack developers
#
# openblack is licensed under the GNU General Public License version 3.
"""Tests of package_desktop.py. The build folder is a fake folder with small files: no game data is read."""
import hashlib
import json
import os
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import package_desktop  # noqa: E402

COMMIT = "3ec0e5848" + "0" * 31


def fake_build(root: Path) -> Path:
    build = root / "build"
    build.mkdir()
    for name, data in {
        "openblack.exe": b"program",
        "crashpad_handler.exe": b"handler",
        "version.txt": COMMIT.encode() + b"\n",
        "SDL2.dll": b"sdl",
        "gtest.dll": b"test",
        "openblack.pdb": b"debug",
        "openblack.log": b"log",
        "imgui.ini": b"ini",
        "openblack-server.exe": b"server",
    }.items():
        (build / name).write_bytes(data)
    (build / "Profiles").mkdir()
    (build / "Profiles" / "player.dat").write_bytes(b"profile")
    return build


def fake_vcpkg(root: Path) -> Path:
    installed = root / "vcpkg_installed"
    (installed / "x64-windows" / "share" / "sdl2").mkdir(parents=True)
    (installed / "x64-windows" / "share" / "sdl2" / "copyright").write_text("zlib licence", encoding="utf-8")
    (installed / "x64-windows" / "debug" / "share" / "sdl2").mkdir(parents=True)
    (installed / "x64-windows" / "debug" / "share" / "sdl2" / "copyright").write_text("debug copy", encoding="utf-8")
    (installed / "vcpkg" / "info").mkdir(parents=True)
    (installed / "vcpkg" / "info" / "sdl2_2.30.0#1_x64-windows.list").write_text("", encoding="utf-8")
    return installed


class PackageDesktopTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.licence = self.root / "license"
        self.licence.write_text("GPL text", encoding="utf-8")
        os.environ.pop(package_desktop.SIGN_ENVIRONMENT, None)

    def tearDown(self):
        self.temp.cleanup()

    def run_tool(self, build, *extra):
        out = self.root / "out"
        code = package_desktop.main(["--build-dir", str(build), "--out-dir", str(out), "--license", str(self.licence),
                                     *extra])
        return code, out

    def test_the_zip_holds_the_game_and_the_notices_only(self):
        code, out = self.run_tool(fake_build(self.root), "--vcpkg-installed", str(fake_vcpkg(self.root)))
        self.assertEqual(code, 0)
        with zipfile.ZipFile(out / "openblack-windows-x64.zip") as archive:
            self.assertEqual(sorted(archive.namelist(), key=str.lower), [
                "crashpad_handler.exe", "license.txt", "openblack.exe", "SDL2.dll", "source.txt",
                "THIRD-PARTY-NOTICES.txt", "version.txt"])
            self.assertIn("zlib licence", archive.read("THIRD-PARTY-NOTICES.txt").decode())
            self.assertNotIn("debug copy", archive.read("THIRD-PARTY-NOTICES.txt").decode())
            source = archive.read("source.txt").decode()
            self.assertIn(COMMIT, source)
            self.assertIn("sdl2 2.30.0#1", source)

    def test_the_result_has_the_hash_of_the_zip_and_of_the_program(self):
        code, out = self.run_tool(fake_build(self.root))
        self.assertEqual(code, 0)
        result = json.loads((out / "desktop-package.json").read_text(encoding="utf-8"))
        zip_bytes = (out / "openblack-windows-x64.zip").read_bytes()
        self.assertEqual(result["zip_sha256"], hashlib.sha256(zip_bytes).hexdigest())
        self.assertEqual(result["program_sha256"], hashlib.sha256(b"program").hexdigest())
        self.assertEqual(result["openblack_commit"], COMMIT)
        self.assertFalse(result["signed"])
        line = (out / "openblack-windows-x64.zip.sha256").read_text(encoding="utf-8")
        self.assertEqual(line, f"{result['zip_sha256']}  openblack-windows-x64.zip\n")

    def test_two_runs_give_the_same_zip(self):
        build = fake_build(self.root)
        _, out = self.run_tool(build)
        first = (out / "openblack-windows-x64.zip").read_bytes()
        self.run_tool(build)
        self.assertEqual(first, (out / "openblack-windows-x64.zip").read_bytes())

    def test_a_folder_with_no_game_is_refused(self):
        empty = self.root / "empty"
        empty.mkdir()
        with self.assertRaises(SystemExit):
            self.run_tool(empty)

    def test_game_data_and_debug_files_are_refused(self):
        for name in ("Data/Landscape/Land1.lnd", "openblack.pdb", "Profiles/a.dat", "audio"):
            with self.assertRaises(SystemExit):
                package_desktop.check_members([name])
        package_desktop.check_members(["openblack.exe", "SDL2.dll", "version.txt"])

    def test_a_commit_that_is_not_hex_is_refused(self):
        with self.assertRaises(SystemExit):
            self.run_tool(fake_build(self.root), "--commit", "not-a-commit")

    def test_the_signing_command_runs_for_the_program_and_the_result_says_so(self):
        build = fake_build(self.root)
        marker = self.root / "signed.txt"
        script = self.root / "sign.py"
        script.write_text("import sys\nopen(sys.argv[2], 'a').write(sys.argv[1] + ' ')\n", encoding="utf-8")
        os.environ[package_desktop.SIGN_ENVIRONMENT] = f'"{sys.executable}" "{script}" {{file}} "{marker}"'
        try:
            _, out = self.run_tool(build)
        finally:
            os.environ.pop(package_desktop.SIGN_ENVIRONMENT, None)
        names = sorted(Path(line).name for line in marker.read_text(encoding="utf-8").split(" ")[:-1])
        self.assertEqual(names, ["crashpad_handler.exe", "openblack.exe"])
        self.assertTrue(json.loads((out / "desktop-package.json").read_text(encoding="utf-8"))["signed"])


def fake_linux_build(root: Path) -> Path:
    build = root / "linux-build"
    build.mkdir()
    for name, data in {
        "openblack": b"linux program",
        "crashpad_handler": b"linux handler",
        "version.txt": COMMIT.encode() + b"\n",
        "libopenal.so.1": b"openal",
        "libSDL2-2.0.so": b"sdl",
        "libgtest.so": b"test",
        "libbgfx.a": b"static",
        "openblack.debug": b"debug",
        "openblack-server": b"server",
        "openblack.log": b"log",
    }.items():
        (build / name).write_bytes(data)
    (build / "Profiles").mkdir()
    return build


class PackageDesktopLinuxTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.licence = self.root / "license"
        self.licence.write_text("GPL text", encoding="utf-8")
        os.environ.pop(package_desktop.SIGN_ENVIRONMENT, None)

    def tearDown(self):
        self.temp.cleanup()

    def run_tool(self, build, *extra):
        out = self.root / "out"
        code = package_desktop.main(["--build-dir", str(build), "--out-dir", str(out), "--license", str(self.licence),
                                     "--os", "linux", *extra])
        return code, out

    def test_the_linux_zip_holds_the_program_the_handler_and_the_shared_libraries_only(self):
        code, out = self.run_tool(fake_linux_build(self.root))
        self.assertEqual(code, 0)
        with zipfile.ZipFile(out / "openblack-linux-x64.zip") as archive:
            self.assertEqual(sorted(archive.namelist(), key=str.lower), [
                "crashpad_handler", "libopenal.so.1", "libSDL2-2.0.so", "license.txt", "openblack", "source.txt",
                "THIRD-PARTY-NOTICES.txt", "version.txt"])

    def test_the_linux_programs_are_executable_and_the_other_files_are_not(self):
        _, out = self.run_tool(fake_linux_build(self.root))
        with zipfile.ZipFile(out / "openblack-linux-x64.zip") as archive:
            modes = {info.filename: (info.create_system, info.external_attr >> 16) for info in archive.infolist()}
        self.assertEqual(modes["openblack"], (3, 0o100755))
        self.assertEqual(modes["crashpad_handler"], (3, 0o100755))
        self.assertEqual(modes["libopenal.so.1"], (3, 0o100644))
        self.assertEqual(modes["license.txt"], (3, 0o100644))

    def test_the_linux_result_has_the_hash_of_the_linux_program(self):
        _, out = self.run_tool(fake_linux_build(self.root))
        result = json.loads((out / "desktop-package.json").read_text(encoding="utf-8"))
        self.assertEqual(result["os"], "linux")
        self.assertEqual(result["program"], "openblack")
        self.assertEqual(result["program_sha256"], hashlib.sha256(b"linux program").hexdigest())
        zip_bytes = (out / "openblack-linux-x64.zip").read_bytes()
        self.assertEqual(result["zip_sha256"], hashlib.sha256(zip_bytes).hexdigest())
        line = (out / "openblack-linux-x64.zip.sha256").read_text(encoding="utf-8")
        self.assertEqual(line, f"{result['zip_sha256']}  openblack-linux-x64.zip\n")

    def test_two_linux_runs_give_the_same_zip(self):
        build = fake_linux_build(self.root)
        _, out = self.run_tool(build)
        first = (out / "openblack-linux-x64.zip").read_bytes()
        self.run_tool(build)
        self.assertEqual(first, (out / "openblack-linux-x64.zip").read_bytes())

    def test_a_linux_folder_with_only_the_windows_program_is_refused(self):
        with self.assertRaises(SystemExit):
            self.run_tool(fake_build(self.root))

    def test_the_file_list_of_each_platform(self):
        linux = package_desktop.PLATFORMS["linux"]
        windows = package_desktop.PLATFORMS["windows"]
        self.assertTrue(package_desktop.wanted_name(linux, "libz.so.1.3"))
        self.assertFalse(package_desktop.wanted_name(linux, "libgmock.so"))
        self.assertFalse(package_desktop.wanted_name(linux, "openblack.exe"))
        self.assertFalse(package_desktop.wanted_name(linux, "libbgfx.a"))
        self.assertTrue(package_desktop.wanted_name(windows, "SDL2.dll"))
        self.assertFalse(package_desktop.wanted_name(windows, "libz.so.1"))
        self.assertFalse(package_desktop.wanted_name(windows, "openblack"))


if __name__ == "__main__":
    unittest.main()
