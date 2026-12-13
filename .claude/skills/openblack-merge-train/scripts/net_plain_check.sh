#!/bin/bash
# usage: net_plain_check.sh <worktree> <bin folder> <out folder>
# Post-merge check, once for each batch on the new main branch: net_check on mpm_2p_1, 2 clients, 2000 turns, the store
# inputs of the worktree with the camera of each input file, and no --hash-parts or --hash-fields. With these options
# the clients hash as the live clients do: beside the draw, after the frame effects. The server hashes at the end of
# the turn. So a frame step that changes the synced world parts this run, as it parts a live game (Sentry OPENBLACK-N).
# A run with --hash-parts or --hash-fields hashes in the turn and does not find it. Exit 0 when every expect is met,
# both slots are the same and no client resumes; exit 16 otherwise.
# A person or a program on the desk can change the size of a client window (Windows; on Linux the clients draw on a
# virtual X display, see platform.sh). Then the hand input plays at other points,
# and net_check gives exit 3: all else is the same, but the input of a slot is not judged. The check then runs one time
# more in <out folder>/again, and the result of that run is the result of the check.
source "$(dirname "$0")/platform.sh"
WT=$1; BIN=$2; O=$3
HI=$WT/tools/sim/hand_inputs
rm -rf "$O"; mkdir -p "$O"
A=(--clients 2)
names=("" --input --input2)
for n in 1 2; do
  f=$HI/mpm_2p_1_slot$((n-1))_store.json
  A+=(${names[$n]} "$f" --camera$n "$(python -c "import json,sys; print(json.dumps(json.load(open(sys.argv[1]))['camera']))" "$f")")
done
cd "$WT" || exit 16
plain_run() {
  headless python tools/sim/net_check.py --bin "$BIN" --out "$1" --turns 2000 --land "Online Maps/mpm_2p_1.map" \
    --input2-delay-frames 300 --camera-again-after 700 "${A[@]}" > "$1/stdout.txt" 2>&1 </dev/null
}
plain_run "$O"
rc=$?
J=$O/net_check.json
if [ $rc = 3 ]; then
  python -c "import json,sys; d=json.load(open(sys.argv[1])); print('window changed', {k: len(v) for k, v in d['window_changed'].items()})" "$J" 2>/dev/null
  echo "net_check exit 3: a client window changed size, so the input is not judged; one more run in $O/again"
  mkdir -p "$O/again"
  plain_run "$O/again"
  rc=$?
  J=$O/again/net_check.json
fi
rm -rf "$O"/bin "$O"/*/bin
grep -h "commands \[" "$J" 2>/dev/null | sed 's/.*Network game: //' | cut -c1-220
python -c "import json,sys; d=json.load(open(sys.argv[1])); print('missing', d['missing_deeds'])" "$J" 2>/dev/null
if [ $rc != 0 ]; then echo "net_check exit $rc"; exit 16; fi
exit 0
