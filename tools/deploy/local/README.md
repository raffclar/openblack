# Local deploy tools (act)

These scripts build and deploy the web game and the game server of bw.zanidrak.com from this computer with
[act](https://github.com/nektos/act), on a local clone of the private repository raffclar/bwgame-service. GitHub
Actions does not run the deploys of this project. **A deploy runs only on the user's word.** The brief of a deploy lane
(handovers/live_deploy_template_linux_brief.md) gives the steps and the checks.

| File | Use |
|---|---|
| `make_local_clone.py` | Makes a new local-act clone of bwgame-service at a ref, under `paths.worktrees`. It writes `.actrc` and `deploy-game-local.yml` and makes the local act changes to the workflows. It commits nothing. |
| `apply_local_act.py` | Makes the local act changes to `build-game.yml` and `deploy-game.yml` of a clone that is there already. |
| `build-v2.sh` | Builds the web and the server tars of one openblack commit with act. It does not deploy. |
| `run.sh` | **Deploys** the service or the game with act. Only on the user's word. |
| `mksecrets.py` | Writes the act secrets file from the secret files of this computer. It prints the names only. `--check` reads the sources and writes nothing. |
| `settings.sh` | The folders of the shell scripts (sourced by them). |

`tools/deploy/local_act.py` is a newer form of the local act changes (with a `--sha` for the deploy file). The scripts
here are the ones that the Linux deploy brief names.

## Settings

The folders come from `.claude/openblack.local.json` (read through `.claude/obconfig.py`). An environment variable of
the same use replaces a value.

| Setting | Environment | What |
|---|---|---|
| `paths.worktrees` | `WORKTREES` | The folder of the service clones (`CLONE` is a folder name in it). |
| `paths.deployWork` | `DEPLOY_WORK` | The build tars (`out/`), the act artifacts and `build-v2.log`. |
| `paths.deployLogs` | `DEPLOY_LOGS` | The act logs of `run.sh` (`act-game-live<TAG>.log`). |
| `paths.deployMirror` | `DEPLOY_MIRROR` | The bare openblack mirror (`ob.git`) that the act builds clone from. |
| `paths.apiTokens` | `BW_API_TOKENS` | The JSON file of the API tokens (Backblaze, DigitalOcean). |
| `paths.deploySecrets` | `BW_DEPLOY_SECRETS` | The folder of the key files (default `~/.config/bwgame-deploy`, mode 700). |

No secret value is in this folder or in the settings file. The secrets stay in the files above, and the scripts read
them at run time. The secrets file of act goes to `$XDG_RUNTIME_DIR` (a tmpfs) and the scripts remove it at the end.

## Dry checks

These checks start no act run and no deploy:

    sh tools/deploy/local/run.sh --help
    sh tools/deploy/local/build-v2.sh --help
    uv run python tools/deploy/local/make_local_clone.py --help
    uv run python tools/deploy/local/mksecrets.py --check
