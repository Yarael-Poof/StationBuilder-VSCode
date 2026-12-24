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

Decisions 2026-12-01 for step 5 (landing sites + levelling), several against my recommendation:
- **Levelling cost: rock moves to and from storage** (cutting yields the ground's material into storage, filling takes
  it) — so grounds need a material they yield now, not with mining.
- **Levelling height: each tile to its own nearest deck** (a slope becomes terraces), not one pad at the drag's deck.
- **Day and night cycle** on sites (the sun moves and sets), not a fixed sun.
- **Ships land anywhere flat enough** at one deck height under the whole ship (generator leaves a flat area).
- Site = new region kind in regions.toml with a surface generator; 256x256 needs draw culling and light decks.
- Split agreed: 5a landing sites (built and committed 2026-12-01 with 5b and the site speed-ups: dusty_moon/ice_moon, Land here, walk out of the ship),
  5b day and night, 5c levelling (rock to/from containers: a cell is tonnes, too heavy for the player's slots — confirm
  with the user before 5c) + building only on levelled ground. Details in obsidian/StationBuilder/Claude Plans/terrain.md.

Decisions 2026-12-03 for 5c (levelling):
- **Terraces meet with a ramp:** corners are shared, so neighbouring tiles can't both be flat at different decks; where
  two terraces meet, the higher stays flat and the lower terrace's edge tile becomes a walkable ramp (not buildable).
- **Yields:** grounds get a `yields` material. Iron rock -> the user's stonyiron_chunk; regolith and rock -> new Regolith
  and Rock materials (ice rock and frost -> Ice, my choice, easy to repoint).
- **Storage:** containers on the site and on ships landed/parked beside it.
- **Building on terrain:** blocked only where rock reaches into the deck; floors over lower ground are allowed (upper
  storeys, platforms over slopes).
- **5c built 2026-12-03** (levelling.h/.cpp, G tool, rockIn building rule, levelling_test): waiting for in-game testing.
- **The cutaway, 2026-12-03 (user):** outdoors on terrain (the player on its ground, not in a cave) the whole stack is drawn: the ground uncut, and every built deck of the body and of the bodies beside it at its height. Cutting at the shown deck stays only inside ships, stations and buildings; in a cave only the cave's deck shows. (Inside a building = a floor on the deck above the player's tile: my rule.)

**The haze stays by the ground (2026-12-24, reported by the user):** it is measured from the site itself, not from the shown
deck, which changes at the top of a ramp. Each thing's height over the haze's level is in the blue of the lighting's rooms
picture (0 is still a blank grid tile). `haze_render` compares the same land from two decks and from a ship, and fails if the
haze moves.

**Planets from space, orbit and the descent (2026-12-24, asked for by the user; built from draft clips they liked):**
- A ship that travels to a region with a landing site arrives in orbit (`vessel::orbit`, `orbitPhase` in world.h), held by the
  world. "Land" (`parkHere`) brings it down in 11 game seconds and it lands by itself; "Go to orbit" (`goToOrbit`), at the
  helm and on the nav map, takes it up. Travel from a planet goes up to orbit first. In orbit nothing fires and it can't
  dock or be flown by hand.
- `planetView.h/.cpp` draws it: a globe by a shader, in the tiles' own 30 degree view with no perspective, so it grows into
  the site. It comes from the region's `surface`, `haze`, `rain` and sun; there are no new content fields.
- On the way down: made-up ground, then a picture of the real site with more like it round it, then the site itself. The
  same land lies round the site while a ship flies over it, so its square edge never shows.
- With the lighting off (F9) there is no planet, only the stars.
- Suites and renders that `jumpTo` a planet call `bringDown` after it to be over the site at once.
- Checks: `orbit_test`; `planet_render` (stills for every world; "smooth <kind>" fails if the picture jumps).

**Why:** the user wants non-flat planet surfaces with caves, for planetary exploration, and one system for asteroids.

**How to apply:** follow the steps above; stop after each for in-game testing. Plan and progress:
`obsidian/StationBuilder/Claude Plans/terrain.md` (step 1 built 2026-11-29: terrain.h/.cpp, terrainView.h/.cpp, grounds,
drawn unlit and lit, test patch from the nav panel). Step 2 (sun) built locally 2026-11-29. Steps 3 (walking,
cutaway, picking, caves, ramp, Ins = uncut view) and 4 (asteroids as floating lumps with hanging undersides; user
decided: varied rounded/rough types, caves rare, old saves converted) were built in a cloud session 2026-11-30/12-01 on
branch `claude/fervent-meitner-dwzm0z`, merged to master 2026-12-01 with the local cave view (fade to the cave); details in
`obsidian/StationBuilder/Claude Plans/terrain.md` on that branch. Next: step 5 (planet regions, building/levelling).
