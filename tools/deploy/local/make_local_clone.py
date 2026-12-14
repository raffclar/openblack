"""Make a ready local-act deploy clone of bwgame-service in one step.

Usage:
  uv run python tools/deploy/local/make_local_clone.py <ref> <new-folder-name> [--url URL] [--worktrees FOLDER]

  ref          branch, tag or commit of raffclar/bwgame-service (service master: "master")
  folder name  a new folder under the worktrees folder (paths.worktrees of .claude/openblack.local.json, or
               --worktrees); the script refuses when it exists

  Run git with SSH_AUTH_SOCK unset: env -u SSH_AUTH_SOCK uv run python tools/deploy/local/make_local_clone.py ...

What it does:
  1. clones the service at the ref into the new folder (detached HEAD at the ref);
  2. writes .actrc (no secret in it: image map, actor, no pull) and makes
     .github/workflows/deploy-game-local.yml FROM the clone's own deploy-game.yml, so it has the same steps (the helper
     refresh step included); only the artifact source and what act cannot run change;
  3. applies the local act changes to build-game.yml, deploy-game.yml and test-site.yml by rules; a rule that finds
     nothing to change stops the script with the rule name;
  4. prints git status and a diff summary.

Nothing is committed. The secrets file is made by run.sh, not here.
"""

import argparse
import re
import subprocess
import sys
from pathlib import Path

# The service repository is private: clone it over SSH
SERVICE_URL = "git@github.com:raffclar/bwgame-service.git"

ACTRC = "-P ubuntu-24.04=catthehacker/ubuntu:act-24.04\n--actor raffclar\n--pull=false\n"


class RuleError(Exception):
    pass


def fail(rule, why):
    raise RuleError(f"RULE FAILED [{rule}]: {why}")


def read_lf(path):
    raw = path.read_bytes().decode("utf-8")
    crlf = "\r\n" in raw
    return raw.replace("\r\n", "\n"), crlf


def write_eol(path, text, crlf):
    if crlf:
        text = text.replace("\n", "\r\n")
    path.write_bytes(text.encode("utf-8"))


def sub_once(rule, text, pattern, repl, flags=0):
    new, n = re.subn(pattern, lambda m: repl, text, count=1, flags=flags)
    if n != 1:
        fail(rule, f"pattern found nothing: {pattern[:70]!r}")
    return new


def replace_once(rule, text, old, new):
    if old not in text:
        fail(rule, f"text found nothing: {old[:70]!r}")
    return text.replace(old, new, 1)


def find_block(rule, lines, start_re, start_indent, keep_comments=True):
    """Return (first, last_exclusive) of a block that starts at the line matching start_re.

    The block runs while lines are blank or indented deeper than start_indent. Comment lines right before the start line
    (same indent) belong to the block when keep_comments is true. Trailing blank lines are not part of it.
    """
    idx = [i for i, ln in enumerate(lines) if re.match(start_re, ln)]
    if len(idx) != 1:
        fail(rule, f"{len(idx)} lines match {start_re!r} (need exactly 1)")
    first = idx[0]
    pad = " " * start_indent
    while keep_comments and first > 0 and lines[first - 1].startswith(pad + "#"):
        first -= 1
    last = idx[0] + 1
    while last < len(lines) and (lines[last].strip() == "" or lines[last].startswith(pad + " ")):
        last += 1
    while lines[last - 1].strip() == "":
        last -= 1
    return first, last


def remove_block(rule, text, start_re, indent, insert=None, keep_comments=True):
    lines = text.split("\n")
    first, last = find_block(rule, lines, start_re, indent, keep_comments)
    new = [] if insert is None else insert.rstrip("\n").split("\n")
    lines[first:last] = new
    return "\n".join(lines)


def split_steps(lines, step_indent):
    """Return a list of (first, last_exclusive) for the steps that start with '<indent>- '."""
    pad = " " * step_indent
    starts = [i for i, ln in enumerate(lines) if ln.startswith(pad + "- ")]
    out = []
    for n, s in enumerate(starts):
        e = starts[n + 1] if n + 1 < len(starts) else len(lines)
        # a step ends before blank lines and comments that belong to the next step
        while e > s + 1 and (lines[e - 1].strip() == "" or lines[e - 1].startswith(pad + "#")):
            e -= 1
        out.append((s, e))
    return out


