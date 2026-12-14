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
# 20 a game parted (the repro line is printed); 21 a game gave no result; 22 the time limit ended the step; 2 the build
# is missing. The time limit is 40 minutes (OB_AI_SOAK_LIMIT_MIN). A failed step prints a line that starts with "AI SOAK: FAIL".
# car_checks.sh calls it as a report step (setting train.aiSoak) that never stops the car.
#
# Results: <paths.mergeTrain>/tmp/ai_soak/<worktree name>/<date>/. It waits for the processor, the memory and the
# disk (ai_soak.py Guard) and stops only the processes that it started, by their process ids.
set -u
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
CLAUDE_DIR=$(cd "$HERE/../../.." && pwd)
source "$HERE/platform.sh"
eval "$(python "$CLAUDE_DIR/obconfig.py" shell)" || { echo "AI SOAK: cannot read the skill settings"; exit 20; }
WT=$(ob_path "${1:?usage: ai_soak_car.sh <worktree> [bin folder]}")
NAME=$(basename "$WT")
BIN=$(ob_path "${2:-$OB_BUILDS/$NAME/bin/RelWithDebInfo}")
OUT="$OB_TRAIN/tmp/ai_soak/$NAME"
DATE=$(date +%Y-%m-%d)
if [ ! -f "$WT/tools/sim/ai_soak.py" ] || ! grep -q -- "--all-computer-gods" "$WT/tools/sim/net_check.py" 2>/dev/null; then
	echo "AI SOAK: SKIPPED (this tree has no tools/sim/ai_soak.py and --all-computer-gods)"
	exit 0
fi
if [ ! -f "$BIN/openblack-server$EXE" ] || [ ! -f "$BIN/openblack$EXE" ]; then
	echo "AI SOAK: no openblack$EXE and openblack-server$EXE in $BIN (ob-build build --config RelWithDebInfo)"
	exit 2
fi
mkdir -p "$OUT"
# The step ends on its own: after the time limit (minutes, default 40; OB_AI_SOAK_LIMIT_MIN) it stops the runner and every
# program of the runner (OB_AI_SOAK_LIMIT_SEC gives seconds, for tests), found by the process id of the runner, and no other process. The runner log streams to stdout.
LIMIT_MIN=${OB_AI_SOAK_LIMIT_MIN:-40}
LOG="$OUT/$DATE.log"
: >"$LOG"
headless python -u "$WT/tools/sim/ai_soak.py" --short --bin "$BIN" --out "$OUT" --date "$DATE" >"$LOG" 2>&1 </dev/null &
PID=$!
tail -n +1 -f "$LOG" --pid=$PID 2>/dev/null &
TAILPID=$!
LIMIT_SEC=${OB_AI_SOAK_LIMIT_SEC:-$((LIMIT_MIN * 60))}
# The time limit is a timer that runs beside the runner: wait -n returns when the runner ends or the timer ends, so
# nothing checks the runner again and again
sleep "$LIMIT_SEC" &
TIMER=$!
TIMED_OUT=0
FIRST=""
wait -n -p FIRST "$PID" "$TIMER"
code=$?
if [ "$FIRST" = "$PID" ]; then
	kill "$TIMER" 2>/dev/null
	wait "$TIMER" 2>/dev/null
else
	TIMED_OUT=1
	stop_tree "$PID"
	wait "$PID" 2>/dev/null
fi
# The log stream ends by itself when the runner has ended (tail --pid)
wait "$TAILPID" 2>/dev/null
if [ $TIMED_OUT -eq 1 ]; then
	echo "AI SOAK: FAIL: no result in $LIMIT_SEC seconds, the runner and its programs were stopped (see $LOG)"
	exit 22
fi
grep -E "^game |^  (same|part|error)|^  repro|games stayed" "$LOG"
if [ $code -eq 0 ]; then
	echo "AI SOAK: PASS (results in $OUT/$DATE)"
	exit 0
fi
if grep -q "^  part" "$LOG"; then
	echo "AI SOAK: PART (results in $OUT/$DATE; the repro line is above)"
	exit 20
fi
echo "AI SOAK: FAIL: NO RESULT (see $LOG)"
exit 21
