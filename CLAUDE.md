# openblack

openblack reimplements Black & White (2001). Follow the conventions below for all C++ code and game design logic.

The goal is to recreate the original game as closely as possible, ensuring vanilla visuals from the original game
are preserved but with modern libraries such as BGFX, EnTT and with C++20 optimisations.

## The two games

Work belongs to the base game (id `base`, label BW) or to its expansion, Creature Isle (id `creature-isle`, label CI).

- No label means the base game. Name Creature Isle in branches (`ci-<area>-<short-name>-<n>`), commit subjects (`CI: `),
  queue lines, look files, progress rows and registry rows (`docs/creature-isle/`, CI-1, CI-2 ...).
- Evidence names its game. The addresses and the data of one game are not evidence for the other.
- A fault in code that both games use is a base fault, and its row says "also CI".
- Creature Isle never counts in the base score and never decides the go-live of the base game.
- One code base, one program, and a switch at run time (default `base`). No compile flag for Creature Isle. Each
  Creature Isle change proves that the world hashes of the base game stay the same.

## Skills

At the start of every session, and again after the context is compacted, load all of these skills with the Skill
tool before any other work. They are in `.claude/skills`; `test-triage` is a user skill and loads only where it is
installed.

- `openblack-lead-loop`
- `openblack-merge-train`
- `openblack-visual-review`
- `openblack-deviations`
- `openblack-vanilla-bugs`
- `openblack-new-bug`
- `openblack-commit-check`
- `openblack-code-comments`
- `openblack-modern-cpp`
- `openblack-deploy-check`
- `ghidra-catalogue`
- `test-triage`

## Research Precedence

- bw1-decomp source code. This is a byte-for-byte decompilation of the original game. Not all source files are complete.
- ghidra decompilation via MCP, through the `ghidra-catalogue` skill. bw1-decomp is of the base game only. For Creature
  Isle, use `ghcat.py --game creature-isle`.
- Diego's github repository, https://github.com/diegoscood-ai/openblack.

## Token Optimisation

- Always read with explicit offset and limit instead of slurping whole files.
- Avoid tailing logs directly. Tail ands filter for the relevant lines when checking for specific events.

## Comments

- Comments should stay plain English, describing behaviour without referencing Mac symbols, addresses, assembly, or
  vanilla's internal names.
- Avoid decompiled function names. They may change between versions and developer setups.
- Technical notes and research go to the bw1-decomp repository's `docs/openblack/*domain*/*feature*.md`, not to this
  repository.

## Modern C++

The code base is C++20. Write modern, idiomatic C++:

- Follow modern game engine patterns and shader techniques. **Do not** directly lift design patterns from the original
  game.
- Implement visual shading code using modern game development patterns.
- Ensure vanilla visuals from the original game are preserved but with modern BGFX, C++ optimisations.
- The Graphics namespace is for renderer code and 3D is for assets code.
- Own resources with RAII: `std::unique_ptr`/`std::shared_ptr` and value types, never raw `new`/`delete`.
- Use `std::optional` for values that may be absent, `std::span` for views over contiguous data, `std::array` over C
  arrays, `enum class` over plain enums.
- Prefer `<algorithm>` and `std::ranges` over hand-written loops where they read better.
- Use `constexpr` for constants (named `k_PascalCase`), designated initializers for aggregates, and `[[nodiscard]]` on
  getters and pure functions.
- Keep pure logic (formulas, state machines) free of global state so it can be unit tested with fakes, never with the
  real game data.

## EnTT

Game state and services use [EnTT](https://github.com/skypjack/entt):

- Target FPS is 100. Anything below 100 FPS needs investigation. This is extremely important for the game to run
  smoothly.
- **ECS.** Entities live in the registry (`ecs::Registry`, `Locator::entitiesRegistry`). Their data goes in components:
  plain structs in `src/ECS/Components`. Entities are made by archetypes in `src/ECS/Archetypes`. Behaviour goes in
  systems: an interface in `src/ECS/Systems/<Name>SystemInterface.h` and an implementation in
  `src/ECS/Systems/Implementations`, guarded by `LOCATOR_IMPLEMENTATIONS` so that only `Locator.cpp` (and tests that
  build their own locator) include it. Data belonging to an entity, such as a player's alignment, is a component on that
  entity rather than a field of a system.
- **Service locator.** Systems and services are reached through `Locator` (`entt::locator`, declared in `src/Locator.h`
  and emplaced in `src/Locator.cpp`), by their interface. Don't add singletons or globals.
- **Resources.** Assets are loaded once through the resource caches (`Locator::resources`, loaders in
  `src/Resources/Loaders.cpp`) and looked up by `entt::hashed_string` ids. Pass `.value()` of a hashed string to
  `Contains`. Any file loading or asset management should be done through the resource caches.

Use these where they fit. A small value type or a pure function doesn't need to be a component or a system.

## Testing

Write unit tests for components and systems. Use mocks for dependencies. Don't test systems through the locator.

- Tests live in `test/`, registered in `test/CMakeLists.txt`.
- A lane runs only the test suites of its own area, plus its new tests. The agent chooses the suites (for example
  `ob-build test -R 'creature|oracle'`) and names them in its handover. The merge-train car runs the full suite.
- A change to synced logic still needs the repeat sim runs and the server check.

## Machine load

- Keep adding work (lane builds, build locks, agents) while memory use stays below 95%. Each lane checks the memory
  use before each build or test step, and waits while it is 95% or more.
- If Claude Code stops a process for low memory, do not start it again without the user's word.
- Merge-train batches overlap: the next batch builds as soon as the previous batch's PR merges. The previous batch's
  checks after the merge run at the same time.

## Deploys

- The game service and the web game for bw.zanidrak.com deploy only through the GitHub Actions workflows in
  raffclar/bwgame-service: **Deploy service** (`deploy-service.yml`) and **Deploy game** (`deploy-game.yml`).
- Start a deploy only when the user asks for it, with `gh workflow run <workflow> -R raffclar/bwgame-service`.
- Do not use SSH to the droplet, `scripts/deploy.sh`, docker or Terraform against production.
- The workflows test first and then wait for the user's approval on the `production` environment. That approval
  belongs to the user.
- The workflows do not run Terraform. When `infra/` changes, tell the user that Terraform must run first.
- When GitHub Actions cannot run the workflows because of the account's billing, deploy from the local machine
  with the deploy scripts of the bw-tools repository (private): `run.sh` runs the same workflow with act. The
  pre-deploy gate and the post-deploy check still apply. A deploy still starts only when the user asks for it.