# ---------------------------------------------------------------- build-game.yml


def adapt_build_game(path):
    s, crlf = read_lf(path)

    s = replace_once(
        "apt packages",
        s,
        "--no-install-recommends ninja-build",
        "--no-install-recommends cmake build-essential curl zip unzip tar git python3 python3-venv "
        "brotli rclone ninja-build",
    )

    s = replace_once(
        "compile jobs",
        s,
        "BW_BUILD_JOBS: ${{ inputs.kind == 'server' && '2' || '' }}",
        "BW_BUILD_JOBS: ${{ inputs.kind == 'server' && '2' || '3' }}",
    )

    s = remove_block(
        "remove the Add swap step",
        s,
        r"^      - name: Add swap\s*$",
        6,
        insert="      # LOCAL ADAPTATION: the swap step is removed; the Docker VM has 30 GB of memory",
    )

    # upload-artifact steps: the debug file and the build.tar go to the host folder /out
    lines = s.split("\n")
    steps = [(a, b) for a, b in split_steps(lines, 6) if any("actions/upload-artifact" in x for x in lines[a:b])]
    if not steps:
        fail("upload-artifact to /out", "no upload-artifact step found")
    for a, b in reversed(steps):
        block = "\n".join(lines[a:b])
        name = re.search(r"^      - name: (.*)$", block, re.M)
        cond = re.search(r"^        if: (.*)$", block, re.M)
        if "openblack.debug.wasm" in block:
            new = [
                "      # LOCAL ADAPTATION: act's artifact server does not take upload-artifact v7; keep the debug file "
                "on the host",
                f"      - name: {name.group(1) if name else 'Keep the debug file of the web build'}",
            ]
            if cond:
                new.append(f"        if: {cond.group(1)}")
            new += [
                "        run: |",
                "          mkdir -p /out",
                "          cp \"$BW_WORK_DIR/web-debug/openblack.debug.wasm\" /out/web-openblack.debug.wasm",
            ]
        elif "build.tar" in block:
            new = [
                "      # LOCAL ADAPTATION: act's artifact server does not take upload-artifact v7; keep the build.tar "
                "on the host",
                "      - name: Keep the build",
                "        run: |",
                "          mkdir -p /out",
                "          cp \"$RUNNER_TEMP/build.tar\" \"/out/${{ inputs.kind }}-build.tar\"",
                "          ls -l /out",
            ]
        else:
            fail("upload-artifact to /out", "an upload-artifact step uploads neither the debug file nor build.tar")
        # the comment lines right before the step stay with it; drop one that is a LOCAL note from an older run
        lines[a:b] = new
    s = "\n".join(lines)
    if "actions/upload-artifact" in s:
        fail("upload-artifact to /out", "an upload-artifact step is left")

    write_eol(path, s, crlf)


# ---------------------------------------------------------------- test-site.yml


def adapt_test_site(path):
    s, crlf = read_lf(path)
    pat = r"( *)docker run --rm --init \\\n(?: *--mount[^\n]*\\\n)+ *bwgame-site-test:1\n"
    m = re.search(pat, s)
    if not m:
        fail("test-site copy in and out", "no 'docker run --rm --init ... bwgame-site-test:1' command found")
    i = m.group(1)
    new = (
        f"{i}# LOCAL ADAPTATION: act's container cannot bind mount its own folders into the host daemon, so copy in and out\n"
        f"{i}docker rm -f bwgame-site-test-run >/dev/null 2>&1 || true\n"
        f"{i}docker create --name bwgame-site-test-run --init bwgame-site-test:1\n"
        f"{i}docker cp \"$RUNNER_TEMP/site/.\" bwgame-site-test-run:/src\n"
        f"{i}docker start -a bwgame-site-test-run\n"
        f"{i}docker rm -f bwgame-site-test-run\n"
    )
    s = s[: m.start()] + new + s[m.end() :]
    write_eol(path, s, crlf)


# ---------------------------------------------------------------- deploy-game.yml and deploy-game-local.yml

IF_BUILD = re.compile(r"^    if: needs\.plan\.outputs\.build_(web|server) == 'true'\n", re.M)


