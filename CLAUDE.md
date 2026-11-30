# StationBuilder

An isometric space-station builder in C++17 with SFML 2.6 and Dear ImGui (ImGui-SFML). You build a station tile by
tile, deck by deck. Electricity, heat, liquids, item tubes and machines are simulated, and the station is lit with
normal maps. Ships dock and travel between regions. Terrain (asteroids, planet surfaces) is being built now.

## Layout

- `StationBuilder/`: the game's source (one flat folder) and the assets it loads at run time. The game runs from this
  folder, because it loads `tiles/`, `gui/`, `content/`, `blueprints/`, `derelicts/` and saves relative to the
  working directory.
- `StationBuilder/content/*.toml`: every item, material, ground and kind of region. The field reference is
  `StationBuilder/content/README.md`. Keep it up to date when you add or change a field.
- `cmake/optimised/`: the Eigen matrix solver, built optimised even in Debug.
- `tools/`: ReadmeShots (draws the README's screenshots), SceneExport.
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

- The game stays 2D and isometric (SFML), with no move to 3D. The lighting is in `lighting.h/.cpp` (F9 to toggle,
  Shift+F9 for settings).
- The GUI is an amber terminal look (`uiTheme`, `screenEffects`, `textDecode`, the VT323 font). The effects apply to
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

## Tests

The test suites (one console program per area) aren't in this repository yet. They live on the owner's machine. When
you change something, build the game, and check behaviour with a small program if needed.
