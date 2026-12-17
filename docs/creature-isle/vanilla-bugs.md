# Bugs in Creature Isle

This file is for Creature Isle (CI), the expansion of Black & White. The list of the base game (BW) is
[`docs/vanilla-bugs.md`](../vanilla-bugs.md). The words Kept, Fixed, Guarded and Open have the same meaning here.

- The row numbers are CI-1, CI-2 and so on. A number of the base list never goes here.
- The evidence comes from `CreatureIsle.exe` or its data. An address of `runblack.exe` is not evidence for Creature Isle.
- A bug that both games have is a row of the base list, and the row says "also CI" with the evidence of each game.
- A row that is Fixed links its row in [`deviations.md`](deviations.md) of this folder.

| # | Area | The bug in Creature Isle | Evidence | Effect in play | openblack | Decided | Where |
|---|---|---|---|---|---|---|---|
| CI-1 | Land script | CREATE_CREATURE_ISLES_BUILDING with a name that no row of the island's buildings table has uses the row after the end of the table (the search gives 2 for a table of 2 rows). | CreatureIsle.exe: the name search at 0x004DE7F0 returns 2 when no name matches; the land command (case 107, 0x00731FD0, read with capstone from the program file) uses the row with no check. | None in the shipped data: Isle01.txt names only "Creature Dojo" and "Creature Stadium". A changed script would make a building from the bytes after the table. | Guarded: openblack writes a warning to the log and makes nothing. | — | `FeatureScriptCommands::CreateCreatureIslesBuilding`; catalogue CreatureIsle 0x004DE7F0 |
| CI-2 | Land script | CREATE_BASE and CREATE_BASE_WITH_ANGLE use the number of the script as a row of the movable objects' table with no check of the table size. | CreatureIsle.exe: cases 74 and 75 of the land command switch (0x00732C70, 0x00732CBC) compute the row as the table start plus the number times the row size. | None in the shipped data: the 33 bases of Isle01.txt use rows 75 to 88 of the 89 rows. | Guarded: openblack writes a warning to the log and makes nothing for a number that has no row. | — | `FeatureScriptCommands::CreateBaseWithAngle`; catalogue CreatureIsle 0x00621EB0 |
