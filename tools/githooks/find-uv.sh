# Sets OB_UV to the uv program, or to an empty value when this machine has no uv. Source this file; do not run it.
# It looks in this order: the environment variable OB_UV, uv on PATH, then the usual install folders of uv on Linux,
# macOS and Windows (~/tools/bin, ~/.local/bin, ~/.cargo/bin).
# The Python tools of the repository run with "$OB_UV" run python <script> (pyproject.toml and uv.lock).
ob_find_uv() {
	if [ -n "${OB_UV:-}" ] && [ -x "$OB_UV" ]; then
		return 0
	fi
	OB_UV=$(command -v uv 2>/dev/null || command -v uv.exe 2>/dev/null || true)
	[ -n "$OB_UV" ] && return 0
	for home in "${HOME:-}" "${USERPROFILE:-}"; do
		[ -n "$home" ] || continue
		for dir in "$home/tools/bin" "$home/.local/bin" "$home/.cargo/bin"; do
			for name in uv uv.exe; do
				if [ -x "$dir/$name" ]; then
					OB_UV=$dir/$name
					return 0
				fi
			done
		done
	done
	OB_UV=
	return 1
}
ob_find_uv || true
