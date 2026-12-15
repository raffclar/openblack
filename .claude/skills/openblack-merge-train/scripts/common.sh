# Shared settings of the merge-train scripts. Source this file; do not run it.
# The values come from .claude/openblack.local.json through .claude/obconfig.py (OB_REMOTE, OB_TRAIN and the others).
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
CLAUDE_DIR=$(cd "$HERE/../../.." && pwd)
source "$HERE/platform.sh"
eval "$(python "$CLAUDE_DIR/obconfig.py" shell)" || { echo "STOP: cannot read the skill settings (.claude/obconfig.py)"; exit 20; }
P=$OB_TRAIN
# ob-build runs through bash: a checkout on a disk with no file modes (NTFS on Linux) has no run permission on it
OB="bash $OB_BUILD_TOOL"
R=$OB_REMOTE
M=$OB_MAIN_BRANCH
[ -n "$P" ] && [ -n "$OB_MAIN_CHECKOUT" ] || { echo "STOP: set paths.mergeTrain and paths.mainCheckout in .claude/openblack.local.json"; exit 20; }
mkdir -p "$P/carlogs" "$P/prs"

# Counts the compiler warnings in a build log (MSVC, GCC and Clang forms)
warnings() { grep -cE 'warning C[0-9]|: warning:' "$1"; }

# The test program of a build folder, with or without the Windows suffix
test_program() { echo "$1/bin/Debug/openblack_tests$EXE"; }

# Takes the word "game=<id>" out of the words of a queue line. Sets GAME (empty for the base game) and CARS, the others.
split_game() {
  GAME=""; CARS=()
  for word in "$@"; do case "$word" in game=*) GAME=${word#game=} ;; *) CARS+=("$word") ;; esac; done
}

# Sets GAMES, one line for the batch and one for each car (car_game.py), or stops the train before any build
check_games() {
  GAMES=$(python "$HERE/car_game.py" "$P" "$GAME" "$@") || { echo "STOP: the games of the batch are not clear (nothing was built)"; exit 26; }
}

# The "Game:" line of the batch or of one car, for a PR body
game_line() { echo "${GAMES:-}" | awk -F '\t' -v car="$1" '$1 == car { printf "Game: %s (%s).\n", $4, $3; exit }'; }

# " [CI]" when the batch is not of the base game, else nothing
game_mark() { echo "${GAMES:-}" | awk -F '\t' '$1 == "batch" && $2 != "base" { printf " [%s]", $3 }'; }

# The optional check of another machine (train.extraCheck): called with "start" before the build and "report" after it
extra_check() { [ -z "$OB_EXTRA_CHECK" ] || bash "$OB_EXTRA_CHECK" "$@" </dev/null; }
