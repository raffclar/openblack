---
name: openblack-commit-check
description: Use before EVERY git commit in any openblack checkout or worktree. Keeps every commit authored with your own git identity, writes the message in strict ASD-STE100 Simplified Technical English (subject max 72 chars, body only if necessary), checks nothing local is staged, test hooks are gone, formatting and tests pass, and verifies the commit afterwards.
---

# openblack commit check

Run through this before each `git commit` in any openblack checkout, and verify after it. That means the main
checkout and every worktree (lane worktrees, merge-train cars `prm-wt*`, scratch worktrees). Merge commits count too.

## 1. Who is the author

- **Every commit is the developer's.** Commit with **no** `--author`, so git's configured identity is used. This
  includes work that uses or adapts code from other forks.
- Do not name another person as author or co-author in a commit unless that person wrote the change and agreed to it.
- Add no attribution line to a commit message or a PR body: no `Co-Authored-By` trailer and no "Generated with"
  line. This includes merge commits and merge-train cars. The developer is the only author.

## 2. The commit message (ASD-STE100 Simplified Technical English)

Every commit message follows the ASD-STE100 Simplified Technical English (STE) specification strictly. This applies to every commit, including merge commits and merge-train cars.

- **Subject line:** at most **72 characters**, counted with `git log -1 --format=%s | awk '{print length}'`. One
  statement, in STE. No full stop at the end.
- **Body:** only if it is absolutely necessary. Most commits have no body. If you must write one, leave one blank line
  after the subject, write it in STE, and wrap every line at 72 characters.
- **No trailer.** A commit has no `Co-Authored-By` line (section 1).

### The game in a message

A message with no game means the base game. Do not write "base" or "BW" in a subject.

- When the change is only for Creature Isle, the subject starts with `CI: `, for example
  `CI: Load the land of the isle`. The 72 characters include this mark.
- When the change is in code that both games use, write a usual subject with no mark, also when a Creature Isle lane
  makes it.
- Do not put a change of the base game and a change of Creature Isle in one commit.
- In a message, CI always means Creature Isle. For the build checks, write "the build checks" or "the workflows".

### Core rules (the project checklist)

Every STE text (a comment, a commit message) must obey all of these:

1. Keep procedural sentences to 20 words or fewer; descriptive sentences to 25 words or fewer.
2. One instruction per sentence.
3. Use the active voice.
4. Use the present tense for procedures.
5. Start an instruction with the command verb ("Remove the bolt.").
6. Use articles ("the file", not "file").
7. Do not use a noun as a verb.
8. Use only approved words, with one meaning per word (see `DICTIONARY.md` at the root of the repository: openblack and bw1-decomp have the same file).
9. Write one topic per paragraph; lead with the topic sentence.

The rules below give more detail.

STE rules to obey in the subject and the body:

- Use only STE approved words, with their approved meaning and part of speech. For technical names (for example
  `CreaturePlanner`, `PickingSystem`, `LandChange.h`) and terms of the domain (for example villager, creature,
  temple, miracle), you can use the name as it is.
- Use one meaning for one word. Use the same word for the same thing every time.
- Write short sentences: a procedural sentence (an instruction) has a maximum of 20 words; a descriptive sentence
  has a maximum of 25 words.
- Write one topic in one sentence.
- Use the active voice. Do not use the passive voice.
- Use the imperative for instructions. For the subject, use a short imperative or a short statement, for example
  `Add the temple entrance pick` or `Make the hand use the picked point`.
- Use only these verb tenses: the simple present, the simple past and the simple future. Do not use the -ing form
  of a verb as a noun or as an adjective (for example, write "the code that picks", not "the picking code", unless it
  is a technical name).
- Do not use phrasal verbs (for example "set up", "carry out", "go on"). Use an approved verb ("prepare", "do",
  "continue").
- Use articles ("the", "a") and demonstratives ("this", "these") where it is possible.
- Do not use contractions ("don't", "it's"). Do not use slang or idioms.
- Do not join more than three nouns in a noun cluster. Divide a long noun cluster.

Check the message before you commit: count the subject length, read each sentence against the rules above, and make
the body shorter or remove it if possible.

## 3. What must not be staged

Check `git diff --cached --name-only`. Never stage:

- `vcpkg` (the submodule pointer), unless the change is a vcpkg update
- local notes and files that are only on your machine (untracked changelogs, progress notes, profiles, crash dumps)
- `CLAUDE.md` changes that you did not mean to share
- `.claude/openblack.local.json` and `.claude/settings.local.json` (git ignores them)
- `screenshot_references/` and other untracked PNGs

Stage files by name; never `git add -A` or `git add .`.

## 4. No test hooks left

`git diff --cached | grep -n "OB_TEST"` must print nothing. Restore any hook script's backups before committing.

## 5. Code checks

- clang-tidy 17 on the lines you changed: the `pre-commit` hook runs `tools/githooks/tidy_gate.py staged`. A finding on a
  changed line stops the commit. Fix the code. If the code must stay, add `NOLINT(check-name)` and a reason comment on
  the same line or the line before. A `NOLINT` without a check name or a reason is a finding. The merge-train car runs
  the same check. If the hook says clang-tidy 17 or the compile database is not found, set the values in
  `tools/githooks/README.md`, then run the check by hand before you push.
- Whole-file `clang-format -i` on every touched C++ file (`tools.clangFormat` in `.claude/openblack.local.json`).
- New files carry the header `Copyright (c) 2018-2026 openblack developers`.
- Comments follow strict ASD-STE100 Simplified Technical English and describe behaviour: no addresses, Mac symbols, assembly or vanilla internal names (skill `openblack-code-comments`).
- Builds clean, and `ctest` passes apart from the known `test_sound_decoding` failure. New behaviour has tests in
  `test/`, registered in `test/CMakeLists.txt`.

- A change for Creature Isle has proof that the base game did not change: the repeat runs of the base game give the same
  world hashes as the main branch. The merge request tells the result.
- No `#ifdef` and no CMake option for Creature Isle (skill `openblack-modern-cpp`).

## 6. After committing

`git log -1 --format="%an <%ae> | %s"`: check the author matches section 1, the message has no attribution line, and the subject is at most 72 characters
and in STE (section 2). If the commit is the latest and not pushed:

- a wrong author: fix it with `git commit --amend --no-edit --reset-author`;
- a wrong message: fix it with `git commit --amend` and a corrected message.

Never amend or rewrite a pushed commit: make a new commit instead.
