#!/usr/bin/env bash
# ******************************************************************************
# Copyright (c) 2018-2026 openblack developers
#
# For a complete list of all authors, please refer to contributors.md
# Interested in contributing? Visit https://github.com/openblack/openblack
#
# openblack is licensed under the GNU General Public License version 3.
# ******************************************************************************
# Tests the lock functions of ob-build: two users of one lock take turns, and a lock whose holder has died is free at
# once. No compiler runs. On Windows (no flock) the test only says that it is skipped.
#
#   bash tools/build/test_ob_build_lock.sh
set -u
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
if ! command -v flock >/dev/null 2>&1; then
	echo "skipped: no flock on this machine"
	exit 0
fi
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
failures=0
ok() { echo "ok: $1"; }
fail() { echo "FAILED: $1"; failures=$((failures + 1)); }

# The lock functions of ob-build, cut out of the script, in a small program
{
	echo 'set -u; OB_WINDOWS=0; OB_CACHE=$1; die() { echo "die: $*" >&2; exit 1; }; note() { echo "note: $*" >&2; }'
	sed -n '/^declare -A OB_LOCK_HOLDER/,/^release_locks() {/p' "$HERE/ob-build" | sed '$d'
	echo 'mkdir -p "$OB_CACHE/locks"'
} >"$TMP/lib.sh"

# A user takes the lock, says so on its ready pipe, and keeps it until it reads its go pipe
cat >"$TMP/user.sh" <<'EOS'
source "$1/lib.sh" "$1"
lock demo 30 "the demo lock"
echo "$2 in" >>"$1/order.txt"
echo ready >"$1/$2.ready"
read -r <"$1/$2.go"
echo "$2 out" >>"$1/order.txt"
unlock demo
EOS
for name in first second dead; do mkfifo "$TMP/$name.ready" "$TMP/$name.go"; done

# 1. Two users: the second one waits until the first one has unlocked
bash "$TMP/user.sh" "$TMP" first 2>"$TMP/first.err" &
P1=$!
read -r <"$TMP/first.ready"
bash "$TMP/user.sh" "$TMP" second 2>"$TMP/second.err" &
P2=$!
if read -r -t 7 <>"$TMP/second.ready"; then
	fail "the second user took the lock while the first one held it"
else
	ok "the second user waits while the first one holds the lock"
fi
echo go >"$TMP/first.go"
wait $P1
read -r -t 20 <>"$TMP/second.ready" || fail "the second user did not get the lock after the unlock"
echo go >"$TMP/second.go"
wait $P2
if [ "$(tr '\n' ',' <"$TMP/order.txt")" = "first in,first out,second in,second out," ]; then
	ok "the two users took turns"
else
	fail "the order was: $(tr '\n' ',' <"$TMP/order.txt")"
fi
grep -q "waiting for the demo lock" "$TMP/second.err" && ok "the waiting note is printed" || fail "no waiting note"

# 2. A holder that is killed leaves a free lock at once
bash "$TMP/user.sh" "$TMP" dead 2>/dev/null &
P3=$!
read -r <"$TMP/dead.ready"
kill -9 $P3
wait $P3 2>/dev/null
cat >"$TMP/again.sh" <<'EOS'
source "$1/lib.sh" "$1"
lock demo 5 "the demo lock"
unlock demo
EOS
start=$SECONDS
if timeout 4 bash "$TMP/again.sh" "$TMP" 2>"$TMP/again.err" && [ $((SECONDS - start)) -le 2 ]; then
	ok "the lock of a killed holder is free at once"
else
	fail "the lock of a killed holder was not free at once"
	cat "$TMP/again.err"
fi

# 3. A lock that stays held gives the time-out message
bash "$TMP/user.sh" "$TMP" first 2>/dev/null &
P4=$!
read -r <"$TMP/first.ready"
cat >"$TMP/late.sh" <<'EOS'
source "$1/lib.sh" "$1"
lock demo 6 "the demo lock"
EOS
bash "$TMP/late.sh" "$TMP" 2>"$TMP/late.err"
grep -q "timed out waiting for the lock" "$TMP/late.err" && ok "the time-out message is printed" || fail "no time-out message"
echo go >"$TMP/first.go"
wait $P4

[ $failures = 0 ] || { echo "$failures test(s) failed"; exit 1; }
echo "all lock tests passed"
