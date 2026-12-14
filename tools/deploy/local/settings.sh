# The settings of the local deploy scripts. Source this file; do not run it. Set HERE to the folder of this file first.
# Each path comes from the environment when it is set there, else from .claude/openblack.local.json (through
# .claude/obconfig.py), else from the default below. The scripts stop when a path that they need is empty.
#
#   DEPLOY_WORK    paths.deployWork    the build tars (out/), the act artifacts and the logs of build-v2.sh
#   DEPLOY_LOGS    paths.deployLogs    the act logs of run.sh
#   DEPLOY_MIRROR  paths.deployMirror  the bare openblack mirror (ob.git) that the act builds clone from
#   WORKTREES      paths.worktrees     the folder of the bwgame-service clones (make_local_clone.py)
#   BW_DEPLOY_SECRETS and BW_API_TOKENS: see mksecrets.py
REPO=$(cd "$HERE/../../.." && pwd)
. "$REPO/tools/githooks/find-uv.sh"

# Runs a Python tool of the repository (through uv when this machine has it)
ob_python() {
	if [ -n "$OB_UV" ]; then
		"$OB_UV" run --quiet --project "$REPO" python "$@"
	else
		python3 "$@"
	fi
}

# One value of the settings, or nothing
ob_setting() { ob_python "$REPO/.claude/obconfig.py" get "$1" 2>/dev/null </dev/null | tr -d '\r' | head -n 1; }

DEPLOY_WORK=${DEPLOY_WORK:-$(ob_setting paths.deployWork)}
DEPLOY_LOGS=${DEPLOY_LOGS:-$(ob_setting paths.deployLogs)}
DEPLOY_MIRROR=${DEPLOY_MIRROR:-$(ob_setting paths.deployMirror)}
WORKTREES=${WORKTREES:-$(ob_setting paths.worktrees)}
MKSECRETS=$HERE/mksecrets.py

# Stops the script when a setting is empty
need() {
	for name in "$@"; do
		eval "value=\${$name:-}"
		[ -n "$value" ] || { echo "$0: $name is empty: set it (see tools/deploy/local/settings.sh)" >&2; exit 2; }
	done
}
