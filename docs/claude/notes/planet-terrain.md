# planet-terrain

Terrain system for asteroids and planets: half-deck steps + smooth corner slopes (look chosen 2026-11-29); design decisions agreed 2026-11-29

Look tests 2026-11-28/29 (hidden renders in the scratchpad: `terrain_look.cpp`, `terrain_lit.cpp`): the user chose
**half-deck steps (20 px) with smooth slopes**, over whole-deck steps and over blocky half steps.

- **Heights at tile corners, shared by neighbours** (vertex heightmap), so slopes run on without breaks. A tile's solid
  column fills to its lowest corner, and its top slopes up to its corners (up to 3 half steps; more is a cliff).
- **Decks stay the structural unit:** caves are open space inside the rock layers. The view shows the decks below the
  one shown, darker with depth, with everything above cut away; rock cut through shows as a dark hatched face.
- **Drawing lessons:** draw the sloping surface, plus rock faces only where the ground really drops (cliffs, cuts, map
  edges), never the buried columns. Shade each corner by the ground's slope (smooth), not each triangle flat.

Decisions 2026-11-29 (the user put mining aside to do terrain first):
- **Building on terrain:** floors only on ground flat at a whole-deck height; a levelling action cuts or fills a tile
  to the nearest deck height first (moving rock).
- **Asteroids become terrain lumps** (mounds in half steps, strata faces), replacing the flat one-deck rock slabs; the
  rock/ironRock/iceRock items become ground materials (`[ground.<key>]` in content). Asteroids aren't walked on (no EVA).
- **Planet landing site = one region, 256 x 256 tiles** (512 m), drawn in chunks. Bigger/streamed maybe later.
- Agreed steps, each stopping for testing: 1 store + grounds + unlit test patch + saving; 2 lit + sun; 3 walking on
  terrain + cave cutaway; 4 asteroids as lumps; 5 planet regions (generator, sun, landing, building/levelling).
  Mining (step 5 of [[regions-exploration]]) comes after, digging cells.

**Why:** the user wants non-flat planet surfaces with caves, for planetary exploration, and one system for asteroids.

**How to apply:** follow the steps above; stop after each for in-game testing. Plan and progress:
`docs/claude/plans/terrain.md` (step 1 built 2026-11-29: terrain.h/.cpp, terrainView.h/.cpp, grounds,
drawn unlit and lit, test patch from the nav panel).
