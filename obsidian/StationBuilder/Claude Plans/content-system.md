# Content system: data-defined items, materials, machines and logistics

## Context
Until now every item is a row in `tileCatalogue.cpp` and every texture a line in `main.cpp`, so new things need code.
The user wants to be creative without that: define tile objects (machines, tanks, storage), materials (solids,
liquids) and what machines consume and produce, in files. Machines can be several tiles big, rotate, and have ports
on their faces for power, liquid, heat and physical items. That needs materials, storage and item logistics too.

## Decisions (agreed 2026-11-15)
- **Format:** TOML text files with live reload (F5) and an in-game Content panel for errors and previews. Other tools
  can generate the files later; an in-game editor is optional, last.
- **Code = behaviours, files = everything else.** A fixed set of behaviours (conduct / make / use power, hold / pump
  liquid, heat, store items, run recipes, ports). Definitions combine them with numbers, art, footprint, ports,
  recipes. Existing items move into files too (no catalogue in C++).
- **Item logistics: item tubes**, a network laid like pipes, moving materials between ports at a rate.
- **One liquid per pipe network.** Joining two liquids faults the network (like frequency mismatch) until separated or drained.
- **Mass and volume, not item units.** Materials have a density; storage holds a volume (optionally a mass limit);
  tubes move kg/s; recipes in kg (solids) and L (liquids). Matches the power and liquid sims.
- **Big machines rotate with R** so their ports can face any way. Art is one image: square footprints use it for
  every rotation, non-square ones its mirror image for the quarter turns (swapping the footprint's axes in
  isometric). Optional per-rotation art later. **Ports are drawn by the game**, not in the art: markers on the faces
  (power, liquid in its colour, items, heat; in/out arrows) on the placement ghost, on a selected tile, and in the
  matching view (power ports in P, liquid in L, items in the new logistics view).

## Subtasks (one at a time, each ends with something to try in game)

### 1. Content files (done 2026-11-15)
Done as below, plus: `[menu] tabs` sets the build menu's tab order; `content/README.md` is the field reference;
content.h/.cpp (loader), contentArt.cpp (art + F5 reload), contentPanel.h/.cpp (F6). Harness tests load the files
through scratchpad test_content.cpp; content_test.cpp covers the loader.
- toml++ (header-only) via FetchContent. `StationBuilder/content/` folder, scanned recursively: `[material.<key>]`
  and `[item.<key>]` tables in any file.
- Item fields map onto today's tileTypeInfo: name, tab, art, layer, wall edge, blocked message, electrical
  (conductor / riser / generator / load), fluid (pipe / riser / pump / tank / exchanger), thermal (mass / wall /
  duct), settings (toggle / number / hidden), line shape. Rotation families (Wall, Pump) and kind families (Riser) in files.
- Every existing item moved to files with the same keys (saves unchanged); textures registered from the files'
  art paths (main.cpp no longer lists them); line-art variants from a flag in the file.
- Validation with clear messages (file, item, field); bad items skipped, the rest load. F5 reloads files and art
  in place (placed objects pick up the new definitions). Content panel: load errors, item list, a preview.
- Test: all suites pass with the catalogue coming from files; reload changes a value live.

### 2. Liquids as materials (done 2026-11-15)
Done as below. Tank contents live on the tileObject (contents(), saved as "tank{@coolant=850}" / "@empty"), so
they survive rebuilds and saves; fluidNetwork binds tanks to their objects (bindTanks) on every station change.
Content: coolant (pink) + coolantTank. fluidState::mixed. Test: scratchpad liquids_test.cpp.
- `[material.x] phase = "liquid"`: colour, density, heat capacity (freezing/boiling later). Water + one more to prove it.
- Pipe networks and tanks carry one named liquid; heat capacity per litre from the material; mixing faults the
  network (red warning, pumps stop). Tanks: a liquid and contents; debug fill/drain with a chosen liquid.
- Liquid view / tile panel / inspector show the liquid's name and colour.

### 3. Ports and multi-tile objects (done 2026-11-15)
Done, with one simplification agreed in the summary: one node per tile per medium stays; a machine's ports of the same
kind on one tile share that tile's connection (separate in/out need separate tiles). Machines: hidden "r" turn, parts
(owner/cell/origin on tileObject), front tile holds and draws the machine, attachMachines() on load, internal links
(networkMedium::internalLinks), port markers (machineView). Pump is one item "pump" with ports + per-turn art; old
pumpUL..LR are [aliases]. Content: machines.toml (largeTank, largeGenerator, plateExchanger). Test: machines_test.cpp.
- `footprint = [w, h]`, a rotation per placed object (R), mirrored art for quarter turns of non-square footprints.
- One object across several tiles: placement checks every tile, the ghost shows the whole footprint and its ports,
  the bulldozer removes it whole, saved once (anchor tile) and rebuilt on load.
- Ports `{ tile, side, carries = power|liquid|items|heat, flow = in|out }`, rotated with the object.
- Network refactor: ports become their own nodes (a node per port, not one per tile per medium), so a machine's
  input and output pipes stay separate networks. Power port = load or source through that face; liquid port links
  to the pipe on that face; heat = waste heat into its tiles' air (or a coolant loop through liquid ports).
