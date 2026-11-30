# Ships: vessels, frames, ship systems, Newtonian flight, nav map (test build)

## Decisions (user, 2026-11-19)
1. Ships shown in flight on a terminal-style nav map (vector display, amber theme).
2. Autopilot orders, plus a manual override for small local manoeuvring.
3. Newtonian: thrust, mass, fuel (rocket equation).
4. A flat local area round the station for now (no gravity; planets/suns later).
5. Frames (unpressurised truss tiles) on stations and ships.
6. A "New ship" button for now (no shipyard).
Not in this build: docking + network linking + cargo/fuel transfer (next step), collisions.

## Architecture
- **world / vessel** (world.h/.cpp): world owns vessels (unique_ptr, never moved). vessel = station (decks) + its own
  power, liquid, heat, items, machines systems (wired as main.cpp did) + body (2D pose, velocity, spin) + flight
  system (ships only) + per-vessel camera and line-art revision. The station is a vessel too (anchored at 0,0).
  The simulation manager ticks every vessel's systems (power, liquid, heat, items, machines, flight per vessel).
- **main.cpp**: per-frame references to the viewed vessel (`station& HaxelPort = world.viewed().layout`, power, ...)
  so the existing loop code is unchanged; the lambdas before the loop go through world.viewed(). Switching vessels
  stops tools, clears the selection, swaps cameras. F5 / editor reload refresh every vessel (content::reload over a
  list of stations).
- **Frames**: floor-layer item with `frame = true`. tile::hasFloor() excludes frames (so: no air node, not hull, not
  counted in exterior/decks). Frames take lines (cable, pipe, tube, risers), pumps and outside items; outside items on
  a frame count as mounted. Exterior view draws frames and what is on them. Thermal medium excludes frames.
- **Ship content**: new item fields `kg` (structural mass; defaults by layer), `engine = { newtons,
  exhaust_velocity, fuel, pushes }` (machine with liquid + power ports; R turns it), `thrusters = { newtons,
  exhaust_velocity, fuel }` (RCS: any direction through the CoM), `gyroscope = { newton_metres }` (power load),
  `helm = true` (needs power to give orders). Propellant liquid material. Outside items: propellant tank, bulk
  cargo container, main engine, manoeuvring thrusters. Inside: gyroscope, flight console. contentWriter writes the
  new fields (editor round trip).
- **Flight** (flight.h/.cpp, a simulationSystem per ship): on station change: mass, centre of mass, inertia
  (tile = 2 m; floors/walls/frames/items by kg plus contents), engines/thrusters/gyros/helm found. Each tick: orders
  -> engine throttles (fuel via fluidNetwork::takeLiquid at the engine's liquid port, power fraction via its device,
  idle load when not firing), RCS, gyro torque; forces and engine torque (r x F) -> semi-implicit Euler.
  Autopilot: go to point and stop / stop / hold; turn-then-burn with RCS for small corrections; max speed.
  Manual: W main thrust, S back (RCS), A/D turn, Q/E slide (RCS), rotation damped when no turn key.
- **Nav map** (navView.h/.cpp): N key + icon. Drawn into ImGui's background draw list (glows with the GUI, not
  decoded). Vessels as top-down tile outlines (symbol when tiny), labels, velocity vector, trail, target marker,
  range grid. Wheel zoom, right-drag pan, left click selects, right click (no drag) = go to. Panel: vessel list,
  New ship, selected ship's mass / thrust / acceleration / fuel / delta-v / speed / status, Autopilot or Manual,
  Stop, Hold, max speed, Go inside.
- **New ship**: a small grid (24 x 24, one deck) with a starter: walled room, flight console, generator, gyroscope,
  frames with a propellant tank, main engine and thrusters, piped and wired, ready to fly.
- **Save**: every vessel's decks (ships in ships/<key>/), plus <station>.world (TOML: vessels, poses, velocities,
  orders). Old saves (no .world file) load as just the station.

## Steps (test between, show the user at the end)
1. Frames: tile rules, thermal, exterior, content + art, tests.
2. Ship content fields + items + art + writer.
3. world/vessel + main.cpp refactor + New ship + save/load.
4. Flight system: mass, engines, gyros, RCS, autopilot, manual.
5. Nav map view + panel + input.
6. Tests (ship suite + all suites), renders, game build, README controls.

## Docking (2026-11-21)
- **Docks:** item field `dock = { tile, face }` marks a docking point (turns with the item). The jetty docks at its far
  end (face LR) and gains a liquid port at its hull end. Ships get a Docking collar (1 tile, outside, dock face out,
  item and liquid ports in). The starter ship has one at its front, piped to its fuel and tubed to a crate.
- **Alignment:** a ship docks with its grid square to the station's (heading 0), its collar's face meeting the dock's
  opposite face. So it lies on whole-tile offsets: draws in the station's deck and exterior views without turned art.
  A collar facing the wrong way can't use that dock (R turns it).
- **Autopilot:** Dock order. Approach a stand-off point 25 m out along the dock's face, line up (turn to heading 0,
  thrusters hold position), close in on thrusters (max 0.6 m/s), latch within 0.3 m, 0.15 m/s and 1 degree. Needs
  thrusters. Manual: "Dock now" when within 2 m, 0.5 m/s, 3 degrees.
- **Docked:** the ship is held in place (no flight). Transfers through the dock, chosen in the nav panel: cargo (solids
  between the stores on each side's item network, 20 kg/s) and liquid (between each side's pipe network, 20 L/s,
  same liquid only), to the ship or to the station. Undock pushes it off to the stand-off point.
- **Shore power: later** (needs the AC solver to take an outside load/source).
- **Saved** in the .world file. Station docks only for now (ship to ship later).
