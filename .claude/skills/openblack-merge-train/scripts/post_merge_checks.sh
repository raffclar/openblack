#!/bin/bash
# usage: post_merge_checks.sh <worktree> <new bin folder> <reference bin folder> <out folder> [ctest regex]
# The post-merge checks of one batch, once, on the new main branch. The worktree gives the tools (tools/sim and the
# scripts); the bin folders are master-store folders (ob-build master --config RelWithDebInfo <commit>):
#   shots      uz_shots.py, pixels of the reference build against the new build
#   server     server_check Land 1, 100 turns
#   net2       net_check mpm_2p_1, 2 clients, 2000 turns
#   twogods    net_check TwoGods, all computer gods, 2 observers, 2000 turns
#   plain      net_plain_check.sh (the mpm_2p_1 net_check with no hash options)
#   repeat     3 x sim_run repeat Land 1, 2000 turns, 5 runs
#   load500    sim_run repeat Land 1 with a load at turn 500
#   sweep      save_sweep Land 1, 600 turns
#   ctest      the car-specific tests (only with a regex; the build folder is prm-wtb<batch> of the worktree's ob-build)
# Each check writes <out>/<name>.txt with its exit code ("rc N"); the last line of the output is ALLFIN. Before each
# check the script waits while the memory use is 85% or more. The games draw on a virtual display on Linux.
set -u
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
source "$HERE/common.sh"
WT=${1:?usage: post_merge_checks.sh <worktree> <new bin> <reference bin> <out> [ctest regex]}
BIN=${2:?}; REF=${3:?}; O=${4:?}; TESTS=${5:-}
mkdir -p "$O"
cd "$WT" || exit 2

# Waits while the memory use is 85% or more
memwait() {
	local used
	while true; do
		if [ $OB_ON_WINDOWS = 1 ]; then
			used=$(powershell -NoProfile -Command "\$o=Get-CimInstance Win32_OperatingSystem; [int](100-100*\$o.FreePhysicalMemory/\$o.TotalVisibleMemorySize)" </dev/null | tr -d "[:space:]")
		else
			# (bash reads the file itself: no program starts in this loop)
			local key value rest total=0 avail=0
			while read -r key value rest; do
				case $key in MemTotal:) total=$value ;; MemAvailable:) avail=$value ;; esac
			done </proc/meminfo
			used=$((total > 0 ? 100 - 100 * avail / total : 0))
		fi
		[ "${used:-0}" -lt 85 ] && break
		sleep 30
	done
}

# check <name> <command...>: runs one check with its output in <out>/<name>.txt and prints the last lines
check() {
	local name=$1
	shift
	memwait
	echo "== $name"
	"$@" >"$O/$name.txt" 2>&1 </dev/null
	echo "rc $?" >>"$O/$name.txt"
	tail -5 "$O/$name.txt"
}

check shots python "$HERE/uz_shots.py" "$REF/openblack$EXE" "$BIN/openblack$EXE" "$O/shots"
check server python tools/sim/server_check.py --turns 100 --config RelWithDebInfo --bin "$BIN" --out "$O/server"
check net2 python tools/sim/net_check.py --bin "$BIN" --out "$O/net2" --land "Online Maps/mpm_2p_1.map" --turns 2000 \
	--clients 2 --hash-parts
check twogods python tools/sim/net_check.py --bin "$BIN" --out "$O/twogods" --land Playgrounds/TwoGods.txt --seed 1 \
	--ai-seed 1 --turns 2000 --all-computer-gods --observers 2 --hash-parts
check plain bash "$HERE/net_plain_check.sh" "$WT" "$BIN" "$O/plain"
for k in 1 2 3; do
	check "repeat$k" python tools/sim/sim_run.py repeat --exe "$BIN/openblack$EXE" --land Land1.txt --turns 2000 --every 1 \
		--runs 5 --hash-parts --out "$O/repeat$k"
done
check load500 python tools/sim/sim_run.py repeat --exe "$BIN/openblack$EXE" --land Land1.txt --turns 520 --runs 2 \
	--load-at 500 --hash-parts --out "$O/load500"
check sweep python tools/sim/save_sweep.py --exe "$BIN/openblack$EXE" --land Land1.txt --turns 600 --after 5 --out "$O/sweep"
if [ -n "$TESTS" ]; then
	check ctest $OB test --config RelWithDebInfo -j 4 -R "$TESTS"
fi
grep -H "^rc " "$O"/*.txt
echo ALLFIN
