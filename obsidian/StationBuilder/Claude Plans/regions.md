# Regions, bodies and exploration

Agreed with the user 2026-11-28 (design shown first, decisions in memory `regions-exploration.md`).

## Model
- `world` keeps one list of bodies (`vessel`); each body records its region (`vessel::region`), its kind (station, ship,
  derelict, asteroid) and whether it is the player's (`owned`).
- `world::regions`: name, kind, seed, radius (1000 m), middle, the region grid's corner (area metres) once set.
- Active regions (the player or anything owned in them) tick: their bodies' systems are on the clock; the rest are
  taken off it (`world::updateActive`).
- Region grid: a body at rest (the station, an asteroid, a parked ship) has `onGrid`, `gridOffset` (its tile + offset =
  the grid's tile) and `deckOffset`. Docked ships are on it through their host. Each tick the world holds grounded
  bodies at their grid place (heading 0), so the grid stays fixed as the station's centre of mass moves.
- The deck view draws every grounded body of the region at the shown height together, row by row of the shared grid
  (lit or not); the exterior view gets them as "alongside".
- The player walks across where walkable tiles of two bodies touch (`walking::ground`: its deck and those beside it);
  crossing switches its body, and the screen follows without a jump. A click on another body's tile goes to it.
- Ships: "Park here" (the dock autopilot with a berth on the grid, heading 0; refused if it would overlap something),
  "Leave the grid".
- Asteroids: bodies of `rock` tiles (content: a floor with `solid = true`: no air, not hull, nothing on it, not walked
  on). Step 2 adds one by a test button in the nav panel.
- Saving: `[[region]]` and `[[body]]` tables in `<station>.world` (`[[ship]]` still read); bodies' decks in their
  folder (ships/<name>, bodies/<name>). An old save is the home region.

## Steps
1. Regions in code + saving (nothing new on screen but the region's name and edge on the nav map).
2. The region grid: grounded bodies drawn together, parking, walking across, a test asteroid. **Stop for testing.**
   Steps 1 and 2 built 2026-11-28 (uncommitted): world.h/.cpp regions + grid, docking.cpp, navView, lighting and
   drawDecksTogether row-by-row drawing, walking::ground, content/terrain.toml rock, tests region_test.cpp.
3. Sector map and travel: a second region, travel order (transit time, fuel), arrival; a debug instant jump, free.
   Placeholder for the user's slip-depth FTL.
   Built 2026-11-28 (uncommitted): region sector positions (Mm), world travel (quote, travelTo, tickTravel, arrive,
   jumpTo, cancelTravel), flightSystem::burnFuel, the sector map (M, navMap::sector), startingRegions (Rock field),
   addTestRegion; simulationManager now safe to add/remove systems during a tick; tests travel_test.cpp.
4. Generated regions from `content/regions.toml` (asteroid fields, derelicts from blueprints + damage).
   Built 2026-11-29 (uncommitted): `[region.<key>]` kinds (content.cpp, tileCatalogue regionKindInfo/derelictRule);
   ironRock/iceRock items + art; derelicts/ layouts (old_relay, wrecked_freighter, made by scratchpad
   derelict_maker.cpp); decks::weather; world addRegionOfKind, generateRegion (on arrive), addAsteroid (size, rock
   clusters, aim), addDerelict (damage, loot, tanks drained), settle, startingRegions(seed); region::generated saved;
   sector map "unexplored", label placer on both maps; tests regiongen_test.cpp (+ travel_test updated).
5. Ship mining, agreed 2026-12-22: only while the ship is parked beside an asteroid. No tractor beam.
   1. The sub-surface laser. Built 2026-12-22 (uncommitted, waiting for in-game testing): mining.h/.cpp, content
      `mining = { kg_per_s, reach }`, the miningLaser item in ships.toml, the beam, a line in the tile panel. It cuts the nearest rock within its reach, from the top down, lowering the corners with it. It is
      slower on low power or when damaged. Tests mining_test.cpp, pictures mining_render.cpp.
   2. Loose pieces and the limpet. Built 2026-12-22, tried in the game and liked by the user (the animation especially): limpets.h/.cpp, content
      `limpet = { carry_kg, speed, reach, battery_s }`, the limpetBay item, `[[piece]]` in the .world file. The laser
      throws off pieces of up to 4 t that float over the ground and stay in the region; it stops at 12 lying about. Each
      bay's drone fetches the nearest into the ship's containers. It has its own battery (no ship power), flies over the
      terrain in the parked ship's view along 45 degree headings with eight sprites, a blinking light and a dust trail.
      If the ship leaves it is back aboard and what it carried stays. Art made by tools/art/mining_art.py.
