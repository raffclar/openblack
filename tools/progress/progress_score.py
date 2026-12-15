#!/usr/bin/env python3
"""Count the rows of progress feature files again and write their Progress line.

A table row with the status done, partial, todo or n/a in its second cell counts. The first "**Progress: ...**" line
of each file gets the new counts and the score (done + partial / 2) / (done + partial + todo).

usage: uv run python tools/progress/progress_score.py <feature file>...
"""

import re
import sys


def rescore(path):
    text = open(path, encoding="utf-8").read()
    counts = {"done": 0, "partial": 0, "todo": 0, "n/a": 0}
    for line in text.splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if len(cells) >= 3 and cells[1] in counts:
            counts[cells[1]] += 1
    total = counts["done"] + counts["partial"] + counts["todo"]
    score = round(100 * (counts["done"] + 0.5 * counts["partial"]) / total) if total else 0
    line = f"**Progress: {counts['done']}/{total} done, {counts['partial']} partial — {score}%**"
    text = re.sub(r"\*\*Progress: .*\*\*", line, text, count=1)
    with open(path, "w", encoding="utf-8", newline="\n") as handle:
        handle.write(text)
    print(path, "rows", sum(counts.values()), counts, line)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    for name in sys.argv[1:]:
        rescore(name)
