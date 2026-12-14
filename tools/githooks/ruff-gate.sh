#!/bin/sh
# The Python format and lint check: every Python file in the list must pass "ruff format --check" and "ruff check"
# with the settings of pyproject.toml. The list comes as arguments or, with no arguments, one path for each line on
# the standard input. Files that are not .py files, and files that are not there (deleted), are not checked.
# Run it from the top folder of the work tree. Exit 0 clean, 1 not clean, 2 no uv.
#
# usage: sh tools/githooks/ruff-gate.sh [file...]
#        git diff --name-only main...HEAD | sh tools/githooks/ruff-gate.sh

here=$(cd "$(dirname "$0")" && pwd)
. "$here/find-uv.sh"

if [ $# -gt 0 ]; then
	list=$(printf '%s\n' "$@")
else
	list=$(cat)
fi
files=$(printf '%s\n' "$list" | tr -d '\r' | grep -E '\.py$' | while IFS= read -r f; do [ -f "$f" ] && printf '%s\n' "$f"; done)
[ -z "$files" ] && exit 0

if [ -z "$OB_UV" ]; then
	echo "ruff gate: uv is not found. Install uv (https://docs.astral.sh/uv/), or set OB_UV to the uv program." >&2
	exit 2
fi

status=0
if ! out=$(printf '%s\n' "$files" | tr '\n' '\0' | xargs -0 "$OB_UV" run --quiet ruff format --check --force-exclude 2>&1); then
	echo "ruff gate: these Python files do not match ruff format:" >&2
	printf '%s\n' "$out" | grep -v -E '^[0-9]+ files? (would be reformatted|already formatted)' >&2
	echo "ruff gate: fix them with: uv run ruff format <files>" >&2
	status=1
fi
if ! out=$(printf '%s\n' "$files" | tr '\n' '\0' | xargs -0 "$OB_UV" run --quiet ruff check --force-exclude --output-format concise 2>&1); then
	echo "ruff gate: ruff check found problems:" >&2
	printf '%s\n' "$out" >&2
	echo "ruff gate: fix them (uv run ruff check --fix <files> does the safe ones)" >&2
	status=1
fi
exit $status