def adapt_deploy_game_in_place(path):
    """deploy-game.yml itself: the build jobs always run (the local deploy job runs alone, -j deploy)."""
    s, crlf = read_lf(path)
    s, n = IF_BUILD.subn("", s)
    if n != 2:
        fail("deploy-game.yml build job conditions", f"removed {n} 'if: build_web/build_server' lines (need 2)")
    write_eol(path, s, crlf)


def make_deploy_game_local(src_text):
    s = src_text

    s = sub_once("local name", s, r"^name: Deploy game$", "name: Deploy game local", re.M)

    # build jobs: no condition, no secrets (the act build runs are separate and take the secret file)
    s, n = IF_BUILD.subn("", s)
    if n != 2:
        fail("local: build job conditions", f"removed {n} lines (need 2)")
    for job in ("build-web", "build-server"):
        s = _drop_job_secrets(s, job)

    # the desktop build job is not made by the local deploy
    s = remove_block("local: remove the build-desktop job", s, r"^  build-desktop:\s*$", 2)
    s = s.replace("\n\n\n", "\n\n")

    # deploy job needs and condition
    lines = s.split("\n")
    first, last = find_block("local: deploy job needs", lines, r"^  deploy:\s*$", 2, keep_comments=False)
    block = "\n".join(lines[first:last])
    block = sub_once("local: deploy needs", block, r"    needs: \[[^\]\n]*\]\n", "    needs: [plan, test-site]\n")
    block = sub_once(
        "local: deploy if",
        block,
        r"    if: >-\n(?:      [^\n]*\n)+",
        "    if: needs.plan.result == 'success' && needs.test-site.result == 'success'\n",
    )
    lines[first:last] = block.rstrip("\n").split("\n")
    s = "\n".join(lines)

    # the download-artifact steps become one copy from the host folder /out
    lines = s.split("\n")
    steps = [(a, b) for a, b in split_steps(lines, 6) if any("actions/download-artifact" in x for x in lines[a:b])]
    if not steps:
        fail("local: download-artifact to /out", "no download-artifact step found")
    host = [
        "      # LOCAL DEPLOY: the builds come from the host folder /out (made by act build-game runs of the "
        "openblack_ref input)",
        "      - name: Take the builds from the host",
        "        run: |",
        "          mkdir -p \"$RUNNER_TEMP/web\" \"$RUNNER_TEMP/server\"",
        "          cp /out/web-build.tar \"$RUNNER_TEMP/web/build.tar\"",
        "          cp /out/server-build.tar \"$RUNNER_TEMP/server/build.tar\"",
    ]
    for k, (a, b) in enumerate(reversed(steps)):
        # drop the blank line that follows a removed step, if the next kept line is blank too
        lines[a:b] = host if k == len(steps) - 1 else []
    s = "\n".join(lines)
    s = re.sub(r"\n(?:[ ]*\n){2,}", "\n\n", s)

    # the sha of both builds is the openblack_ref input
    s = replace_once(
        "local: WEB_SHA",
        s,
        "WEB_SHA: ${{ needs.build-web.outputs.openblack_sha }}",
        "WEB_SHA: ${{ inputs.openblack_ref }}",
    )
    s = replace_once(
        "local: SERVER_SHA",
        s,
        "SERVER_SHA: ${{ needs.build-server.outputs.openblack_sha }}",
        "SERVER_SHA: ${{ inputs.openblack_ref }}",
    )

    # the desktop publish steps need the desktop build
    s = remove_block(
        "local: remove the Publish the desktop build step", s, r"^      - name: Publish the desktop build\s*$", 6
    )
    s = remove_block(
        "local: remove the Warn about the desktop build step", s, r"^      - name: Warn about the desktop build\s*$", 6
    )
    s = re.sub(r"\n(?:[ ]*\n){2,}", "\n\n", s)

    # the Sentry step takes the debug file from the host folder
    def sentry(block):
        block = sub_once("local: Sentry condition", block, r"        if: [^\n]*\n", "        if: env.WEB == 'true'\n")
        block = replace_once("local: Sentry org", block, "${{ vars.SENTRY_ORG || 'zanidrak' }}", "zanidrak")
        block = replace_once("local: Sentry project", block, "${{ vars.SENTRY_PROJECT || 'openblack' }}", "openblack")
        block = sub_once(
            "local: Sentry debug file",
            block,
            r'        run: sh service/scripts/sentry-debug-upload.sh [^\n]*',
            "        run: sh service/scripts/sentry-debug-upload.sh /out/web-openblack.debug.wasm",
        )
        return block

    lines = s.split("\n")
    first, last = find_block(
        "local: Sentry step",
        lines,
        r"^      - name: Give the debug file of the web build to Sentry\s*$",
        6,
        keep_comments=False,
    )
    lines[first:last] = sentry("\n".join(lines[first:last])).split("\n")
    # the comment above the step
    ci = first
    while ci > 0 and lines[ci - 1].startswith("      #"):
        ci -= 1
    lines[ci:first] = [
        "      # LOCAL DEPLOY: the upstream step \"Give the debug file of the web build to Sentry\". The debug file "
        "comes from",
        "      # the host folder /out (made by the act build-web run). A failure here never fails the deploy.",
    ]
    s = "\n".join(lines)

    # nothing may still point at a job the local file does not have
    for ref in ("needs.build-web", "needs.build-server", "needs.build-desktop", "download-artifact"):
        if ref in s:
            fail("local: leftover reference", f"'{ref}' is still in the local file")
    return s


