#!/usr/bin/env python3
"""Write the act secrets file of the local deploy.

usage: uv run python tools/deploy/local/mksecrets.py <out file>
       uv run python tools/deploy/local/mksecrets.py --check

It prints only the names of the secrets, never a value. run.sh and build-v2.sh remove the out file at the end.
--check reads all the sources and prints the names that it finds, but writes no file.

The API tokens are in the file $BW_API_TOKENS, else paths.apiTokens of .claude/openblack.local.json:
  "backblaze": {"key_id", "application_key"} -> B2_APPLICATION_KEY_ID, B2_APPLICATION_KEY;
  "digitalocean" (a string) -> DIGITALOCEAN_FIREWALL_TOKEN.
The other secret files are in one folder: $BW_DEPLOY_SECRETS, else paths.deploySecrets, else ~/.config/bwgame-deploy
(keep it mode 700):
  bwgame/ssh/github_deploy_ed25519   the deploy key of the workflows
  bwgame/ssh/known_hosts             the host key of the droplet
  sentry/openblack.dsn               optional, the Sentry DSN of the openblack project
  sentry/auth.token                  optional, the Sentry auth token for the debug file upload
"""

import json
import os
import stat
import sys
from pathlib import Path


def setting(key):
    """One value of the settings (.claude/obconfig.py), or None"""
    sys.path.insert(0, str(Path(__file__).resolve().parents[3] / ".claude"))
    import obconfig

    config, _ = obconfig.load()
    return obconfig.lookup(config, key)


def read_secrets():
    """The secret values by name, and the notes for the person (names only)"""
    notes = []
    root = (
        os.environ.get("BW_DEPLOY_SECRETS")
        or setting("paths.deploySecrets")
        or os.path.expanduser("~/.config/bwgame-deploy")
    )
    if not os.path.isdir(root):
        sys.exit("mksecrets: no secrets folder " + root)
    if os.stat(root).st_mode & (stat.S_IRWXG | stat.S_IRWXO):
        notes.append(f"note: the secrets folder {root} can be read by other users; use chmod 700")
    tokens = os.environ.get("BW_API_TOKENS") or setting("paths.apiTokens")
    if not tokens or not os.path.isfile(tokens):
        sys.exit(f"mksecrets: no API tokens file ({tokens!r}): set BW_API_TOKENS or paths.apiTokens")
    d = json.load(open(tokens, encoding="utf-8"))
    missing = [k for k in ("backblaze", "digitalocean") if not d.get(k)]
    if missing:
        sys.exit("mksecrets: " + tokens + " has no value for: " + ", ".join(missing))
    ssh = os.path.join(root, "bwgame", "ssh")
    vals = {
        "B2_APPLICATION_KEY_ID": d["backblaze"]["key_id"],
        "B2_APPLICATION_KEY": d["backblaze"]["application_key"],
        "DIGITALOCEAN_FIREWALL_TOKEN": d["digitalocean"],
        "BW_DEPLOY_SSH_KEY": open(os.path.join(ssh, "github_deploy_ed25519"), encoding="utf-8").read(),
        "BW_DEPLOY_KNOWN_HOSTS": open(os.path.join(ssh, "known_hosts"), encoding="utf-8").read(),
    }
    # build-game.yml gives the Sentry DSN to the web and server builds (OPENBLACK_SENTRY_DSN)
    dsn_file = os.path.join(root, "sentry", "openblack.dsn")
    if os.path.exists(dsn_file):
        dsn = open(dsn_file, encoding="utf-8").read().strip()
        if dsn:
            vals["SENTRY_DSN"] = dsn
    if "SENTRY_DSN" not in vals:
        notes.append(f"note: no SENTRY_DSN (missing or empty {dsn_file}); the builds will have no DSN")
    # deploy-game.yml gives the debug file of the web build to Sentry with this token
    token_file = os.path.join(root, "sentry", "auth.token")
    if os.path.exists(token_file):
        token = open(token_file, encoding="utf-8").read().strip()
        if token:
            vals["SENTRY_AUTH_TOKEN"] = token
    if "SENTRY_AUTH_TOKEN" not in vals:
        notes.append(
            f"note: no SENTRY_AUTH_TOKEN (missing or empty {token_file}); the Sentry debug upload does nothing"
        )
    return vals, notes


def main():
    if len(sys.argv) != 2 or sys.argv[1] in ("-h", "--help"):
        sys.exit(__doc__)
    vals, notes = read_secrets()
    for note in notes:
        print(note)
    if sys.argv[1] == "--check":
        print("check: found", len(vals), "names:", ", ".join(vals))
        return
    out = sys.argv[1]
    os.makedirs(os.path.dirname(out) or ".", mode=0o700, exist_ok=True)
    fd = os.open(out, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as f:
        for k, v in vals.items():
            # An act secrets file is a dotenv file: a value with more than one line goes in quotes
            f.write(k + "=" + json.dumps(v) + "\n")
    print("wrote", len(vals), "names:", ", ".join(vals))


if __name__ == "__main__":
    main()
