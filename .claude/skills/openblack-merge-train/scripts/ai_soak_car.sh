#!/usr/bin/env bash
# The short AI soak of one merge-train car (about 10 minutes), after the build and the tests of the car.
#
#   bash ai_soak_car.sh <worktree> [bin folder]
#
# It plays tools/sim/ai_soak.py --short of the car's tree on the car's RelWithDebInfo build: TwoGods with computer gods
# only (seed 1, AI seed 1, 2000 turns, the server and 2 desktop observers), then the map for 32 gods with computer gods
# only (1200 turns, the server and 1 desktop observer). Every observer must stay in step with the server at every turn.
#
# Exit codes: 0 every game stayed in step, or the tree has no AI soak (the line "AI SOAK: SKIPPED" says so);
# 20 a game parted (the repro line is printed); 21 a game gave no result; 2 the build is missing.
# car_checks.sh calls it as a report step (setting train.aiSoak) that never stops the car.
#
# Results: <paths.mergeTrain>/tmp/ai_soak/<worktree name>/<date>/. It waits for the processor, the memory and the
# disk (ai_soak.py Guard) and stops only the processes that it started, by their process ids.
set -u
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
CLAUDE_DIR=$(cd "$HERE/../../.." && pwd)
eval "$(python "$CLAUDE_DIR/obconfig.py" shell)" || { echo "AI SOAK: cannot read the skill settings"; exit 20; }
WT=$(cygpath -m "${1:?usage: ai_soak_car.sh <worktree> [bin folder]}")
NAME=$(basename "$WT")
BIN=$(cygpath -m "${2:-$OB_BUILDS/$NAME/bin/RelWithDebInfo}")
OUT="$OB_TRAIN/tmp/ai_soak/$NAME"
DATE=$(date +%Y-%m-%d)
if [ ! -f "$WT/tools/sim/ai_soak.py" ] || ! grep -q -- "--all-computer-gods" "$WT/tools/sim/net_check.py" 2>/dev/null; then
	echo "AI SOAK: SKIPPED (this tree has no tools/sim/ai_soak.py and --all-computer-gods)"
	exit 0
fi
if [ ! -f "$BIN/openblack-server.exe" ] || [ ! -f "$BIN/openblack.exe" ]; then
	echo "AI SOAK: no openblack.exe and openblack-server.exe in $BIN (ob-build build --config RelWithDebInfo)"
	exit 2
fi
mkdir -p "$OUT"
python "$WT/tools/sim/ai_soak.py" --short --bin "$BIN" --out "$OUT" --date "$DATE" >"$OUT/$DATE.log" 2>&1
code=$?
grep -E "^game |^  (same|part|error)|^  repro|games stayed" "$OUT/$DATE.log"
if [ $code -eq 0 ]; then
	echo "AI SOAK: PASS (results in $OUT/$DATE)"
	exit 0
fi
if grep -q "^  part" "$OUT/$DATE.log"; then
	echo "AI SOAK: PART (results in $OUT/$DATE; the repro line is above)"
	exit 20
fi
echo "AI SOAK: NO RESULT (see $OUT/$DATE.log)"
exit 21
