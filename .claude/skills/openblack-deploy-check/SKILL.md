---
name: openblack-deploy-check
description: Use in every openblack deploy lane (web client and game server of bw.zanidrak.com) and in every rollback. Before the game deploy, run the pre-deploy gate on the tars that will ship; it starts the web build in headless Chrome on WebGPU and WebGL 2, tests that the land drew and the console is clean, and plays the Linux server against a desktop client. Right after the deploy, run the post-deploy checklist once (health answers, play version, one live web visit, Sentry, rollback note). Also use when a brief asks "did the deploy work", "check the live build" or for a deploy brief template.
---

# openblack deploy check

A deploy can pass every workflow check and still ship a broken game. Web 551d052b4 did: the land textures could not
bind on WebGPU, every frame was black, and nothing crashed, so Sentry saw nothing (web-sp-black-1). This skill has two
parts. Both print one line for each item and exit non-zero when an item fails.

**Which game:** this check is for the base game. The live site, the gate pictures and the server are of the base game. A
build for players contains the Creature Isle code, but it must refuse to start it until the user gives Creature Isle its
own go-live. Do not deploy Creature Isle and do not use its files in the gate before that. When the switch exists, add
two items to the gate: the shipping build refuses `creature-isle`, and the server tells its game. A deploy report that
names no game is about the base game.

Scripts (in `scripts/` beside this file; run them from your own worktree of openblack, which gives
`web/scripts/cdp-run.mjs` and `tools/sim/net_check.py`):

| Script | Use |
|---|---|
| `pre_deploy_gate.py` | Part 1, on this computer only, before the game deploy. |
| `post_deploy_check.py` | Part 2, one pass right after the deploy. |
| `gate_serve.py` | Serves the unpacked web tar with the headers of the live site (the gate starts it). |
| `gate_checks.py` | The pure checks (console, pictures, lockstep lines); `test_gate_checks.py` tests them. |

## Part 1: the pre-deploy gate

On Linux use `python3 -I` and the `/mnt/dev_1/openblack` paths. The scripts find the desktop build of the commit
(`openblack` and `openblack-server`, no `.exe`), the default tars and the work folder by themselves.

Run it on the tars that the build script of the bw-tools repo (private) made, after the tar checks of the deploy brief and before the game deploy:

```
uv run python -I .claude/skills/openblack-deploy-check/scripts/pre_deploy_gate.py \
    --tars E:/openblack/scratch/live-deploy-4/out \
    --reference E:/openblack/deploy-gate/reference --work E:/openblack/scratch/deploy-gate/<lane>
```

- Memory must be below 95 %; the gate waits before each Chrome run and the network game. Run one gate at a time; it
  starts one Chrome and one desktop game at a time and stops them itself.
- It takes about 25 minutes: two Chrome runs (WebGPU and WebGL 2, each Land 1 then a skirmish) and one network game
  of 300 turns.
- No test report reaches the live Sentry project. The shipping server and web builds have the live DSN in them. The
  gate gives the server and the desktop client `SENTRY_DSN=off`, which stops all the reports, also the reports to the
  DSN of the build. The content policy of the local page blocks the browser reports. Never run a shipping server tar
  outside the gate without `SENTRY_DSN=off`: an empty value uses the DSN of the build. A
  local test on 2026-11-18 made the Sentry issue OPENBLACK-P ("Desync: GameStanding") that way.
- The merge train runs the web items of the gate for each car on WebGPU, on the page folder of a web build in place of
  the tar (`--web-page <web build>/bin/Release --renderers webgpu --reference <the reference>`, through `web_check.sh` of the skill
  openblack-merge-train).
- If the gate prints FAIL, STOP. Do not deploy, do not edit or skip an item, and report the gate output. The
  screenshots, `console.log` and `page-log.txt` of each run are in the work folder.

Items:

| Item | PASS when |
|---|---|
| web: tar unpacks with version.txt | `openblack.wasm` and `version.txt` are in the tar. |
| web: served with the live headers | The local server gives COOP, COEP, CORP, the content policy, nosniff and the MIME types of the site's Caddyfile. |
| web `<renderer>` land1: game started | The page as a player gets it: the name box, the first question of Land 1 (shot `question`), then a click on OK and the start of the story 20 seconds later (shot `past`). |
| `...`: drew with the selected renderer | The page log names an adapter of the selected renderer, and the game log has no line that the renderer did not start. Without this item, a run that falls back to WebGL 2 passes as WebGPU. |
| `...`: OK answered the first question | The game log has the answer to the question ("The player answered the start-of-game question"). The gate finds OK by its black arrow in a screenshot: a build with the developer tools has a fifth answer and a taller box, so OK is lower there. Builds before web-gate-land1-1 do not write the line. |
| `... <shot>`: land drew | At least 50 % of the pixels are lit and 5 % have land colours. With `--reference`, the colours are like the same shot of the live build (likeness 0.35 or more). |
| `...`: console clean | No console error (the 404 of `developer-tools.txt` is normal), no WebGPU or WebGL validation message, no uncaught exception, no worker load error. |
| `...`: every page file answered | The local server answered each request of the page (no 404 other than `developer-tools.txt`). |
| `...`: frame time | The page counts the frames of the game; the gate keeps the time of each frame for 10 seconds (more than 50 frames). The numbers are headless Chrome: compare them only with the reference run. |

| `web <renderer> skirmish: started from the main menu` | After Land 1, the run goes on as a player does, with no developer option: Continue on the advisors' lines, Escape for the main menu, Start Skirmish Game, the second land of the skirmish box (Death Comes To Those That Wait with the game folder of this computer), Start Game. The game log says that the skirmish starts (the detail names the land). Shots `menu`, `skirmish-box`. |
| `web <renderer> skirmish skirmish: land drew` | The shot `skirmish`, 30 seconds after the start, as for Land 1. |