- Pump, generator, exchanger re-expressed as definitions with ports. Port markers drawn in game (ghost, selection, views).

### 4. Materials as stuff: storage (done 2026-11-15)
Done: storage = { litres, kg } on items; contents on the tileObject in kg (saved "crate{@iron_ore=500;@ice=120}");
storage:: API in tileCatalogue.h (summary, usedLitres/Kg, room, put, take, empty) for tubes and recipes to use; tile
panel fill bar + testing buttons. Content: solids ice, iron_ore, iron, slag, waste; crate (1x1), cargoContainer (2x1,
item ports). Stored mass doesn't add heat capacity yet. Test: storage_test.cpp.
- `phase = "solid"` materials: density (bulk), colour/icon. Storage behaviour: capacity in volume (m3 / L) and
  optional mass limit, holding several materials. Tile panel shows contents (kg, volume used).
- Debug spawn / clear materials in a container for testing.

### 5. Item tubes (done 2026-11-15)
Done: items medium (tubes by shape, item ports, one-tile containers on all sides); logisticsNetwork (logistics.h/.cpp)
moves out->in, then out->buffers, then buffers->in, at the slowest tube's rate per network, round-robin; per-container
filter (accept=..., tileObject::accepts) instead of per-port priorities; blocked = receivers exist but none take it;
logistics view (I, logisticsView.h/.cpp, gui/items.png); tube + tube riser (4th Riser kind). Test: logistics_test.cpp.
Machines that only process items (no storage) aren't endpoints yet: subtask 6 adds them.
- A tube line piece (shapes and R like pipes) and an items network medium; item ports on machine faces.
- Each tick, outputs push into connected inputs at the tubes' rate (kg/s), with priorities/filters per port.
- Logistics view (key I): tubes, flows, blocked ports; port markers for items.

### 6. Processing (done 2026-11-16)
Done: `[[item.x.recipe]]` (name, time, in, out, heat; in/out keep the file's order) and `max_temperature` on the item;
the loader checks each solid/liquid input/output has an item/liquid port facing the right way, and that a processor
isn't storage, a tank or a pump; hidden setting `rc` picks the recipe. Buffers on the tileObject (contents() = inputs,
outputs() = outputs, saved "@iron_ore=10;@>iron=6"), 2 cycles each (recipes:: in tileCatalogue.h). processingSystem
(processing.h/.cpp): liquids in/out through liquid ports straight from/to the island's tanks (fluidNetwork
takeLiquid/putLiquid, 2 L/s a port); speed = power fraction; idle machines switch their load off
(electricalNetwork::setLoadIdle); statuses off / no recipe / waiting / output full / too hot (2 C hysteresis) /
starting / no power / low power / working; recipe heat as a tileHeatSource. Logistics: machine item ports are
endpoints (a "both" port is an in and an out). Tile panel: recipe combo, status, cycle bar, buffers, Fill inputs /
Empty outputs (testing). Logistics view: status label + cycle bar per machine, counts in the legend. Content:
industry.toml (Industry tab): miningIntake (2x2, 2.5 kW, mine iron ore / ice), smelter (2x2, 4 kW, ore -> iron +
slag, 2 kW heat, stops above 60 C), recycler (2x1, 1.5 kW, waste -> water + slag, ice -> water). Test:
processing_test.cpp.
- `[[item.x.recipe]]`: name, time per cycle, in/out (kg of solids, L of liquids), power use, heat. Recipe picked in
  the tile panel. Input and output buffers; power shortfall slows it; full output / missing input / no power /
  too hot stall it with the reason shown. Raw materials come from recipes with no inputs (e.g. a mining intake).
- Example content: ore -> metal + slag, waste -> water.

### 7. In-game definition editor (done 2026-11-16, replaced 2026-12-24)
2026-12-24: taken out of the game at the user's request. The designer, tools/techtree/techtree.html, does this now, with
grounds and regions too, and F5 reads the files again. contentWriter stays, for blueprints and the tests. As it was:
Done: F7 contentEditor (contentEditor.h/.cpp): list (items by tab, materials), form for every field (sections with
open all / close all), preview (art fitted to the turned footprint as fitSprite does, ports drawn with
machineView::drawPortMarker, click a face to add a port / click again to cycle its flow / right-click to remove),
live problems via content::readItemText / readMaterialText (the loader's own checks, catalogue untouched), the TOML it
writes. contentWriter (contentWriter.h/.cpp): itemText / materialText (defaults left out; r, rc, c settings left for
the loader to add; loads as watts at 230 V), findEntry / writeEntry / removeEntry replace just that table (keeps other
tables, comments above it and before the next table, line endings; <file>.bak of the first text each run), then
content::reload. Keys of existing entries are fixed (Duplicate for a new key). Opened from F6 ("Edit it", "New item",
material "edit") and the tile panel's "edit" button. Not edited: families, tab order, aliases. Esc now leaves build
or bulldoze mode first, then clears the selection; Delete/PageUp/PageDown are ignored while typing. Test:
contentwriter_test.cpp (every item/material round-trips; whole game rewritten through the writer loads identically).

## Verification (each subtask)
Scratchpad harness tests for the new code plus all existing suites; a hidden-window render check of anything
visual; CMake debug build; launch the game for the user to try.
