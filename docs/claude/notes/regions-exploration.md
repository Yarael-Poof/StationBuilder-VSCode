# regions-exploration

Regions (instanced areas: asteroid fields, derelicts), bodies on a region grid, travel between regions - design agreed 2026-11-28

Agreed 2026-11-28, before any code: the game grows from one local area (`world`) to regions.

- **Model:** the world holds regions; a region holds bodies (today's `vessel`, generalised: station, ship, derelict,
  asteroid; all made of tiles, each with its own simulations). Bodies at rest sit on a region grid at whole-tile and
  whole-deck offsets (as docking already does) and the deck view draws them together; ships in flight are on the nav
  map only.
- **Decisions:**
  - Regions with the player's things in them tick; the rest are frozen. Tick performance can be optimised later.
  - Bodies on the grid all face the same way (heading 0), as docking does; quarter turns maybe later.
  - Between bodies: walk across where walkable tiles touch, or through docks. No EVA yet.
  - Travel takes game time in transit and costs fuel; no instant jumps as a mechanic. A debug instant jump with no
    cost is wanted for testing.
  - Regions are bounded, about 2 km across, and travel leaves from the edge.
- **Mining:** the player doesn't mine asteroids. A ship has a mining tool that breaks asteroids, and a collector to
  gather the pieces. The user calls a tractor beam "too cliche" and wants to give it background later, so don't name
  or theme it as one. Player-interactable bodies are still wanted, for planetary exploration later.
- **Travel lore:** the user's README roadmap has FTL as slip-depth tiers with a dedicated ship system. The travel
  built now is a placeholder for that; don't invent a competing mechanic.

- **Progress:** steps 1 (regions in code, saving) and 2 (region grid, parking, walking across bodies, test asteroid)
  built 2026-11-28; the user then asked for step 3 (sector map, travel with transit + fuel, debug free jump), built the
  same day. Step 4 (regions made from `content/regions.toml`: asteroid fields, ice fields, old relays; derelicts
  from blueprint layouts in `derelicts/`, worn, with loot) built 2026-11-29. Plan:
  `obsidian/StationBuilder/Claude Plans/regions.md`. Step 5 (ship mining) was agreed 2026-12-22:
  only while parked beside an asteroid; a sub-surface laser cuts loose pieces off, and a small self-contained limpet
  drone fetches them, flying over the terrain in the ship's view with eight sprites at 45 degree steps. All built
  2026-12-22, tried in the game and liked by the user. Details in the plan.
- **Planets:** ships arrive in orbit and leave from there (2026-12-24): see [[planet-terrain]].
- **Derelict docks face LR:** docked grids don't turn and the starter ship's collar faces UL, so every derelict
  layout's dock must face the lower right.

**Why:** the user wants exploration (travel to instanced areas with several things in them) before resource gathering.

**How to apply:** build in steps (regions in code -> region grid -> sector map and travel -> generated regions from
content -> ship mining), stopping for in-game testing. See [[player]], [[simulation-roadmap]], [[damage-system]].

Parking the way a ship points (2026-12-24, asked by Mike; replaces "parks and lands at heading 0"):
- A parked or landed ship keeps the nearest of the eight headings (`vessel::gridTurn`; saved as `grid_turn`, older saves are 0).
  Docking is still square. Everything else at rest is still square.
- `gridOffset` alone no longer says where a parked ship's tiles are. Use `world::spotOf` (`gridSpot::toGrid`, `toOwn`), or
  `besideVessel::toViewed` and `toOther`; `besideVessel::apart` means the two bodies' tiles don't line up, and `offset` is unused.
- Drawing: each turned ship is on a grid of its own, drawn whole between what is behind it and what is in front (`paintParts` in
  isometricLevel.h), in the same lit picture as the rest.
- Walking across: `world::walkPlayer`; by a turned body the player's circle is tried point by point (`walking::ground::turned`).
- Landing looks for flat ground under every tile the ship lies over as it points, and tries other headings only if there is none.
- Checks: parking_test. Pictures: parking_render.
