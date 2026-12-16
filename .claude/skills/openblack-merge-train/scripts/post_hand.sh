# usage: post_hand.sh <batch> <branch> <old:new>...
# Ends a hand merge after you fixed the conflicts by hand: renumbers the branch's vanilla-bugs rows (old:new), sorts
# the rows, and commits the merge. "CI-<old>:CI-<new>" renumbers a row of docs/creature-isle/vanilla-bugs.md.
set -u
source "$(dirname "$0")/common.sh"
B=$1; BR=$2; shift 2
for m in "$@"; do [[ $m =~ ^(CI-[0-9]+:CI-|[0-9]+:)[0-9]+$ ]] || { echo "STOP: $m is not old:new of one table"; exit 4; }; done
cd "$OB_WORKTREES/prm-wtb$B" || exit 2
git add -u
for m in "$@"; do
  case $m in CI-*) t=docs/creature-isle/vanilla-bugs.md ;; *) t=docs/vanilla-bugs.md ;; esac
  o=${m%%:*}; n=${m#*:}; sed -i -E "s/^\| $o \|/| $n |/" $t
done
for t in docs/vanilla-bugs.md docs/creature-isle/vanilla-bugs.md; do
  [ -f $t ] && python "$HERE/sort_rows.py" $t && git add $t
done
git commit -q -m "Merge $BR into batch $B" && git log -1 --format="%an | %s" && git status --porcelain | head -3
grep -oE '^\| [0-9]+ ' docs/vanilla-bugs.md | tail -4 | tr '\n' ' '
