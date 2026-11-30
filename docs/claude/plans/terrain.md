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
4. Asteroids as terrain lumps (generator from region kinds' rocks; replace rock items; mass/outline from cells).
5. Planet landing-site regions (256 x 256: chunk culling, generator, sun, landing/parking on flat ground), building on
   terrain with levelling. Then mining digs cells.
