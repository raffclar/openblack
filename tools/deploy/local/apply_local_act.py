"""Apply the local act changes to the deploy clone's build-game.yml and deploy-game.yml (local files only).

usage: uv run python tools/deploy/local/apply_local_act.py <clone of bwgame-service>

make_local_clone.py makes the same changes (and more) in a new clone. Use this script for a clone that is there already.
"""

import re
import sys
from pathlib import Path

if len(sys.argv) != 2 or sys.argv[1] in ("-h", "--help"):
    sys.exit(__doc__)
root = Path(sys.argv[1])
bg = root / ".github/workflows/build-game.yml"
s = bg.read_text(encoding="utf-8")
done = []

old = "sudo apt-get install -y --no-install-recommends ninja-build"
if old in s:
    s = s.replace(
        old,
        "sudo apt-get install -y --no-install-recommends cmake build-essential curl zip unzip tar git "
        "python3 python3-venv brotli rclone ninja-build",
        1,
    )
    done.append("apt")

m = re.search(r"\n(      # GCC 13 needs.*?\n)(      - name: Add swap\n.*?df -h /\n.*?df -h /\n)", s, re.S)
if m:
    s = (
        s[: m.start()]
        + "\n      # LOCAL ADAPTATION: the swap step is removed; the Docker VM has 30 GB of memory\n"
        + s[m.end() :]
    )
    done.append("swap")

old = "BW_BUILD_JOBS: ${{ inputs.kind == 'server' && '2' || '' }}"
if old in s:
    s = s.replace(old, "BW_BUILD_JOBS: ${{ inputs.kind == 'server' && '2' || '3' }}", 1)
    done.append("jobs")

m = re.search(r"      - uses: actions/upload-artifact@[^\n]*\n(        [^\n]*\n)+", s)
if m:
    s = (
        s[: m.start()]
        + (
            "      # LOCAL ADAPTATION: act's artifact server does not take upload-artifact v7; keep the build.tar on the host\n"
            "      - name: Keep the build\n"
            "        run: |\n"
            "          mkdir -p /out\n"
            "          cp \"$RUNNER_TEMP/build.tar\" \"/out/${{ inputs.kind }}-build.tar\"\n"
            "          ls -l /out\n"
        )
        + s[m.end() :]
    )
    done.append("artifact")
bg.write_text(s, encoding="utf-8")

dg = root / ".github/workflows/deploy-game.yml"
t = dg.read_text(encoding="utf-8")
for kind in ("web", "server"):
    line = f"    if: needs.plan.outputs.build_{kind} == 'true'\n"
    if line in t:
        t = t.replace(line, "", 1)
        done.append(f"if-{kind}")
dg.write_text(t, encoding="utf-8")
print("applied:", ", ".join(done))
