# Bugs in Creature Isle

This file is for Creature Isle (CI), the expansion of Black & White. The list of the base game (BW) is
[`docs/vanilla-bugs.md`](../vanilla-bugs.md). The words Kept, Fixed, Guarded and Open have the same meaning here.

- The row numbers are CI-1, CI-2 and so on. A number of the base list never goes here.
- The evidence comes from `CreatureIsle.exe` or its data. An address of `runblack.exe` is not evidence for Creature Isle.
- A bug that both games have is a row of the base list, and the row says "also CI" with the evidence of each game.
- A row that is Fixed links its row in [`deviations.md`](deviations.md) of this folder.

| # | Area | The bug in Creature Isle | Evidence | Effect in play | openblack | Decided | Where |
|---|---|---|---|---|---|---|---|
| CI-3 | Scripts: arithmetic | SIN, COS and TAN multiply their result by the factor of degrees (57.2958) as well as the angle, so the sine of 90 gives 57.3 | `Plug Ins/ScriptLibraryR.dll` of Creature Isle, handlers 0x10009FD0 (TAN), 0x1000A010 (SIN), 0x1000A050 (COS): fmul by 0x10023148 = 57.2958 after fptan, fsin and fcos | None seen: the two scripts that use SIN and COS (Dojo.txt line 2558, Graduation.txt line 12) give radii of 0.05 to 0.25, small enough for the scale | Kept | — | `components/ScriptLibrary/src/LHVM.cpp` (OpcodeSin, OpcodeCos, OpcodeTan); handovers/ci-scripts-vm8-1_handover.md |
| CI-4 | Scripts: stack | STACK COPY on a stack with too few values pushes 0 with the address of the instruction as its type | Handler 0x1000A200 of the same library: `push [esp+8]` (the instruction) as the type | None: no script of the disc copies from a short stack | Guarded: openblack pushes 0 with no type | — | `LHVM.cpp` (OpcodeStackCopy) |
| CI-5 | Scripts: references | The table of 512 references never reuses a freed slot. The request that finds it full gets no slot (the null variable) and starts the table again, so later references overwrite the oldest | 0x1000C1F0 of the same library: at 512 the counter goes to 0 and the call returns 0 | Not seen in play: a long game with many calls that pass a local by reference could write the wrong variable | Kept | — | `LHVM.cpp` (AddReferenceSlot) |
| CI-6 | Scripts: references | The release of a reference clears the slot after its own slot (handle h clears slot h, not h - 1). The release of handle 512 clears the counter of the table | 0x1000C260 of the same library: `lea eax, [abs(h)*8 + table]`, where the look-up 0x1000C1D0 uses abs(h) - 1 | Not seen in play: a reference made just after a released one can lose its slot | Kept | — | `LHVM.cpp` (ReleaseReference) |
| CI-7 | Scripts: references | A reference of 0 after the conversion to an integer (a value between -1 and 0) reads the 8 bytes before the table | 0x1000C1D0 of the same library: abs(h) - 1 = -1 passes the signed test below 512 | None: the scripts make only whole negative references | Guarded: openblack finds no slot and uses the variable 0, as for a slot that is not there | — | `LHVM.cpp` (PlaceOf) |