def _drop_job_secrets(s, job):
    lines = s.split("\n")
    first, last = find_block(f"local: {job} secrets", lines, rf"^  {job}:\s*$", 2, keep_comments=False)
    block = lines[first:last]
    out = []
    i = 0
    found = False
    while i < len(block):
        if block[i] == "    secrets:":
            found = True
            i += 1
            while i < len(block) and block[i].startswith("      "):
                i += 1
            continue
        out.append(block[i])
        i += 1
    if not found:
        fail(f"local: {job} secrets", "no 'secrets:' block in the job")
    lines[first:last] = out
    return "\n".join(lines)


# ---------------------------------------------------------------- main


def git(*args, cwd=None):
    r = subprocess.run(["git", *args], cwd=cwd, stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit(f"git {' '.join(args)} failed: {r.stderr.strip()}")
    return r.stdout


def worktrees_setting():
    """paths.worktrees of the settings (.claude/obconfig.py), or None"""
    sys.path.insert(0, str(Path(__file__).resolve().parents[3] / ".claude"))
    import obconfig

    config, _ = obconfig.load()
    return obconfig.lookup(config, "paths.worktrees")


def main():
    ap = argparse.ArgumentParser(description="Make a ready local-act deploy clone of bwgame-service.")
    ap.add_argument("ref")
    ap.add_argument("name")
    ap.add_argument("--url", default=SERVICE_URL)
    ap.add_argument("--worktrees", help="the folder of the new clone (default: paths.worktrees of the settings)")
    a = ap.parse_args()

    if "/" in a.name or "\\" in a.name or a.name in ("", ".", ".."):
        raise SystemExit("the folder name must be a plain name")
    worktrees = a.worktrees or worktrees_setting()
    if not worktrees or not Path(worktrees).is_dir():
        raise SystemExit(f"no worktrees folder ({worktrees!r}): set paths.worktrees or give --worktrees")
    dest = Path(worktrees) / a.name
    if dest.exists():
        raise SystemExit(f"refused: {dest} exists")

    subprocess.run(["git", "clone", "--no-checkout", a.url, str(dest)], check=True, stdin=subprocess.DEVNULL)
    git("checkout", "--detach", a.ref, cwd=dest)
    print("clone at", git("rev-parse", "HEAD", cwd=dest).strip())

    wf = dest / ".github/workflows"
    try:
        (dest / ".actrc").write_text(ACTRC, encoding="utf-8", newline="\n")
        up, _ = read_lf(wf / "deploy-game.yml")
        local = make_deploy_game_local(up)
        (wf / "deploy-game-local.yml").write_bytes(local.encode("utf-8"))
        adapt_build_game(wf / "build-game.yml")
        adapt_deploy_game_in_place(wf / "deploy-game.yml")
        adapt_test_site(wf / "test-site.yml")
    except RuleError as e:
        print(e, file=sys.stderr)
        print(f"The clone {dest} is left half-changed; remove it and fix the rule.", file=sys.stderr)
        raise SystemExit(2)

    print(git("status", "--short", cwd=dest))
    print(git("diff", "--stat", cwd=dest))
    print("deploy-game-local.yml steps:", ", ".join(re.findall(r"^      - name: (.*)$", local, re.M)))


if __name__ == "__main__":
    main()
