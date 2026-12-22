# Station exterior: decks of any shape, the outside view, things mounted outside

## Decisions (agreed 2026-11-17)
- The floors you build are the station's shape (the hull).
- Decks can be non-rectangular.
- A new game starts small.
- Radiators use real T^4 radiation.
- Solar arrays run on their own (like a generator) in constant sunlight. A day/night cycle comes later, once the user
  has decided how planets and suns fit in.
- No ships yet (the user has other ideas for them); just a docking jetty.

## Done 2026-11-17 (steps 1 to 4 in one run)
1. **Decks.**
   - Every deck shares the station's grid, so decks line up and risers meet as before, with no coordinate changes.
   - Each deck has an area mask (`isometricLevel::inArea/setArea/areaText`) of any shape. Nothing can be placed
     outside it, and tiles outside it aren't drawn.
   - Saves write `N.area` beside `N.level` as rows of `#` and `.`. An old save has none, so all of it is area. A deck
     taken away has its files removed on save.
   - `station::insertNewIsoLevel`. Each deck knows the deck below it (`relinkLevels`).
   - `decks.h/.cpp`:
     - Shapes: rectangle, octagon, cross, round.
     - `setArea/addArea/removeArea` never take a tile with something built on it.
     - `startingStation`: a 48x48 grid, the lowest deck a 24x18 area with a walled 12x8 room, the deck above an
       18x14 octagon.
     - `drawGuides`: an amber edge round the area, the hull outline of the deck below in cyan, and the whole grid while
       growing.
   - `deckPanel` (D or its button):
     - Lists the decks and switches between them.
     - Grow and Shrink tools for dragging the area, and setting the area to a shape.
     - Adding a deck above or below; taking an empty one away.
2. **Exterior view** (`exteriorView.h/.cpp`, O or its button).
   - Decks are stacked 40 world units apart. Each floored tile is a hull block. Its roof shows where nothing is built
     above, and its near sides show where the next tile is open.
   - A walled side is plating with a lit or dark window. An unwalled side is open, drawn dark with a red frame.
   - Outside items (fixtures on bare tiles) are drawn on their decks; a starfield is behind.
   - The hovered deck lights up, and a click goes inside it. The legend counts decks, hull tiles, open edges and
     outside items.
3. **Outside mounting.**
   - `mount = "outside"` (`tileTypeInfo::outside`): on a bare tile, beside the hull or on the roof of the deck below
     (`isometricLevel::mountedOutside`). No floor can be laid under it.
   - The loader requires the ports it needs. Outside items connect through ports only.
   - `fluid.radiator = { area_m2, emissivity, conductance, litres }`:
     - `fluid::radiatedWatts` gives e sigma A (T^4 - Ts^4) with Ts = -270 C.
     - In `fluidNetwork` it is solved as a W/K to space through the current temperature, redrawn every tick.
     - Exposed as `fluidRadiator` and `totalRadiated`; the tile panel shows kW radiated and the liquid's temperature.
   - Content is in `outside.toml` (the Outside tab):
     - Radiator panel: 3x1, 6 m2.
     - Large radiator: 4x2, 20 m2.
     - Solar array: 2x2, a 2.5 kVA generator through a power port.
   - The content editor has a Mount field and a radiator liquid kind; the writer writes both.
4. **Docking jetty.** A 4x1 outside storage machine (20 m3, 40 t) with an item port at its hull end, for ships later.

Tests:
- `deck_test.cpp`: shapes, the starting station, areas, saving, adding decks, outside rules, radiator physics, solar
  feeding a light, a jetty to a container by tube, picking a deck from outside.
- `exterior_render.cpp`: a hidden-window render of the views.

## The view redone, 2026-12-22
2026-12-22, the exterior view redone (user): O no longer draws its own hull blocks, windows and red edges. It toggles the
same whole stack as being outdoors on terrain: every built deck of the body and of those beside it at its height, in its
real art, with asteroids and terrain uncut, lit (exteriorView.h: stackOf, toDraw, pick). In space, stepping onto a jetty,
collar or frame turns it on; walking inside goes back to the one deck.
Roofs, the same day (user): drawn over every floor with none above it, and plating from the walls' tops up to the deck
above; they follow the floors and wear with them, nothing is placed or saved (roofs.h; items roof, roofEdgeLL/LR, never in
the menu; art by tools/art/roof_art.py, to be painted over). On terrain only rooms walled all round have one (my rule), the
player in such a room counts as inside, and roofs come off while a tool or a view is on.

## Later
- A day/night cycle (sunlight on solar arrays, and maybe on radiators).
- Ships at jetties.
- Heat lost through roofs and undersides.
- Placing directly in the exterior view.
- Growing the station's grid itself.
