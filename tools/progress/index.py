#!/usr/bin/env python3
"""Write a progress index of the progress folder to a new file, for a check against progress/INDEX.md.

This index also counts "blocked" rows, and its percentages go down ("floor": 99% until all rows are done) or to the
nearest value ("round"). The progress folder is paths.progress of .claude/openblack.local.json (see
.claude/obconfig.py). The environment variable OB_PROGRESS_ROOT replaces it.

usage: uv run python tools/progress/index.py [floor|round] <out file>

Never give a file of the progress folder as the out file.
"""

import os
import re
import sys
from pathlib import Path

STATUS_ROW = re.compile(r"^\|[^|]*\|\s*(done|partial|todo|n/a|blocked)\b")


def progress_root():
    """The progress folder from the environment or from the settings, with a slash at the end"""
    root = os.environ.get("OB_PROGRESS_ROOT")
    if not root:
        sys.path.insert(0, str(Path(__file__).resolve().parents[2] / ".claude"))
        import obconfig

        config, _ = obconfig.load()
        root = obconfig.lookup(config, "paths.progress")
    if not root or not os.path.isdir(root):
        sys.exit(f"index: no progress folder ({root!r}): set paths.progress in .claude/openblack.local.json")
    return root.replace("\\", "/").rstrip("/") + "/"


def count(path):
    t = open(path, encoding="utf-8").read()
    m = re.search(r"^# (.+)$", t, re.M)
    title = m.group(1).strip() if m else "None"
    c = {"done": 0, "partial": 0, "todo": 0, "n/a": 0, "blocked": 0}
    for line in t.splitlines():
        mm = STATUS_ROW.match(line)
        if mm:
            c[mm.group(1)] += 1
    return title, c


def score(c):
    rows = sum(c.values())
    scored = rows - c["n/a"]
    return None if scored == 0 else (c["done"] + c["partial"] / 2) / scored


def total(entries):
    c = {"done": 0, "partial": 0, "todo": 0, "n/a": 0, "blocked": 0}
    for _, _, fc in entries:
        for k in c:
            c[k] += fc[k]
    return c


def pct(s):
    return "" if s is None else f"{int(s * 100 + 0.5) if s < 1 else 100}%"


def pctf(s):
    if s is None:
        return "0%"
    v = s * 100
    return f"{min(int(v), 99) if s < 1 else 100}%"


def rp(sc):
    return 0 if sc is None else (100 if sc >= 1 else int(sc * 100 + 0.5))


def main(mode, out_path):
    root = progress_root()
    domains = {}
    for d in sorted(os.listdir(root)):
        full = root + d
        if not os.path.isdir(full):
            continue
        files = []
        for base, dirs, names in os.walk(full):
            dirs.sort()
            for n in sorted(names):
                if n.endswith(".md"):
                    files.append(os.path.relpath(os.path.join(base, n), full).replace("\\", "/"))
        if files:
            domains[d] = [(f,) + count(full + "/" + f) for f in files]
    fmt = pctf if mode == "floor" else pct
    allc = total([e for v in domains.values() for e in v])
    order = sorted(domains, key=lambda d: (-rp(score(total(domains[d]))), d))
    out = [
        "# Progress index",
        "",
        "Every domain and feature file, with its score (done = 1, partial = ½, todo = 0, n/a left out). Generated from "
        "the files' own rows; regenerate after editing.",
        "",
    ]
    nfiles = sum(len(v) for v in domains.values())
    out.append(
        f"**Overall: {allc['done']} done, {allc['partial']} partial, {allc['todo']} todo, {allc['n/a']} n/a across "
        f"{sum(allc.values())} rows in {nfiles} files — {fmt(score(allc))}**"
    )
    out += ["", "| Domain | Files | Rows | Score |", "|---|---|---|---|"]
    for d in order:
        c = total(domains[d])
        out.append(f"| [{d}]({d}/) | {len(domains[d])} | {sum(c.values())} | {fmt(score(c)) or '0%'} |")
    for d in sorted(domains):
        c = total(domains[d])
        out += [
            "",
            f"## [{d}]({d}/) — {fmt(score(c)) or '0%'}",
            "",
            "| File | Rows | Done | Partial | Todo | n/a | Score |",
            "|---|---|---|---|---|---|---|",
        ]
        for f, title, fc in sorted(domains[d], key=lambda e: ("/" in e[0], e[0])):
            s = score(fc)
            out.append(
                f"| [{title}]({d}/{f}) | {sum(fc.values())} | {fc['done']} | {fc['partial']} | {fc['todo']} | "
                f"{fc['n/a']} | {'' if s is None else fmt(s)} |"
            )
    with open(out_path, "w", encoding="utf-8", newline="") as handle:
        handle.write("\n".join(out) + "\n")


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] not in ("floor", "round"):
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
