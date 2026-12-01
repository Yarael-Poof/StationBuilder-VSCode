# Terrain for asteroids and planets

## Decisions (agreed 2026-11-29)
- Look: half-deck steps (20 px) with smooth slopes from shared corner heights; a tile's top rises at most 3 half steps,
  more is a cliff (faces only where the ground really drops, strata bands); caves are empty cells, seen by cutaway.
- Building on terrain: floors only on ground flat at a whole-deck height; a levelling action cuts/fills a tile to the
  nearest deck height first (moving rock).
- Asteroids become terrain lumps; the rock/ironRock/iceRock items become grounds. Asteroids aren't walked on (no EVA).
- A planet landing site is one region, 256 x 256 tiles (512 m).

## Model
- `terrain` (terrain.h): corner heights (shared, half steps from the body's deck-0 floor), cells (palette byte per
  half step per column; 0 empty), palette of ground keys, revision; `terrain.dat` in the body's folder (binary, RLE).
- `[ground.<key>]` in content: name, top, face, kg (groundInfo, groundCatalogue/findGround).
- `terrainMesh` (terrainView.h): per-row vertex arrays (colours over a grain picture; normals+height for the lighting),
  built for the shown deck (heights from its floor); drawn in runs interleaved with the decks' sprites row by row
  (drawDecksTogether's and lighting's row walks: each tile's terrain before anything on that tile of the row).
- vessel::ground + groundMesh; bodyKind::surface; world::takenAt (overlap counts terrain); flight mass/outline from cells.

## Steps (stop after each for testing)
1. Store, grounds, test patch, drawing (unlit and in the lit passes), saving. **Built 2026-11-29 (uncommitted)**:
   terrain.h/.cpp (+ terrainMaker::testPatch), terrainView.h/.cpp, grounds in content.cpp/tileCatalogue, the row walks in
   isometricLevel.cpp and lighting.cpp (flat shader for rooms/black), world (surface bodies, addTerrainPatch, save/load,
   takenAt), flight (mass/outline), nav panel "Add terrain (test)", main.cpp passes meshes. Tests terrain_test.cpp;
   renders terrain_render.cpp.
2. Lit + sun: a directional light for terrain bodies/planets; ambient; outdoor rooms (open ground lit with floors on it
   that have no walls between); heights below the shown floor (alpha clamps at 0) for lights.
   **Built 2026-11-29 (uncommitted)**: lighting::sunlight per region (saved; Shift+F9 panel edits it; default front left,
   40 deg), a directional mode in the light shader, a pass per outdoor room on decks with terrain; scanOf joins floors
   and open tiles on terrain decks; addTerrainPatch turns the region's sun on. Left for later: heights below the shown
   floor still clamp at 0 (lamps' falloff on low ground is approximate).
3. Walking on terrain (height follows the surface, cliffs block, deck follows height), hover/picking with heights,
   cave cutaway (above the player's deck cut away, cut rock hatched, lower decks darker).
   **Built 2026-11-30 (cloud)**: a tile is standable when it has ground and no cliff (no corner over maxRise above its
   lowest); the walking ground takes the terrain (walking::ground::land), its deck is floor(height / 2) and the view
   follows; the figure is lifted to its floor. "Walk on it" in the nav panel puts the player on a terrain body. Cutaway:
   tops capped at the shown deck's top, the cut tops shaded darker. Hover picks the tile whose drawn top is under the
   cursor (pickOnTerrain). Tests: terrain_test (walking, cutaway, hover); render terrain_walk_render.
   **Then, the same day: caves and a ramp.** A tile has floors: its surface (if standable) and its caves' floors
   (terrain::caveFloors: empty runs at least terrainTuning::headroom = a deck high, rock over them). The player keeps
   its height (player::height, saved as "height"); each step goes onto the floor nearest it, within
   terrainTuning::stepUp = 1 half step (terrain::floorNear), so it keeps to a cave, or to the ground over it. Drawing
   (shownTopOf, shared by the mesh and the picking): a column the cut goes through shows a cave's floor there (not the
   cut plane), and a cave's mouth (its open space reaching above the tile's lowest corner) is drawn flat at the cave's
   floor. The test patch: a ramp up the plateau's cliff at the left (4 tiles wide, about a half step a tile); the cave's
   floor is the ground in front of the cliff (the first standable tile, not the cliff's foot), it is carved wherever the
   column reaches over its roof, and its mouth is carved wider than the tunnel so the scree beside it doesn't hide it.
   Tests walk the player up the ramp to the highest ground and into the cave and out again (tests/land_route.h finds
   the routes over the floors and walks them with player::walk).
   **2026-12-01, the view uncut (the user asked):** Ins, or a toggle button right of the down-deck button (gui/uncut.png),
   draws all of the ground with no cutaway (terrainMesh::update and pickOnTerrain take _uncut; shownTopOf takes the cut's
   deck, terrainCut::none for none). Heights stay drawn from the shown deck, which still follows the player. A toggle,
   so it is turned off to look at the slices or to build; not saved.
   **2026-12-01 (local), the cave view (the user asked):** walking into a cave (terrain::inCave: on a cave floor, rock
   over it) turns the uncut view off and fades the rest of the ground to black over 0.45 s (terrainMesh::setFade, only
   the colours change), leaving the cave: terrain::caveAround, its floors joined as the player walks them and the tiles
   round them. Walking out (onto the mouth, open above) fades it back and puts the uncut view back as it was (main.cpp,
   `cave`). Also fixed locally: the lit view skipped the player on a bare tile of a built-only deck (open ground).
   **Not yet**: cut rock isn't hatched (darker only); the lit figure is dark in a cave at night (only its torch shows);
   no way back from a terrain body to the station once "Walk on it" has moved the player there.
4. Asteroids as terrain lumps (generator from region kinds' rocks; replace rock items; mass/outline from cells).
   **Decided 2026-12-01 (the user):** various rounded and rougher types; hanging undersides; caves only rarely; old saves
   converted; overlap counts the lump's full height.
   **Built 2026-12-01 (cloud):** the terrain store keeps each column's foot (terrain::bottomOf, file format SBTERR2; a
   format 1 file loads with every foot on the floor), so a floating body's underside is real rock under its rim (its mass,
   its overlap); caves are only looked for above the foot. terrainMaker::asteroid: a wandering rim, a dome over it, knobs
   and bumps the rougher it is (roughness 0..1 from the seed), an underside hanging under the rim (deepest in the middle),
   the region kind's rocks (now grounds, [ground.<key>]; content.cpp checks them so) in 3D clusters, and a cave about one
   in seven (a tunnel a deck high in from its edge, at its rim, with rock over and under it). The drawing's faces go down
   to each column's foot, and show the underside under a neighbour's foot. world::addAsteroid makes one (decks up
   through its height, their area its lump's tiles) and settles it with its rim's deck level with the grid's deck 0
   (world::asteroidDeckOffset), so from a deck 0 it is cut near its rim. Nothing is built on an asteroid. Old saves:
   world::convertOldAsteroid, on load: the same rocks in the same shares, about as wide, where it was.
   Tests: terrain_test (asteroids, the feet, the old save converted), region_test and regiongen_test (rock read from
   the terrain); render asteroid_render.
   **Not yet:** a cave's mouth may be sealed by the thin rock at the rim (nothing walks on asteroids yet); asteroids
   aren't in the exterior view (O), like the test patch.
5. Planet landing-site regions (256 x 256: chunk culling, generator, sun, landing/parking on flat ground), building on
   terrain with levelling. Then mining digs cells.