A shipping page takes no developer arguments, the game ignores `-SKIRMISH` on the web, and a shipping game has no
--landgen (a developer option). So the gate reaches the skirmish through the menu, as a player does. The path takes
about 6 minutes for each renderer. `--land1-only` leaves it out (the merge train does).
| server: tar unpacks | `openblack-server`, `crashpad_handler` and `version.txt` are in the tar. |
| server: starts in the Linux image | `openblack-server --version` runs in `catthehacker/ubuntu:act-24.04`, the image of the local act runs (`docker run --rm --pull=never`; the gate never downloads it). WSL Ubuntu 22.04 cannot run the server: its glibc is 2.35, and the server needs 2.38. |
| server: build id and codec | The build id of the Linux server (such as `0.1.0+9f73a40c4184/codec36`) is the build id of the desktop build of the same commit (`ob-build master --config RelWithDebInfo <sha>`). |
| (trap) | Stores made before deploy-tools-2 can keep a merge-train car's build under the merge commit (551d052b4 holds the build of `225585f9f`: the same files, another build id). The server refuses such a client, so the gate stops the server part with FAIL. Now `ob-build store` refuses a build with another commit's id, the train builds again at the merge commit before it stores, and `ob-build master` builds again a stored build with another id. `ob-build store-check --config RelWithDebInfo <sha>` tells if a stored build has the id of its commit. If you cannot wait for a build of the master store, build a client of exactly the commit (a worktree at the commit, `ob-build build --config RelWithDebInfo openblack openblack-server`) and give `--client-bin <build>/bin/RelWithDebInfo`. |
| server: ready | The server log has its listen line (TLS on a port of 127.0.0.1). |
| server: one desktop client plays 300 turns in step | `net_check.py --server-linux` on `Online Maps/mpm_2p_1.map`: the server compared the checksums of the 300 turns (30 with the interval of 10 turns of a build for players), all the same, no resume, and the client agrees. |
| pair | The web and the server tars are the same commit. |

The reference: after a deploy whose post-deploy check passed, save the gate pictures of that build with
`--save-reference E:/openblack/deploy-gate/reference` (run the gate again on the same tars, or copy `measures.json` and
the PNG files of its work folder). Never save a reference from a build that failed.

## Part 2: the post-deploy checklist

Run it once, right after the game deploy (or the service deploy) ends with exit 0:

```
uv run python -I .claude/skills/openblack-deploy-check/scripts/post_deploy_check.py \
    --deploy-log E:/openblack/scratch/bwgame-live-deploy/act-game-live<TAG>.log --since <deploy start, UTC ISO>
```

One pass only: each item is one request. Never repeat it in a loop, and never use it as a load test. Every item runs
signed out: there is no test account and no sign-in. A STOP line is an item that cannot run (for example, no deploy
log was given). A STOP item is not a fault: when no item fails, the summary line says PASS and the exit code is 0. When an item fails, the summary says FAIL and the exit code is 1.

| Item | What it does |
|---|---|
| deploy log | The installed web and server labels and the game build id in the act log are the commit of the tars, and the workflow says "every check passed". No SSH. |
| service answers | One GET of `/`: 302 to `/account/login/`. The site has no public health address: the panel health (`/admin/panel/api/health`) needs a staff account with 2FA, and the push `/healthz` is inside the container only. |
| play gate answers | One GET of `/play/openblack.wasm` signed out: 401. |
| Sentry | `sentry issue list zanidrak/openblack --json` (`sentry.exe` on Windows): no issue first seen after `--since`. Older issues with new events are listed for the lead. |
| rollback note | The `out-prev-*` folders with a matched web and server pair, and the deploy line (bw-tools repo, private) to put the newest one back. A rollback needs the user's word. |

A service deploy (the Deploy service workflow) installs no game tars. The script sees this when the
act log has lines of "Deploy service/". Then the deploy log item is "service deploy installed the service ref": it
passes when the log names the service commit that was deployed, the workflow says "every check passed" and the job
succeeded. Give `--service-ref <commit>` to make the item check that the deployed commit is that commit. The tars are
not read. The rollback note names the service commit that was live before the deploy, and the Deploy service workflow
with `service_ref` set to that commit puts it back (only on the user's word). The game web and server builds stay as
they are. When the live commit before the deploy is the same commit, the log has no earlier commit, and the note
says so. The script does not stop when a log has no commit or the tars are missing: the item gives FAIL or STOP.

The web client and the game server list are not part of this check: they need a signed-in account, and the project has no test account. The pre-deploy gate (part 1) tests the web client before the deploy.

## How a deploy lane uses this skill

When GitHub Actions cannot run the deploy workflows because of the account's billing, the lane deploys from the
local machine with `run.sh` of the bw-tools repository (private), as the user decided on 2026-12-16. The steps below
stay the same. The user must still ask for the deploy.

1. Build the tars with the build script of the bw-tools repo (private), and do the tar checks of the brief.
2. Run part 1 on `out/`. FAIL: stop and report. PASS: put the gate summary line in the handover.
3. Run the deploy script of the bw-tools repo (private) for the game as the brief says.
4. Run part 2 once (for the service deploy, give the service act log). FAIL: report at once with the rollback note; roll back only on the user's word.
5. When part 2 passes, save the gate pictures as the new reference.

The deploy brief template (`E:/openblack/handovers/live-deploy-10_brief.md` style) has the gate as a step between the
build and the game deploy, and part 2 as the check step.
