#!/usr/bin/env python3
# Copyright (c) 2018-2026 openblack developers
#
# openblack is licensed under the GNU General Public License version 3.
"""Packs the desktop game of a shipping build into the zip that the site gives at /downloads/.

The zip has the shape that bwgame-service expects: the file openblack-<os>-<arch>.zip with the game and its libraries at
the top level, beside a file with the SHA-256 of the zip and of the program. The service writes the build.json of the
download with `web_nightly_manifest.py write --kind desktop --game-build-id <id> --program-sha256 <program_sha256>`.

The zip holds only these files of the build folder:
  Windows (--os windows): openblack.exe, crashpad_handler.exe, version.txt, and every .dll except the libraries of
  the tests.
  Linux (--os linux): openblack, crashpad_handler, version.txt, and every shared library (.so) except the libraries
  of the tests. The members keep their Unix modes, so that unzip makes the two programs executable.
It adds license.txt (the licence of openblack), THIRD-PARTY-NOTICES.txt (the licence texts of the vcpkg packages that
the build used), and source.txt (the commit of openblack and the versions of the packages). It never holds game data,
a debug file, a log, a profile folder or a tool. It refuses a build folder with no shipping game.

Symbols (Linux): the programs and the shared libraries in the zip have no symbols. The tool first copies the debug
information of each of them to <out-dir>/symbols/<name>.debug (objcopy --only-keep-debug), strips the copy that goes in
the zip, and adds a link to the debug file (objcopy --add-gnu-debuglink). Sentry and crashpad use the .debug files with
the build id of the program. The zip does not hold them, and the build folder does not change. The result file lists
them under "symbols". The option --no-strip keeps the symbols in the zip (for a folder with no binutils).

Signing: when the environment variable OPENBLACK_SIGN_COMMAND is set, the script runs it for the program and
crashpad_handler before it makes the hashes. The text "{file}" in the command becomes the path of the file. Without
the variable the program is not signed, and the result file says so ("signed": false). The script does not make the
detached signature of a Linux zip: the release pipeline makes it from the finished zip with the key of the project.

Usage: package_desktop.py --build-dir <folder with the program> --out-dir <folder> [--license <file>]
       [--vcpkg-installed <folder>] [--commit <sha>] [--os windows|linux] [--arch x64]
       [--objcopy <program>] [--strip <program>] [--no-strip]
"""

import argparse
import hashlib
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import zipfile
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class Platform:
    """The names of the files of the desktop game on one operating system."""

    program: str
    handler: str
    library: re.Pattern
    # True when the members keep their Unix modes (the programs are executable on Linux)
    unix_modes: bool
    # True when the symbols of the binaries go to separate debug files
    split_symbols: bool = False

    @property
    def signed_files(self) -> tuple[str, str]:
        return (self.program, self.handler)


PLATFORMS = {
    "windows": Platform("openblack.exe", "crashpad_handler.exe", re.compile(r"\.dll$", re.IGNORECASE), False),
    "linux": Platform("openblack", "crashpad_handler", re.compile(r"\.so(\.[0-9]+)*$"), True, True),
}
# The libraries of the tests that the build puts beside the game
TEST_LIBRARIES = re.compile(r"^(lib)?(gtest|gmock)", re.IGNORECASE)
# The folders and the kinds of file of the game data and of the developer's work. None of them goes in the zip.
GAME_DATA_FOLDERS = ("data", "scripts", "audio", "online maps", "plug ins", "profiles", "crash", "citadel")
FORBIDDEN_SUFFIXES = (
    ".pdb",
    ".ilk",
    ".log",
    ".lnd",
    ".sav",
    ".bwe",
    ".ini",
    ".exp",
    ".lib",
    ".obj",
    ".a",
    ".o",
    ".debug",
    ".dwp",
)
SIGN_ENVIRONMENT = "OPENBLACK_SIGN_COMMAND"
# A zip with the same files always has the same bytes: every member has this time
FIXED_TIME = (2026, 1, 1, 0, 0, 0)
# The Unix modes of the members of a Linux zip (a regular file, and the two programs executable)
REGULAR_FILE = 0o100000
EXECUTABLE_MODE = 0o755
FILE_MODE = 0o644
# The "made by" value of Unix in a zip header. With it, unzip on Linux uses the modes of the members.
ZIP_MADE_BY_UNIX = 3
RESULT_FORMAT = 1
SYMBOLS_FOLDER = "symbols"


