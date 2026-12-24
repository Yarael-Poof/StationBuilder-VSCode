# StationBuilder

An isometric space-station builder in C++17 with SFML 2.6 and Dear ImGui (ImGui-SFML). You build a station tile by
tile, deck by deck. Electricity, heat, liquids, item tubes and machines are simulated, and the station is lit with
normal maps. Ships dock and travel between regions. Terrain (asteroids, planet surfaces) is being built now.

## Layout

- `StationBuilder/`: the game's source (one flat folder) and the assets it loads at run time. The game runs from this
  folder, because it loads `tiles/`, `gui/`, `content/`, `blueprints/`, `derelicts/` and saves relative to the
  working directory.
- `StationBuilder/content/*.toml`: every item, material, ground and kind of region. The field reference is
  `StationBuilder/content/README.md`. Keep it up to date when you add or change a field, and add the field to the
  designer, `tools/techtree/techtree.html` (a browser page that edits these files; it replaced the in-game F7 editor).
- `StationBuilder/progression/techtree.toml`: the tech tree (`progression.h`), made by the owner with
  `tools/techtree/techtree.html`; its README is the field reference. Show materials with `progression::nameOf`, never
  `name`, so ones not learnt stay unknown. The plan is `progression-and-events.md`.
- `cmake/optimised/`: the Eigen matrix solver, built optimised even in Debug.
- `tools/`: ReadmeShots (draws a test station's views; the README's pictures are taken in the running game), SceneExport.
- `prototypes/`: the 2D lighting and raylib 3D prototypes, kept for reference.
- `docs/`: screenshots for the README.

## Building

CMake is the only build. The Visual Studio `.vcxproj`/`.sln` are stale; don't add to them or build with them. New
sources go in `CMakeLists.txt` (`stationCode`). New dependencies go in through CMake (FetchContent, or
`find_package`).

- **Windows (the owner's machine):** Ninja + MSVC from VS Code. Run `cmake --preset debug`, then
  `cmake --build build/debug`, inside a vcvars64 environment. Building outside vcvars breaks the cache whenever
  `CMakeLists.txt` has changed. To fix that, run `cmake --preset debug --fresh` under vcvars64.
- **Linux (cloud sessions):** run `bash scripts/cloud-setup.sh` once, then
  `cmake --preset linux-debug && cmake --build --preset linux-debug`. The game has mostly been built with MSVC, so
  GCC may find things to fix. Fix them portably, and never break the MSVC build.
- The game opens a window. Nothing can be checked by eye in a cloud session; under Linux, `xvfb-run` gives SFML a
  display for anything that needs an OpenGL context.

## How the owner likes to work

- Big features are designed and agreed first (a short design and questions), then built in steps. Stop after each
  step for testing in the game.
- Commit or push only when asked.
- Don't rewrite the README's roadmap. It holds the owner's own lore and plans, such as slip-depth FTL and EM emissions.
- The owner edits the content files themselves (new items, materials, machine chains). Never assume a fixed number of
  items, and don't undo or "fix" their content without asking.
- Comments and in-game text are plain, short, lowercase `//` comments, in British English, in the style of the
  existing code.

## Design decisions to keep

- Scale: a tile is 2 m x 2 m and a deck is 2 m high (40 px), so a tile holds 8 m3 at most and a cell of ground is 4 m3
  (`shipTuning::tileMetres`, `deckMetres`). Containers and tanks hold about what their art shows at that scale.
- The game stays 2D and isometric (SFML), with no move to 3D. The lighting is in `lighting.h/.cpp` (F9 to toggle,
  Shift+F9 for settings).
- The GUI is a terminal look, Elite Dangerous orange by default with amber as the other choice (`uiTheme`, `screenEffects`, `textDecode`, the VT323 font). The effects apply to
  the GUI only, never the world.
- Pipes, pumps and tanks are perfectly insulated.
- The ships' collector for mining is not to be called or themed as a "tractor beam". The travel between regions is a
  placeholder for the owner's slip-depth FTL.
- Terrain (`terrain.h`, `terrainView.h`):
  - Half-deck height steps (20 px), with corner heights shared by neighbours.
  - A tile's top rises at most 3 half steps; anything steeper is a cliff.
  - Rock faces are drawn only where the ground really drops.
  - Building on terrain: only on ground flat at a whole-deck height, after a levelling action.
  - Asteroids will become terrain lumps.
  - A planet landing site is 256 x 256 tiles.
- Damage: things work worse as they wear, then stop when broken. A new game starts as a derelict station.

## Tests and screenshots

- **Test suites:** `tests/<area>_test.cpp` has one console program per area. Each prints PASS/FAIL lines and ends with
  a summary. Build them with `cmake --build <build dir> --target all_tests` (or one, such as `--target terrain_test`),
  then run `ctest --test-dir <build dir> -L suite --output-on-failure`. On Linux with no screen, put `xvfb-run -a` in
  front, since some suites use SFML render textures.
  - Add a suite for each new area, and add checks when you change an area.
  - No known failures. `processing_test`, `blueprint_test` and `contentwriter_test` use a copy of the first smelter (iron
    ore -> iron + slag) from `tests/content/old_smelter.toml`, loaded by `tests/old_smelter.h`, so the owner's own
    smelter in `content/industry.toml` can change freely.
  - Suites whose sums need fixed containers, tanks and tubes load them with `tests/fixed_sizes.h`, so the game's own sizes
    and speeds can be rebalanced in the content files. `storage_test` checks the game's own fit inside their tiles.
- **Screenshots:** `tools/renders/<area>_render.cpp` draws parts of the game with its own drawing code into a hidden
  window, and saves PNGs. Use them to see how something looks, with no input.
  - Build with `--target all_renders` (or one).
  - Run from `StationBuilder/` with an output prefix, for example
    `xvfb-run -a ../build/linux-debug/tools/renders/terrain_render /tmp/shots/terrain`.
  - Look at the pictures before saying something looks right. When the owner should see them, put them in the pull
    request or commit them to the branch.
  - Write a new render for a new visual feature (copy one that draws something similar).

## Notes carried over from local sessions

These are the notes Claude keeps on the owner's machine. `scripts/sync_claude_notes.py` copies them here from that
machine. They are dated, and the code wins where they disagree with it. Longer plans are in `obsidian/StationBuilder/Claude Plans/`
(terrain.md is the one in progress).

@docs/claude/notes/vscode-cmake-only.md
@docs/claude/notes/build-env-gotcha.md
@docs/claude/notes/direction-3d.md
@docs/claude/notes/ui-style.md
@docs/claude/notes/simulation-roadmap.md
@docs/claude/notes/damage-system.md
@docs/claude/notes/subfloor.md
@docs/claude/notes/player.md
@docs/claude/notes/regions-exploration.md
@docs/claude/notes/planet-terrain.md
@docs/claude/notes/controller.md

When something here changes in a cloud session (a decision, a finished step), update the note in `docs/claude/notes/`
or the plan in `obsidian/StationBuilder/Claude Plans/`, and say so, so the owner's local notes can be brought up to date.
