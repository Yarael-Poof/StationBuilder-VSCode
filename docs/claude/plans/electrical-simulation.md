# Electrical simulation (and the shared groundwork for thermal and liquid)

## Context
The station can now be built (floors, walls, fixtures, save/load, build panel), but nothing *does* anything yet.
The next layer of the game is utility simulation: electrical first, then thermal and liquid. The user's idea:
a node per tile, nodes link to adjacent tiles when both tiles hold something that carries the medium (cable,
pipe, duct), and tile objects can be **conductors** (cable, an impedance), **sources** (generator: voltage,
AC frequency, maximum power) or **loads** (an impedance that dissipates power). It must run in real time,
which needs a simulation tick. This plan proposes the model, then a sequence of goals, each one playable/testable.

## Decisions (agreed)
- AC as **phasors solved each tick** (not a time-domain waveform).
- Overloaded generator **sags, then trips** if the overload lasts a few seconds; tripped generators need a reset.
- Generators with **different frequencies on one island fault the island** (dead + red "frequency mismatch" warning).
- Solver: **Eigen 3.4** sparse LU (header-only; CMake FetchContent; local copy + include path for the .vcxproj).
- Defaults I chose (easy to change): single wire + station ground; devices connect only through a cable on their own tile; generator rating in VA (apparent power, so power factor costs capacity); 10 Hz tick.

## How the electrical model works

**Network over tiles.** Per level, a node exists on every tile that holds an electrical object. An edge joins two
neighbouring tiles (tile coords x±1 or y±1) when *both* tiles hold a conductor. Generators and loads connect to the
node of the tile they sit on, so a light needs a cable on its own tile (the rule as described: tiles connect through
cables). Connected nodes form **islands**; each island is solved on its own. Node ids include the level index so
vertical risers between levels can later be extra edges.

**Single wire + station ground.** Every voltage is measured against the station hull (ground). Loads and generators
connect node → ground; the return path is implicit. This halves the node count and is how most games and
single-line diagrams treat it.

