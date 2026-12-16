#!/usr/bin/env python3
"""Make progress/INDEX.md again from the rows of the feature files.

Each folder in the progress folder is one domain. Each Markdown file in a domain is one feature file. A table row with
the status done, partial, todo or n/a in its second cell counts. The score of a file or a domain is
(done + partial / 2) / (done + partial + todo), and n/a rows do not count.

The total is the total of the base game. The domain creature_isle is of Creature Isle: it has a line and a score of its
own and a part for each of its folders (they mirror the folders of the base game). It does not count in the total
(progress_games.py).

usage: uv run python tools/progress/progress_index_regen.py <progress folder>

The script writes <progress folder>/INDEX.md and prints the totals.
"""

import os
import sys

from progress_games import OTHER_GAMES, base_domains, folder_parts, other_domains

STATUSES = ("done", "partial", "todo", "n/a")
HEAD = ["| File | Rows | Done | Partial | Todo | n/a | Score |", "|---|---|---|---|---|---|---|"]


def count(path):
    """The title and the status counts of one feature file"""
    counts = dict.fromkeys(STATUSES, 0)
    title = None
    for line in open(path, encoding="utf-8").read().splitlines():
        if title is None and line.startswith("# "):
            title = line[2:].strip()
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if len(cells) >= 3 and cells[1] in counts:
            counts[cells[1]] += 1
    return title, counts


def score(c):
    total = c["done"] + c["partial"] + c["todo"]
    return round(100 * (c["done"] + 0.5 * c["partial"]) / total) if total else 0


def pct(c):
    return f"{score(c)}%" if c["done"] + c["partial"] + c["todo"] else ""


def total(entries):
    c = dict.fromkeys(STATUSES, 0)
    for _, _, fc in entries:
        for k in c:
            c[k] += fc[k]
    return c


def other_game_lines(domains):
    """The line of each domain of another game, and an empty line after it"""
    lines = []
    for d, files in other_domains(domains).items():
        c = total(files)
        lines += [
            f"**{OTHER_GAMES[d]}, not in the total of the base game: [{d}]({d}/), {c['done']} done, "
            f"{c['partial']} partial, {c['todo']} todo, {c['n/a']} n/a across {sum(c.values())} rows in "
            f"{len(files)} files — {score(c)}%**",
            "",
        ]
    return lines


def main(root):
    domains = {}
    for d in sorted(os.listdir(root)):
        full = os.path.join(root, d)
        if not os.path.isdir(full):
            continue
        files = []
        for base, dirs, names in os.walk(full):
            dirs.sort()
            for n in sorted(names):
                if n.endswith(".md"):
                    files.append(os.path.relpath(os.path.join(base, n), full).replace("\\", "/"))
        if files:
            domains[d] = [(f,) + count(os.path.join(full, f)) for f in files]

    base = base_domains(domains)
    allc = total([e for v in base.values() for e in v])
    nfiles = sum(len(v) for v in base.values())
    order = sorted(base, key=lambda d: (-score(total(base[d])), d))
    out = [
        "# Progress index",
        "",
        "Every domain and feature file, with its score (done = 1, partial = ½, todo = 0, n/a left out). Generated from "
        "the files' own rows; regenerate after editing.",
        "",
        f"**Overall: {allc['done']} done, {allc['partial']} partial, {allc['todo']} todo, {allc['n/a']} n/a across "
        f"{sum(allc.values())} rows in {nfiles} files — {score(allc)}%**",
        "",
        *other_game_lines(domains),
        "| Domain | Files | Rows | Score |",
        "|---|---|---|---|",
    ]
    for d in order:
        c = total(domains[d])
        out.append(f"| [{d}]({d}/) | {len(domains[d])} | {sum(c.values())} | {score(c)}% |")
    for d in sorted(domains):
        c = total(domains[d])
        out += [
            "",
            f"## [{d}]({d}/) — {score(c)}%",
            "",
            *HEAD,
        ]
        by_name = sorted(domains[d], key=lambda e: ("/" in e[0], e[0]))
        parts = folder_parts(domains[d]) if d in OTHER_GAMES else {"": by_name}
        for folder, entries in parts.items():
            if folder:
                fc = total(entries)
                out += ["", f"### [{d}/{folder}]({d}/{folder}/) — {score(fc)}%", "", *HEAD]
            for f, title, fc in entries:
                out.append(
                    f"| [{title}]({d}/{f}) | {sum(fc.values())} | {fc['done']} | {fc['partial']} | {fc['todo']} | "
                    f"{fc['n/a']} | {pct(fc)} |"
                )
    with open(os.path.join(root, "INDEX.md"), "w", encoding="utf-8", newline="\n") as handle:
        handle.write("\n".join(out) + "\n")
    print("files", nfiles, allc, score(allc))
    for d, files in other_domains(domains).items():
        print(f"not in the total: {OTHER_GAMES[d]}: files", len(files), total(files), score(total(files)))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
