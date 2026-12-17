# Deliberate deviations from Creature Isle

This file is for Creature Isle (CI), the expansion of Black & White. The list of the base game (BW) is
[`docs/deviations.md`](../deviations.md), and its rules apply here too: each row needs the sign-off of the user.

- The row numbers are CI-1, CI-2 and so on. A number of the base list never goes here.
- A row tells what `CreatureIsle.exe` or its data does. Evidence from `runblack.exe` is not evidence for Creature Isle.
- A deviation in code that both games use is a row of the base list, and the row says "also CI".
- A row that is only in this list must not change the base game.

| # | Area | What Creature Isle does | What openblack does instead | Why | Decided | Where |
|---|---|---|---|---|---|---|
| CI-2 | Start: the edition switch | The original Creature Isle is a program of its own, `CreatureIsle.exe`, in the sub-folder `CreatureIsle` of the base game. At its start it needs the base install (`..\runblack.exe`, `..\Data\AllMeshes.g3d`); without it, it shows "You must have Black & White installed to play Creature Isle." and quits. Its window title is "Black & White Creature Isle" (catalogue CreatureIsle 0x00658040). Its own file layer reads only its folder and its disc; only bitmaps fall back to `..\` | One program plays both games. The launch option `--edition creature-isle` (and `--creature-isle-path <folder>`, else the sub-folder `CreatureIsle` of the base game) starts Creature Isle; `base` is the default. In a build for players, or without the folder of Creature Isle or its story (`Scripts/CreatureIsles/Challenge.chl`), the log tells why and the base game starts: the program does not quit. The window title is "openblack - Creature Isle". Creature Isle reads each file from its own folder first, then from the folder of the base game, so no base file needs a copy. The game server plays only the base game | The user's design of 2026-12-15 ("one switch, single codebase ... runtime feature flag that switches between base-game and creature-isle"). The brief of ci-edition-switch-1 asks for the fall-back to the base game | PENDING (proposed by ci-edition-switch-1, 2026-12-17) | `src/Common/Edition.*`, `src/ECS/Systems/EditionSystemInterface.h`, `Game::StartEdition` (`src/Game.cpp`), `DefaultFileSystem::FindPath`, `src/main.cpp` (`--edition`, `--creature-isle-path`) |
