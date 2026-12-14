#!/bin/sh
# usage: run.sh service|game
# This script DEPLOYS TO PRODUCTION. Run it only on the user's word.
#
# It runs the deploy workflow of a local-act clone of bwgame-service (made by make_local_clone.py) with act. The
# secrets file of mksecrets.py goes on a tmpfs or in a folder of mode 700, never on the shared disks, and the script
# removes it at the end. It never prints a secret value.
#
# Settings (environment): CLONE (the clone folder name under WORKTREES, default bwgame-local-deploy-1), TAG (log name
# suffix), REF and TARGET (game), SERVICE_REF (service, default master). The folders come from settings.sh.
set -u
case "${1:-}" in
service | game) ;;
*)
	sed -n '2,10p' "$0" | sed 's/^# \{0,1\}//'
	[ "${1:-}" = --help ] || [ "${1:-}" = -h ] && exit 0
	exit 2
	;;
esac
HERE=$(cd "$(dirname "$0")" && pwd)
# act needs the Docker socket; this login may not have the docker group yet
if ! docker info >/dev/null 2>&1; then exec sg docker -c "sh '$HERE/run.sh' '$1'"; fi
. "$HERE/settings.sh"
need DEPLOY_LOGS DEPLOY_WORK WORKTREES
S=$DEPLOY_LOGS
SECDIR=${XDG_RUNTIME_DIR:-$HOME/.cache}/bwgame-deploy-secrets
SEC=$SECDIR/deploy.secrets
export PATH="$PATH:$HOME/tools/bin"
cd "$WORKTREES/${CLONE:-bwgame-local-deploy-1}" || exit 1
mkdir -p "$S"
(umask 077; mkdir -p "$SECDIR")
ob_python "$MKSECRETS" "$SEC"
if [ "$1" = service ]; then
	act workflow_dispatch -W .github/workflows/deploy-service.yml -j deploy --input service_ref="${SERVICE_REF:-master}" \
		--input deploy_now=true --secret-file "$SEC" --actor raffclar --pull=false \
		-P ubuntu-24.04=catthehacker/ubuntu:act-24.04 >"$S/act-service-live${TAG:-}.log" 2>&1
fi
if [ "$1" = game ]; then
	act workflow_dispatch -W .github/workflows/deploy-game-local.yml -j deploy --input openblack_ref="${REF:?}" \
		--input target="${TARGET:-both}" --input deploy_now=true --secret-file "$SEC" --actor raffclar --pull=false \
		-P ubuntu-24.04=catthehacker/ubuntu:act-24.04 --container-options "-v $DEPLOY_WORK/out:/out:ro" \
		>"$S/act-game-live${TAG:-}.log" 2>&1
fi
echo "exit $?" >>"$S/act-$1-live${TAG:-}.log"
rm -f "$SEC"
rmdir "$SECDIR" 2>/dev/null
echo "secrets removed: $([ -e "$SEC" ] && echo NO || echo yes)" >>"$S/act-$1-live${TAG:-}.log"
