#!/usr/bin/env bash
# The night's AI soak: many long games with computer gods, as many as the time allows.
#
#   bash ai_soak_night.sh [hours] [worktree] [bin folder]
#
# The matrix: every land of the night list (TwoGods, ThreeGods, FourGods, IslandWars, Firestorm, mpm_2p_1, mpm_3p_1,
# mpm_4p_1, ring32) x seeds 1..3 x AI seeds {none, 1, 2} x both modes, each game up to 18000 turns or the end of the
# game, with 2 desktop observers; one game of the night also has the web client (one Chrome). The matrix is played in
# the order of the day of the year, so that each night covers other games. No new game starts after the hours
# (8 by default). Death Comes To Those That Wait joins the list after the script fix of the plan (package S2).
#
# Results: <paths.mergeTrain>/ai-soak-night/<date>/ (a folder for each game, summary.jsonl), every row also in
# <paths.mergeTrain>/ai-soak-night/nightly.jsonl, a short table at the end of <paths.handovers>/merge-train_handover.md,
# and for each part one "AI soak part" line with the repro line in <paths.handovers>/queue_handover.md.
# Nothing starts it: the developer runs it by hand (or from a scheduler of their own) when the machine is free.
#
# The load rules: ai_soak.py plays a game only while the processor is under 75 %, at least 16 GB of memory is free and
# at least 150 GB is free on E:, and it waits otherwise. It stops only its own processes, by process id. Only one night
# soak runs at a time (the lock file holds the process id of the script).
#
# The tree gives tools/sim/ai_soak.py and the build gives the games: by default the tree is the main checkout
# (read only) and the build is the master store (ob-build master --config RelWithDebInfo).
set -u
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
CLAUDE_DIR=$(cd "$HERE/../../.." && pwd)
eval "$(python "$CLAUDE_DIR/obconfig.py" shell)" || { echo "AI SOAK NIGHT: cannot read the skill settings"; exit 20; }
HOURS=${1:-8}
WT=$(cygpath -m "${2:-$OB_MAIN_CHECKOUT}")
SOAK=$OB_TRAIN/ai-soak-night
LOCK=$SOAK/night.lock
mkdir -p "$SOAK"
if [ -f "$LOCK" ]; then
	old=$(cat "$LOCK")
	if powershell -NoProfile -Command "if (Get-Process -Id $old -ErrorAction SilentlyContinue) { exit 0 } else { exit 1 }" >/dev/null 2>&1; then
		echo "AI SOAK NIGHT: another night soak runs (pid $old)"
		exit 3
	fi
fi
echo $$ >"$LOCK"
trap 'rm -f "$LOCK"' EXIT
if [ -n "${3:-}" ]; then
	BIN=$(cygpath -m "$3")
else
	BIN=$("$OB_BUILD_TOOL" master --config RelWithDebInfo | tail -1)
fi
[ -f "$BIN/openblack-server.exe" ] || { echo "AI SOAK NIGHT: no game in $BIN"; exit 2; }
grep -q -- "--all-computer-gods" "$WT/tools/sim/net_check.py" 2>/dev/null || { echo "AI SOAK NIGHT: SKIPPED (no AI soak in $WT)"; exit 0; }
DATE=$(date +%Y-%m-%d)
DAY=$(date +%j)
echo "AI SOAK NIGHT: $HOURS hours, games from $BIN, results in $SOAK/$DATE"
# One game of the night has the web client, when the web build of the soak exists (OB_WEB_PAGE, or the master web build)
WEB=${OB_WEB_PAGE:-$OB_BUILDS/master-web/bin/Release}
WEBARGS=()
if [ -f "$WEB/openblack.wasm" ]; then
	WEBARGS=(--web-one-game --web-page "$WEB")
else
	echo "AI SOAK NIGHT: no web build in $WEB, so no web client tonight"
fi
python "$WT/tools/sim/ai_soak.py" --night --seeds 1,2,3 --ai-seeds 0,1,2 --modes all-computer,all-but-one \
	--observers 2 --turns 18000 --until-end --shuffle-seed "$((10#$DAY))" "${WEBARGS[@]}" \
	--budget-minutes "$((HOURS * 60))" --bin "$BIN" --out "$SOAK" --date "$DATE" \
	--nightly "$SOAK/nightly.jsonl" --queue-handover $OB_HANDOVERS/queue_handover.md \
	>"$SOAK/$DATE.log" 2>&1
code=$?
{
	echo
	echo "### AI soak of the night $DATE (build $BIN)"
	echo
	python "$WT/tools/sim/ai_soak.py" --table "$SOAK/$DATE/summary.jsonl" --since "$DATE"
} >>$OB_HANDOVERS/merge-train_handover.md
tail -3 "$SOAK/$DATE.log"
exit $code