def sha256_of(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def wanted_name(platform: Platform, name: str) -> bool:
    """True when the file of the build folder with this name goes in the zip of the platform."""
    if name in (platform.program, platform.handler, "version.txt"):
        return True
    return bool(platform.library.search(name)) and not TEST_LIBRARIES.match(name)


def program_files(build_dir: Path, platform: Platform) -> list[Path]:
    """The files of the build folder that go in the zip, in the order of their names. Raises when there is no game."""
    if not (build_dir / platform.program).is_file():
        raise SystemExit(f"{build_dir} has no {platform.program}: build the shipping preset of the platform first")
    entries = sorted(build_dir.iterdir(), key=lambda item: item.name.lower())
    return [entry for entry in entries if entry.is_file() and wanted_name(platform, entry.name)]


def check_members(names: list[str]) -> None:
    """Refuses a member that is game data, a debug file or in a folder. The zip is public."""
    for name in names:
        lower = name.lower()
        parts = lower.split("/")
        if len(parts) > 1 or parts[0] in GAME_DATA_FOLDERS or lower.endswith(FORBIDDEN_SUFFIXES):
            raise SystemExit(f"{name} must not go in the desktop zip")


def sign(files: list[Path], platform: Platform) -> bool:
    """Runs the signing command of the environment for the files that carry a signature. False when there is none."""
    template = os.environ.get(SIGN_ENVIRONMENT, "").strip()
    if not template:
        return False
    for path in files:
        if path.name not in platform.signed_files:
            continue
        # Not the rules of a POSIX shell, so that the backslashes of the paths of Windows stay
        parts = [part.strip('"') for part in shlex.split(template, posix=False)]
        command = [part.replace("{file}", str(path)) for part in parts]
        if subprocess.run(command, check=False).returncode != 0:
            raise SystemExit(f"the signing command failed for {path.name}")
    return True


def tool_command(text: str) -> list[str]:
    """The command of a tool option: a program name or path, and maybe some arguments (POSIX quoting)."""
    return shlex.split(text)


def run_tool(command: list[str]) -> None:
    """Runs a binutils command. Stops with the text of the command when it fails."""
    try:
        done = subprocess.run(command, check=False, capture_output=True, text=True)
    except OSError as error:
        raise SystemExit(f"cannot run {command[0]}: {error}") from error
    if done.returncode != 0:
        raise SystemExit(f"{' '.join(command)} failed: {done.stderr.strip()}")


def split_symbols(
    files: list[Path], platform: Platform, work_dir: Path, symbols_dir: Path, objcopy: str, strip: str
) -> tuple[list[Path], dict[str, dict]]:
    """Gives the files of the zip with no symbols, and writes their debug information to symbols_dir.

    The files of the build folder do not change. Libraries get --strip-unneeded and programs --strip-all. A file that
    is not a binary of the platform (version.txt) is passed on as it is.
    """
    if not platform.split_symbols:
        return files, {}
    symbols_dir.mkdir(parents=True, exist_ok=True)
    objcopy_command, strip_command = tool_command(objcopy), tool_command(strip)
    kept: list[Path] = []
    symbols: dict[str, dict] = {}
    for path in files:
        if path.name == "version.txt":
            kept.append(path)
            continue
        stripped = work_dir / path.name
        debug = symbols_dir / (path.name + ".debug")
        shutil.copyfile(path, stripped)
        run_tool([*objcopy_command, "--only-keep-debug", str(path), str(debug)])
        mode = "--strip-all" if path.name in (platform.program, platform.handler) else "--strip-unneeded"
        run_tool([*strip_command, mode, str(stripped)])
        run_tool([*objcopy_command, f"--add-gnu-debuglink={debug}", str(stripped)])
        kept.append(stripped)
        symbols[debug.name] = {"size": debug.stat().st_size, "sha256": sha256_of(debug)}
    return kept, symbols


def package_versions(vcpkg_installed: Path | None) -> dict[str, str]:
    """The version of each vcpkg package of the build, from the lists in vcpkg/info (name_version_triplet.list)."""
    if vcpkg_installed is None or not (vcpkg_installed / "vcpkg" / "info").is_dir():
        return {}
    versions = {}
    for entry in (vcpkg_installed / "vcpkg" / "info").glob("*.list"):
        pieces = entry.stem.rsplit("_", 2)
        if len(pieces) == 3:
            versions[pieces[0]] = pieces[1]
    return dict(sorted(versions.items()))


def third_party_notices(vcpkg_installed: Path | None) -> str:
    """The licence texts of the vcpkg packages, one block for each package, in the order of their names."""
    blocks = []
    if vcpkg_installed is not None:
        for share in sorted(vcpkg_installed.glob("*/share/*/copyright"), key=lambda item: item.parent.name.lower()):
            if "debug" in share.parts:
                continue
            text = share.read_text(encoding="utf-8", errors="replace").strip()
            blocks.append(f"== {share.parent.name} ==\n\n{text}\n")
    header = "The openblack desktop game uses these libraries. Each licence text follows.\n\n"
    return header + "\n".join(blocks)


def source_text(commit: str, versions: dict[str, str]) -> str:
    lines = [
        "openblack is free software under the GNU General Public License version 3.",
        "The source of this program is at https://github.com/raffclar/openblack",
        f"The commit of this program is {commit}.",
        "",
        "The libraries of this program come from vcpkg, at these versions:",
    ]
    lines += [f"  {name} {version}" for name, version in versions.items()]
    return "\n".join(lines) + "\n"


def member_mode(platform: Platform, name: str) -> int:
    """The Unix mode of a member: executable for the two programs of a platform that keeps the modes."""
    if platform.unix_modes and name in platform.signed_files:
        return EXECUTABLE_MODE
    return FILE_MODE


def add_member(archive: zipfile.ZipFile, name: str, data: bytes, platform: Platform) -> None:
    info = zipfile.ZipInfo(name, FIXED_TIME)
    info.compress_type = zipfile.ZIP_DEFLATED
    if platform.unix_modes:
        info.external_attr = (REGULAR_FILE | member_mode(platform, name)) << 16
        # The system that runs the script must not change the bytes of the zip
        info.create_system = ZIP_MADE_BY_UNIX
    else:
        info.external_attr = FILE_MODE << 16
    archive.writestr(info, data, compresslevel=9)


def build_zip(files: list[Path], extra: dict[str, bytes], out_path: Path, platform: Platform) -> dict[str, dict]:
    """Writes the zip and gives the size and the SHA-256 of each member."""
    members = {path.name: path.read_bytes() for path in files}
    members.update(extra)
    check_members(list(members))
    with zipfile.ZipFile(out_path, "w") as archive:
        for name in sorted(members, key=str.lower):
            add_member(archive, name, members[name], platform)
    return {
        name: {"size": len(members[name]), "sha256": hashlib.sha256(members[name]).hexdigest()}
        for name in sorted(members, key=str.lower)
    }


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build-dir", required=True, type=Path)
    parser.add_argument("--out-dir", required=True, type=Path)
    parser.add_argument("--license", type=Path, default=Path(__file__).resolve().parents[2] / "license")
    parser.add_argument("--vcpkg-installed", type=Path)
    parser.add_argument("--commit", default="")
    parser.add_argument("--os", default="windows", choices=sorted(PLATFORMS))
    parser.add_argument("--arch", default="x64")
    parser.add_argument("--objcopy", default="objcopy", help="the objcopy program (Linux)")
    parser.add_argument("--strip", default="strip", help="the strip program (Linux)")
    parser.add_argument("--no-strip", action="store_true", help="keep the symbols in the zip (Linux)")
    args = parser.parse_args(argv)

    platform = PLATFORMS[args.os]
    files = program_files(args.build_dir, platform)
    commit = args.commit
    if not commit and (args.build_dir / "version.txt").is_file():
        commit = (args.build_dir / "version.txt").read_text(encoding="utf-8").split()[0]
    if not re.fullmatch(r"[0-9a-f]{7,40}", commit or ""):
        raise SystemExit("give the commit of the build with --commit, or put it in version.txt")
    args.out_dir.mkdir(parents=True, exist_ok=True)
    if platform.split_symbols and not args.no_strip:
        for tool in (args.objcopy, args.strip):
            if shutil.which(tool_command(tool)[0]) is None:
                raise SystemExit(f"{tool_command(tool)[0]} is not installed: install binutils, or use --no-strip")
    zip_name = f"openblack-{args.os}-{args.arch}.zip"
    zip_path = args.out_dir / zip_name
    symbols_dir = args.out_dir / SYMBOLS_FOLDER
    if symbols_dir.is_dir():
        shutil.rmtree(symbols_dir)
    with tempfile.TemporaryDirectory(dir=args.out_dir) as work:
        symbols: dict[str, dict] = {}
        if not args.no_strip:
            files, symbols = split_symbols(files, platform, Path(work), symbols_dir, args.objcopy, args.strip)
        signed = sign(files, platform)
        extra = {
            "license.txt": args.license.read_bytes(),
            "THIRD-PARTY-NOTICES.txt": third_party_notices(args.vcpkg_installed).encode("utf-8"),
            "source.txt": source_text(commit, package_versions(args.vcpkg_installed)).encode("utf-8"),
        }
        members = build_zip(files, extra, zip_path, platform)
    zip_sha = sha256_of(zip_path)
    (args.out_dir / (zip_name + ".sha256")).write_text(f"{zip_sha}  {zip_name}\n", encoding="utf-8")
    result = {
        "format": RESULT_FORMAT,
        "os": args.os,
        "arch": args.arch,
        "openblack_commit": commit,
        "signed": signed,
        "zip": zip_name,
        "zip_size": zip_path.stat().st_size,
        "zip_sha256": zip_sha,
        "program": platform.program,
        "program_sha256": members[platform.program]["sha256"],
        "files": members,
        "symbols": symbols,
    }
    (args.out_dir / "desktop-package.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"{zip_name} {zip_sha}")
    print(f"program_sha256 {result['program_sha256']}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
