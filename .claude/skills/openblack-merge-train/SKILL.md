---
name: openblack-merge-train
description: Use whenever you plan, queue, batch, run, check or clean up openblack merge-train cars, brief a merge agent, decide the next car, add a finished lane's branch to the queue, or answer "where is the merge train". Covers the queue files, batching as many cars as possible into one build, the lost-car check, merge-agent briefs, hand merges and finish cars, post-merge checks once per batch, registry renumbering and clean-up.
---

# openblack merge train

The train puts lane branches onto the main branch, one car at a time. Each car merges its branches in a fresh
worktree, builds Debug and RelWithDebInfo, runs the tests and the network checks, opens one PR and merges it. Visual
changes and deviations need the maintainer's look or sign-off first.

**Compilation is the bottleneck.** Batch as many cars as possible into ONE car: one configure, one build of each
config, one test run, one PR. Never run one car per branch when the branches can go together.

## Settings

The scripts read `.claude/openblack.local.json` through `.claude/obconfig.py` (see the example file next to it). A
worktree finds the file in the main checkout. The values the train uses:

| Value | Use |
|---|---|
| `git.remote`, `git.mainBranch` | Where lane branches and the main branch live (the scripts call them `$R` and `$M`). |
| `git.githubRepo` | The `owner/name` the PRs go to (`gh pr create -R`). |
| `paths.mergeTrain` | The train's working files (below). Not in the repository. |
| `paths.worktrees`, `paths.builds` | Where cars put their worktrees (`prm-wtb<batch>`) and the ship builds. |
| `paths.leadLog` | Each merged car appends one line here. |
| `paths.gateReference` | The gate pictures of the live web build, for the web check of each car (default `deploy-gate/reference` beside the build folders: `E:/openblack/deploy-gate/reference` on Windows). |
| `tools.obBuild` | The build tool. Default: `tools/build/ob-build` in the main checkout. |
| `tools.clangFormat` | clang-format for the automatic conflict fixes. |
| `train.extraCheck` | Optional. A script that checks the car on another machine: called with `start <worktree> <batch>` before the build, and `report <worktree> <batch>` after it. A failed report stops the car. |
| `train.linuxGccServer` | `true` or `false` (default `false`). When true, each car builds openblack-server and the desktop game openblack on Linux GCC 13 in WSL (`scripts/linux_gcc_server.sh`: preset `ninja-multi-vcpkg-shipping`, Release, the component `-Werror`, the repository overlay ports) after the ship build, and stops with exit 19 on a compile error. Also `train.linuxGccDistro` (WSL distribution, empty = default), `train.linuxGccDir` (warm cache in the WSL file system, default `/root/openblack-gcc`: src, vcpkg clone, build tree, vcpkg binary cache) and `train.linuxGccJobs` (ninja jobs, empty = all). |
| `train.aiSoak` | `true` or `false` (default `false`). When true, each car plays the short AI soak after the 3-client net check (`scripts/ai_soak_car.sh`: TwoGods with computer gods only for 2000 turns and the 32-god map for 1200 turns, with desktop observers on the car's RelWithDebInfo build). It is a report only: the result is in `car-aisoak.log` (moved to `carlogs/batch<name>-car-aisoak.log`) and the step never stops a car, whatever the exit code (0 pass or skipped, 2 no build, 20 a game parted, 21 no result, 22 the time limit of 40 minutes ended it, with an `AI SOAK: FAIL` line). It adds about 7 to 10 minutes to a car. |

Run `uv run python .claude/obconfig.py shell` to see the values the scripts get.

## The game of a car

A car belongs to the base game or to Creature Isle (CI). No game means base, so old queue lines stay as they are.

- The line of a Creature Isle car in `queue_all.txt` has the word `game=creature-isle` after the branch. Its PR body in
  `prs/<short>.md` has the line `Game: creature-isle`. One of the two is enough. Two different games stop the batch.
- A Creature Isle car goes only in a batch that says so: `4200 cia game=creature-isle <short:branch> ...`. A `finish` line
  takes the same word. `batch.sh` reads the games first. It stops with exit 26, before any worktree or build, when a
  batch with no `game=` holds a Creature Isle car, when an id is not known, or when a branch name starts with `ci-` and
  no game is named. For a `ci-` branch that is not of Creature Isle, write `game=base` in its queue line.
- A batch of Creature Isle can also hold cars of the base game that it needs. Prefer two batches.
- The PR title of such a batch has `[CI]`, and its body names the game of each lane. Each other batch body says "Game:
  Base game (BW)." A lane PR body can name its game in either form: the id (`Game: base`, `Game: creature-isle`) or the
  label form of the train ("Game: Base game (BW).", "Game: Creature Isle (CI)."). Any other text stops the car with
  exit 26. `check_lost.sh` shows `game=creature-isle` after a lost car.
- Before a Creature Isle batch merges, the merge agent makes sure that the PR bodies have the proof that the world hashes
  of the base game did not change. The post-merge checks run on the base game for each batch.

## Windows and Linux

The scripts run in Git Bash on Windows and in bash on Linux. `scripts/platform.sh` holds the differences: the program
suffix (`.exe` or none), a `python` command on systems that have only `python3`, `ob_path` (cygpath on Windows only),
`headless` and the stop of a process tree by its own process id. On Linux:

- `tools.obBuild` and `ob-web` build with GCC (ob-build) and Emscripten from `tools.emsdk` (default
  `~/tools/emsdk-6.0.13`). Every game of a check draws on a virtual X display: `headless` runs the command under
  `xvfb-run`, and each sim tool starts itself again under `xvfb-run` (`tools/sim/sim_paths.py` `run_headless`;
  `OB_HEADLESS=0` keeps the desktop display). The Debian packages `xvfb`, `python3-pil` (uz_shots.py) and `chromium`
  (the web check) must be installed.
- The "Linux GCC server" step (`train.linuxGccServer`) is skipped: the car's Debug, RelWithDebInfo and ship builds
  are GCC builds already.
- The web check finds Chrome or Chromium on PATH (`OB_CHROME` names another) and runs WebGPU on Vulkan.
- The wrappers in `paths.mergeTrain` (`run_queue.sh`, `batch.sh`, `car_finish.sh`, `check_lost.sh`) run the scripts
  of the main checkout. `OB_TRAIN_SCRIPTS` names another scripts folder, and `OPENBLACK_CONFIG` another settings file
  (for example one whose `tools.obBuild` is the ob-build of a worktree), for a car that brings its own train changes.

## Files

Scripts, in this skill's `scripts/` folder (call them by their full path from any directory):

| Script | Use |
|---|---|
| `run_queue.sh <queue file>` | Runs each line: `batch.sh`, or `car_finish.sh` for a `finish` line. Plain background command, once. |
| `batch.sh <n> <batch> <short:branch>...` | Merges every branch of the line onto the main branch. test/CMakeLists.txt, docs tables, testbed and include-only conflicts are resolved automatically. A branch with other conflicts is LEFT OUT and the train stops. |
| `car_finish.sh <n> <batch> <short:branch>...` | Finishes a hand-merged car in `<worktrees>/prm-wtb<batch>`. |
| `car_checks.sh` | The checks, PR and merge that both of the scripts above use. Not called directly. After the merge, it moves the car's worktree to the merge commit, builds the game and the server again (only the build id compiles, then two links) and stores them, so that the stored build of a commit has the build id of that commit (`ob-build store` refuses another id; `ob-build store-check` tells). Its RelWithDebInfo test step runs the tests that match `oracle|x87|sweep|bit|landgen_players`; `landgen_players` is the eight ctest entries of the landgen player tests, and their two full-land tests skip themselves in Debug. |
| `format_check.sh <worktree>` | The format step of each car, run first in `car_checks.sh` before any build: every C++ file the car changes against the main branch (src, apps, components, test, minus `.clang-format-ignore`) must pass clang-format 17 `--dry-run --Werror` (found like the pre-commit hook; no other version is used), and every Python file it changes must pass `ruff format --check` and `ruff check` through uv (`tools/githooks/ruff-gate.sh`). FAIL stops the car (exit 21, or 22 if clang-format 17 or uv is missing). The scripts run every Python tool through uv (`python` in `platform.sh`). `tools/githooks/pre-merge-commit` runs the same check for merge commits that git makes. |
| `tidy_check.sh <worktree> <build dir> [web build dir]` | The tidy step of each car, run after the configure and before the first build: clang-tidy 17 on the lines that the car changes against the main branch (`tools/githooks/tidy_gate.py range --strict`, with the compile database of the car's own build folder). A finding on a changed line, or a `NOLINT` without a check name or a reason comment, stops the car (exit 23). A missing clang-tidy 17, a missing `compile_commands.json` or a file that takes more than 900 s stops the car too (exit 24). A finding on a line that the car did not change never stops it. A changed file of `src/Web` is checked with the compile database of the web build (the third argument): `car_checks.sh` configures the web build in the folder of the web check (`ob-web configure`) before the tidy step, only when the car changes `src/Web`. |
| `ai_soak_car.sh <worktree> [bin folder]` | The short AI soak of one car (see `train.aiSoak`). Results in `<paths.mergeTrain>/tmp/ai_soak/<worktree name>/<date>/`. Run it by hand the same way. It ends on its own after 40 minutes (`OB_AI_SOAK_LIMIT_MIN`), stops only its own runner and programs, and streams the runner log to the car log. |
| `ai_soak_night.sh [hours] [worktree] [bin folder]` | The night soak: many long games with computer gods (every land x seeds 1..3 x AI seeds x both modes, up to 18000 turns, 2 observers) for the hours given (default 8). No scheduler starts it: run it by hand when the machine is free, for example `bash .claude/skills/openblack-merge-train/scripts/ai_soak_night.sh 8` (the tree is the main checkout and the games come from the master store unless you pass them). Results in `<paths.mergeTrain>/ai-soak-night/<date>/`, a table at the end of `merge-train_handover.md`, and one "AI soak part" line with the repro line in `queue_handover.md` for each part. Only one night soak runs at a time. |
| `car_game.py <train folder> <batch game> <short:branch>...` | Tells the game of each car of a batch, and refuses a wrong mix (exit 26). `batch.sh` and `car_finish.sh` call it. |
| `check_lost.sh` | Lists unmerged cars missing from both order files. Run before you choose the next work. The output must be empty. |
| `prep_hand.sh`, `post_hand.sh` | Start and end a hand car, with vanilla-bugs row renumbering (`old:new`). |
| `nc3_check.sh <worktree> <build dir>` | The 3-client net check of each car. |
| `web_check.sh <worktree> <web build dir> <out>` | The web check of each car: one Release web build (`ob-web`), then the web part of the pre-deploy gate on WebGPU with the gate reference (`paths.gateReference`, default `deploy-gate/reference` beside the build folders): OK answers the first question, Land 1 draws with colours like the live build, no graphics device error in the console. FAIL stops the car (exit 18); the web build folder `prm-wtb<batch>-web` stays for a look, else it is deleted. About 7 to 10 minutes more for each car (a web build of about 4 minutes with a warm cache, then a gate run of 3 to 6 minutes). |
| `post_merge_checks.sh <worktree> <new bin> <reference bin> <out> [ctest regex]` | The post-merge checks of one batch in one run (pixels, server_check Land 1, the mpm_2p_1 and TwoGods net_checks, `net_plain_check.sh`, 3 repeat sims, the load at turn 500, save_sweep, and the car tests of the regex). Each check writes `<out>/<name>.txt` with an `rc` line; the last line is `ALLFIN`. Run it in the background. |
| `uz_shots.py <ref exe> <new exe> <out dir>` | The pixel check of old against new master (needs `paths.gameData` and Pillow). The programs are `openblack.exe` on Windows and `openblack` on Linux, for example `<builds>/master-bin/<commit>/RelWithDebInfo/openblack`. |
| `resolve_*.py`, `union_conflicts.py`, `includes_only.py`, `fix_kind_names.py`, `hunk.py`, `sort_rows.py` | Conflict helpers. `hunk.py` resolves one conflict block by hand. |

A car that stops with exit 23 (tidy) has a finding on a line that one of its lanes changed. The output lists each
file, line, text and check name. Fix it on the lane branch, or in the car worktree if the lane is closed, then run the
queue line again:

1. Change the code so that the check passes.
2. If the code must stay, add `NOLINT(check-name)` and a reason comment on the same line or the line before.
3. Do not turn the check off in `.clang-tidy` and do not leave out the lane.

A car that stops with exit 24 cannot run the check. Set `tools.clangTidy17Dir` (the folder with clang-tidy 17) in
`.claude/openblack.local.json`, or fix the build folder, then run the queue line again. Details: `tools/githooks/README.md`.

Working files in `paths.mergeTrain`Working files in `paths.mergeTrain` (each developer's own; not in the repository):

| File | Use |
|---|---|
| `queue_all.txt` | Every car ever queued: `<n> <batch> <short:branch> [game=creature-isle] (notes: deps, looks, holds)`. Add a line when a lane finishes. |
| `priority_order.txt` | The order the lead takes cars in. Every unmerged car must be here or in `lost_ignore.txt`. |
| `lost_ignore.txt` | Unmerged cars that are not lost, each with its reason (carried by car N, already in, dropped, held). |
| `batches_<date>.txt` | The batch lines to run: `<n> <batch> [game=creature-isle] <short:branch> <short:branch> ...` |
| `queue_one.txt` | The one line run_queue runs now. Written by the merge agent only. |
| `prs/<short>.md` | Each lane's PR body; the batch PR joins them. |
| `carlogs/` | Step logs per batch (`batch<name>-car-*.log`, `queue-<name>.log`). |

Handovers (`paths.handovers`): `merge-train_handover.md` (one section for each car or batch), `queue_handover.md`
(questions and answers), the lead log, `batch_merge_brief.md` (the merge agent's steps), `refresh_registry.txt`
(registry row numbers that refresh and merge agents claimed).

## The lead's loop

1. Run `check_lost.sh`. Any line means a car fell out of the order: put it in `priority_order.txt` (respect its
   "after N" notes) or in `lost_ignore.txt` with a reason.
2. Take the unmerged cars from the TOP of `priority_order.txt` that have no unmet hold: look approved
   (`<looks>/<branch>.json` status "approved"), no open deviation sign-off, dependencies ("after N", "contains N")
   met or in the same batch.
3. Group them into as few batch lines as possible (8-11 branches is fine). Keep a dependency before its dependents in
   the same line. Use a new train number and the next free batch name for each line. Write the lines to
   `batches_<date>.txt`.
4. Old branches (2+ days behind the main branch, or known conflicts): first run refresh agents in parallel. Each
   merges the main branch into its branches, resolves conflicts, renumbers registry rows, builds, tests and pushes.
   Then the train merges them with no hand merge.
5. Start ONE merge agent (a cheaper model is fine) for the batch file with the brief below. Only one run_queue may
   run at a time.
   **Batches overlap.** Start the next batch's merge agent as soon as the previous batch's PR merges. Do not wait
   for its checks after the merge or its clean-up: they run at the same time as the next build. If those checks
   fail, the next batch may already be on top of the fault: find the fault with one build of each merge.
6. When it reports: tell the maintainer the PR numbers, the new main hash, the checks and anything left out. Say if
   `src/Inspector` changed (then the inspector MCP server must reconnect, `/mcp`). Delete finished lanes' worktrees
   and builds, and run `check_lost.sh` again.

## Merge agent brief

Point it at: `CLAUDE.md`, the lane rules, `batch_merge_brief.md` if you keep one, the last car sections in
`merge-train_handover.md`, the batch file, and each car's queue_all line, PR body and lane handover. Name the current
main hash. Its steps:

1. Check that no run_queue runs (by process and PID). Copy ONE batch line to `queue_one.txt`; start
   `run_queue.sh queue_one.txt` once.
2. LEFT OUT branches: hand merge ALL of them together in `<worktrees>/prm-wtb<batch>` (read the conflicting main
   commits; keep the main branch's later work plus the car's change), commit, write
   `finish <n> <batch> <every left-out short:branch>` to `queue_one.txt`, and run run_queue once more. A finish line on
   the command line does nothing: it must go through the file.
3. nc3 (3-client) failure: run `nc3_check.sh` again by hand once. If it fails again, stop and report. Extra check
   failed: an outage (unreachable, timeout) runs again by hand, then finishes; a real failure stops. A test failure:
   find the branch (build without it), drop it from the line, run the rest again, and report it.
4. As soon as the PR merges, release the merge build lock and tell the lead the PR number and the new main hash, so
   the next batch can build. Do not touch the next batch's worktree or builds.
   Post-merge checks ONCE per batch on the new main branch (`scripts/post_merge_checks.sh` runs them all): `uz_shots.py` pixels old against new (name the car that
   explains each changed scene), server_check Land 1 100/100, net_check mpm_2p_1 with 2 clients for 2000 turns, a
   TwoGods all-computer net_check with 2 observers, plus any car-specific check from its queue line.
   Also run `scripts/net_plain_check.sh <worktree> <bin folder> <out folder>` once (exit 0 needed). It is the
   mpm_2p_1 net_check with no `--hash-parts` or `--hash-fields`, so the clients hash as the live clients do. Only
   this run finds a frame step that changes the synced world (Sentry OPENBLACK-N). The runs with the hash options
   hash in the turn and do not find it. When the window of a client changes size in the run (a person or a program
   on the desk), the hand input plays at other points: net_check gives exit 3 and the script runs one time more in
   `<out folder>/again`. Only the result of that run counts.
5. Write one "Batch <n>" section in `merge-train_handover.md`. Remove the merge worktree, its build (also
   `prm-wtb<batch>-web` and `prm-wtb<batch>-ship` if they stay) and the local batch branch (keep the remote branches).
   No `rm -rf` on globs.

## Registry rows

Two branches often use the same next free row in `docs/deviations.md` or `docs/vanilla-bugs.md`. Keep the main
branch's rows, give the car's rows the next free numbers, record each claim in `refresh_registry.txt`, and fix every
reference (code comments, tests, docs, the PR body in `prs/`). A renumbered deviation keeps its text and its sign-off.
Creature Isle has tables of its own in `docs/creature-isle`, with rows CI-1, CI-2 and so on. The scripts renumber them in
the same way (`post_hand.sh ... CI-3:CI-5`), and a row in the table of the other game is an error. Write the full id in
`refresh_registry.txt`, for example "deviations CI-4".
Never take a number another open branch holds (for example a deviation signed on a car that is not yet merged).

## Rules that always apply

- Never edit the main checkout by hand; never force-push or amend a pushed commit.
- Commits: your own git identity, strict STE, no attribution line in commits or PR bodies (skill `openblack-commit-check`).
- A refused command is not tried another way: stop and report it.
- Visual changes need an approved look before their car runs; deviations need the maintainer's sign-off.
  Vanilla-faithful choices need no ask (record "ANSWERED by the lead").
- Games run with `--background` and `-n`; stop processes only by their own PID.
- Keep the machine inside its load limits (`load` in the settings). Builds and checks continue while memory use is
  below 95%; at 95% or more, wait before the next step.
