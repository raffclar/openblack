#!/bin/bash
# Runs the test suite of a bwgame-service checkout on this computer, with a throwaway Postgres in docker, node and the
# Python environment of the test folder.
# Run it inside the docker group: sg docker -c 'bash tools/svc/run_suite.sh [pytest arguments]'
#
# This is service tooling. It is in the openblack repository for now; a move to bwgame-service needs the user's word.
#
# Settings (environment, else .claude/openblack.local.json through .claude/obconfig.py):
#   SVC_TEST  paths.svcTest  the test folder: pgpass and pg.env (the Postgres password, mode 600), wrap/ and
#                            pathnostrip/ (program wrappers), site-venv/ (ruff and pytest), creaturemindcheck
#   SVC_TREE  paths.svcTree  the bwgame-service checkout to test
#   E2E_PG=1                 also run the end-to-end tests on the Postgres
# Logs: $SVC_TEST/ruff.log and $SVC_TEST/pytest2.log ("rc N" on the last line).
set -u
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
. "$REPO/tools/githooks/find-uv.sh"
setting() {
	if [ -n "$OB_UV" ]; then
		"$OB_UV" run --quiet --project "$REPO" python "$REPO/.claude/obconfig.py" get "$1" 2>/dev/null </dev/null
	else
		python3 "$REPO/.claude/obconfig.py" get "$1" 2>/dev/null </dev/null
	fi
}
T=${SVC_TEST:-$(setting paths.svcTest)}
W=${SVC_TREE:-$(setting paths.svcTree)}
[ -n "$T" ] && [ -d "$T" ] || { echo "run_suite: no test folder ($T): set SVC_TEST or paths.svcTest" >&2; exit 2; }
[ -n "$W" ] && [ -d "$W" ] || { echo "run_suite: no service checkout ($W): set SVC_TREE or paths.svcTree" >&2; exit 2; }
PW=$(cat "$T/pgpass")
URL="postgres://postgres:$PW@127.0.0.1:55432/postgres"

# A throwaway Postgres; the password comes from the env file, never from the command line.
docker rm -f svc-test-pg >/dev/null 2>&1
docker run --rm -d --name svc-test-pg -p 127.0.0.1:55432:5432 --env-file "$T/pg.env" \
	--health-cmd 'pg_isready -U postgres' --health-interval 2s postgres:18.6-alpine >/dev/null
# Wait for the health event, not in a loop.
timeout 120 docker events --filter container=svc-test-pg --filter event=health_status:healthy \
	--format '{{.Action}}' | head -n 1

NODE_BIN=${SVC_NODE_BIN:-$HOME/.nvm/versions/node/v26.15.0/bin}
export PATH="$T/wrap:$T/pathnostrip:$NODE_BIN:$HOME/tools/bin"
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.hooksPath GIT_CONFIG_VALUE_0=/dev/null
export BW_CADDY_BIN="$HOME/tools/bin/caddy" BW_GAME_DIR=${BW_GAME_DIR:-$(setting paths.gameData)}
export BW_TEST_MIND_CHECK_PROGRAM="$T/creaturemindcheck" BW_PG_BIN="$T/wrap"
export BW_TEST_POSTGRES="$URL"
[ -n "${E2E_PG:-}" ] && export BW_TEST_DATABASE_URL="$URL"
cd "$W" || exit 2
"$T/site-venv/bin/ruff" format --check . >"$T/ruff.log" 2>&1
echo "ruff format rc $?" >>"$T/ruff.log"
"$T/site-venv/bin/ruff" check . >>"$T/ruff.log" 2>&1
echo "ruff check rc $?" >>"$T/ruff.log"
"$T/site-venv/bin/pytest" -q -p no:cacheprovider -rs "$@" >"$T/pytest2.log" 2>&1
echo "rc $?" >>"$T/pytest2.log"
docker stop svc-test-pg >/dev/null
