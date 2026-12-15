# usage: format_check.sh <worktree>
# The format step of a car: every C++ file that the car changes against the main branch must match clang-format 17
# (src, apps, components and test, minus .clang-format-ignore), and every Python file that it changes must pass ruff
# (tools/githooks/ruff-gate.sh). Exit 0 clean, 21 not clean, 22 no clang-format 17 or no uv.
source "$(dirname "$0")/common.sh"
cd "$1" || exit 22
changed=$(git diff --name-only --diff-filter=ACMR "$R/$M...HEAD")
printf '%s\n' "$changed" | sh tools/githooks/clang-format-gate.sh
s=$?
r=0
# A car on a base from before the Python check has no ruff gate
if [ -f tools/githooks/ruff-gate.sh ]; then
	printf '%s\n' "$changed" | sh tools/githooks/ruff-gate.sh
	r=$?
fi
[ $s = 2 ] || [ $r = 2 ] && exit 22
[ $s = 0 ] && [ $r = 0 ] && exit 0
exit 21