**AC as phasors, solved every tick.** Each node voltage is a complex number (magnitude + phase) at the island's
frequency. Elements are complex impedances computed at that frequency, so inductance/capacitance and power factor
really matter:
- cable tile: Z = R + jωL; edge A–B = (Z_A + Z_B)/2 (half of each tile's run); several cables on one tile are in parallel
- load: Z = R + jωL (+ 1/(jωC)) to ground
- generator: EMF E at frequency f behind an internal impedance Z_s (Norton: inject E/Z_s, admittance 1/Z_s to ground), with a rating S_max in VA

Each tick assembles the admittance matrix **Y·V = I** per island and solves it, then derives edge currents
(V_A − V_B)/Z_AB, cable losses |I|²R, load power S = |V|²/Z*, generator output S = V·conj((E − V)/Z_s).
A 100 ms tick is ~5 cycles at 50 Hz and real electrical transients die in milliseconds, so steady state per tick is
the physically right abstraction; what changes from tick to tick is the *game* state (generator sag/recovery,
loads switching, energy used, heat produced).

**Generator limit.** If a generator's |S| exceeds S_max it is overloaded: its EMF sags toward α = √(S_max/|S|)
(the network is linear, so EMF × α gives power × α²), eased over a few ticks so the dimming is visible. Only the
right-hand side changes, so the cached factorisation is reused. If it stays overloaded for ~3 s it trips (EMF 0,
disconnected) and stays off until the player resets it; it recovers to full EMF when the overload clears.

**Frequency.** An island's frequency comes from its generators; generators with different frequencies on one island
fault it (all 0 V, red "frequency mismatch" warning) until they are separated.
Islands with no generator are dead (0 V) and skip the solve. Cable resistance has a floor (> 0) so the matrix can't go singular.

**Solver.** A 40×40 level fully cabled is 1,600 nodes with ~5 non-zeros per row. Eigen 3.4 `SparseLU` on
`std::complex<double>`; refactorise only when topology or a load changes, otherwise re-solve with the cached factorisation.

## What is shared with thermal and liquid
| Shared piece | Electrical | Thermal | Liquid |
|---|---|---|---|
| tick system | solve each tick | implicit time step each tick | implicit time step each tick |
| tile network builder + islands | cable adjacency | every tile (air, walls, floors) | pipe adjacency |
| nodal solve **G·x = b** | x = voltage (complex) | x = temperature (real) | x = pressure (real) |
| conductor / source / load | cable / generator / load | wall, air / heater, *load dissipation* / radiator, space | pipe / pump / outlet |
| storage (later) | battery | heat capacity (C/dt on the diagonal) | tank volume |
| overlay + inspector | V, I, P | °C, W | bar, L/s |

Electrical is built so the **tick**, **network builder**, **solver** and **overlay** are separate pieces; the solver
is templated on its scalar (complex for AC, double for thermal/liquid). Property structs stay per-medium because the
parameters differ. Load dissipation is stored per element so thermal can pick it up as heat later.

## Goals (each ends with something to test in the running game)
Work one goal at a time and stop after each so the user can try it before the next one starts.

### Goal 1 — Simulation tick
- New `simulation.h/.cpp`: `simulationManager` with fixed tick (10 Hz), time accumulator, catch-up cap (no spiral when a frame stalls), pause and 1×/2×/4× speed, tick count and sim time. `simulationSystem` interface: `tick(double dt)`.
- `main.cpp`: one `simulation.update(frameTime)` per frame; small GUI control (pause/play/speed + tick counter), Space toggles pause.
- Change tracking: `isometricLevel` gets a revision number bumped on successful `addObjectToTile`, `removeTopObjectFromTile`, and on load, so systems rebuild only when the station changes.
- Test: counter advances 10/s, pauses, runs faster at 4×; FPS unchanged.

### Goal 2 — Electrical parts in the catalogue
- `tileTypeInfo` gains `electricalProperties` (conductor R, L; source E, f, S_max, R_s, L_s; load R, L, C); `tileCatalogue.cpp` rows stay one line per item.
- Rows: cable (conductor), light (~60 W load at 230 V), generator (230 V, 50 Hz, ~5 kVA), a heavy test load (heater). New "Power" tab for generators.
- Placeholder textures for cable, light, generator, heater (drawn like the LL/LR walls), registered in `main.cpp`.
- Test: place and save/load them (keys already round-trip).

### Goal 3 — Network builder
- New `tileNetwork.h/.cpp` (shared): nodes, edges, islands (BFS/union-find) from a level and a "does this object carry the medium" rule; rebuild on revision change.
- Debug overlay: lines along edges, islands in distinct colours (ImGui draw list, like `drawTilePositionDebug`).
- Harness tests: straight run, L-bend, gap splits an island, deleting a cable splits one island into two.

### Goal 4 — AC solver
- New `electricalNetwork.h/.cpp` (a `simulationSystem`): per island find frequency, assemble Y, solve, store node V, edge I, element P/Q/S, generator output.
- Harness tests against hand calculations: generator + one load (divider), two loads in parallel, voltage drop along a long cable, inductive load power factor, two generators sharing a load.

### Goal 5 — Real-time behaviour
- Generator overload: sag eased per tick, trip after ~3 s sustained overload, reset action (hover inspector button or click in power mode).
- Frequency-mismatch fault per island.
- Energy accounting per tick: generated, consumed, lost in cables; per-load dissipated power kept for thermal.

### Goal 6 — Seeing it
- Power overlay mode (button + key): nodes tinted by |V| as % of nominal, edges by current; dead islands grey, faulted islands red with a red message (reuse the build-panel warning style).
- Hover inspector: V (magnitude ∠ phase), edge currents, element P/Q/S, generator loading %.
- Lights visibly respond: brightness follows delivered vs rated power.

### Later (not in this pass)
Per-instance settings (switches, generator setpoint; needs a save-format extension), vertical risers between levels,
breakers/batteries/transformers, oscilloscope tool that draws the waveform from the phasor, then thermal and liquid
on the same tick/builder/solver.

## Files
- New: `simulation.h/.cpp`, `tileNetwork.h/.cpp`, `electricalNetwork.h/.cpp` (+ overlay code, possibly `powerOverlay.h/.cpp`), placeholder PNGs in `tiles/`.
- Changed: `tileCatalogue.h/.cpp` (electrical data), `isometricLevel.h/.cpp` (revision, neighbour lookup), `main.cpp` (tick, controls, overlay), `gameManager.cpp` (bump revision on load), `CMakeLists.txt` (new sources, Eigen via FetchContent like ImGui), `StationBuilder.vcxproj`.
- Reuse: `tile::allObjects()`, `findTileType()`, `isometricLevel::coords2TileIndex` / `tileWorldPosition`, `buildMenu::warnAt` styling, `gui::iconToggle` / `gui::label`.

## Verification
- Harness tests in the scratchpad (same pattern as `placement_test.cpp` / `save_load_test.cpp`) for the builder and the solver, with expected values worked by hand.
- CMake debug build (`build_debug.bat`), then in the game: place generator + cable + light, open the overlay, hover to read voltages; add lights until the generator overloads and watch the response.
