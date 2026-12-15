# The parts of the merge-train scripts that differ between Windows (Git Bash) and Linux. Source this file; do not
# run it. common.sh sources it, and the scripts that do not source common.sh source it directly.

case "$(uname -s)" in
MINGW* | MSYS* | CYGWIN*) OB_ON_WINDOWS=1 EXE=.exe ;;
*) OB_ON_WINDOWS=0 EXE= ;;
esac

# The scripts call "python". When this machine has uv, this function runs the Python tools through uv with the
# pinned modules of the repository (pyproject.toml and uv.lock in the folder four levels above this file). Without
# uv, Debian and other Linux systems have python3 but no "python" command: the function gives python3 to the scripts
# and to the bash scripts that they start.
OB_PY_PROJECT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)
OB_UV=
if [ -f "$OB_PY_PROJECT/pyproject.toml" ] && [ -f "$OB_PY_PROJECT/tools/githooks/find-uv.sh" ]; then
	. "$OB_PY_PROJECT/tools/githooks/find-uv.sh"
fi
export OB_UV OB_PY_PROJECT
if [ -n "$OB_UV" ]; then
	python() { "$OB_UV" run --quiet --project "$OB_PY_PROJECT" python "$@"; }
	export -f python
elif ! command -v python >/dev/null 2>&1; then
	python() { "${OB_PYTHON3:-python3}" "$@"; }
	export -f python
fi

# A path in the form that the tools of this system read: C:/a/b on Windows, the same path on Linux
ob_path() { if [ $OB_ON_WINDOWS = 1 ]; then cygpath -m "$1"; else printf '%s\n' "$1"; fi; }

# Runs a command that starts game windows. On Linux the games go to a virtual X display (xvfb-run), so they do not
# open on the desktop and a person at the desktop cannot change their window size. One display holds all the games
# of the command. On Windows the games start with --background and the command runs as it is.
headless() {
	if [ $OB_ON_WINDOWS = 1 ] || [ "${OB_HEADLESS:-1}" = 0 ]; then
		"$@"
	else
		command -v xvfb-run >/dev/null 2>&1 || { echo "STOP: xvfb-run is not installed (Debian package xvfb)" >&2; return 127; }
		# xvfb-run starts a program file, not the python function above
		if [ "$1" = python ] && [ -n "$OB_UV" ]; then
			shift
			set -- "$OB_UV" run --quiet --project "$OB_PY_PROJECT" python "$@"
		elif [ "$1" = python ] && [ -z "$(type -P python)" ]; then
			shift
			set -- "${OB_PYTHON3:-python3}" "$@"
		fi
		# OB_XVFB tells the sim tools (sim_paths.run_headless) that they are on the virtual display already
		OB_XVFB=1 xvfb-run -a -s "-screen 0 1920x1080x24" "$@"
	fi
}

# Succeeds when the process with this id runs
pid_runs() {
	if [ $OB_ON_WINDOWS = 1 ]; then
		powershell -NoProfile -Command "if (Get-Process -Id $1 -ErrorAction SilentlyContinue) { exit 0 } else { exit 1 }" >/dev/null 2>&1
	else
		kill -0 "$1" 2>/dev/null
	fi
}

# Stops a process and every process that it started, by the process id only
stop_tree() {
	if [ $OB_ON_WINDOWS = 1 ]; then
		taskkill //T //F //PID "$(cat /proc/$1/winpid 2>/dev/null || echo "$1")" >/dev/null 2>&1
		kill "$1" 2>/dev/null
		return 0
	fi
	local child
	for child in $(pgrep -P "$1" 2>/dev/null); do stop_tree "$child"; done
	kill "$1" 2>/dev/null
	return 0
}
