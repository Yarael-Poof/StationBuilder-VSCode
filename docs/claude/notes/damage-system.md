# damage-system

The user's decisions (2026-11-22) for item damage, repairs and the derelict start, with the shader-based damaged look

Decided by the user on 2026-11-22, for a derelict-station start. The user is meanwhile designing power generation and
industries themselves.

- **Effects: works worse, then stops.** Condition is 0-100%.
  - Damaged items lose performance: generators give less, cables lose more, pumps and machines slow down, walls and
    floors leak heat.
  - At 0% an item is broken: it stops and drops out of its network.
  - A broken floor or wall is a hole.
- **Repairs: a repair tool, with items saying the cost.** Click or drag to mark things for repair; they mend over game
  time.
  - Each item can list the materials for a full repair in its content (taken from storage on the vessel).
  - An item listing nothing repairs free, so the costs can come with the user's industry design.
- **Wear during play: not yet.** Only the derelict start is damaged. Damage from heat and overload was offered and
  deferred.
- **The look:** no damage artwork. A shader draws rust, scratches, cracks, holes and scrap over damaged sprites.

Built on 2026-11-22:
- **Condition:** `tileObject::damage()`, saved as "damage=0.6" and left out of copies. Change it through
  `isometricLevel::setDamage`, which marks the level changed when it crosses a tenth.
- **Broken things drop out** in each `networkMedium`'s `hasNode`. Nodes carry `condition`.
- **Effects:** in electricalNetwork, thermalNetwork, fluidNetwork, logistics, processing (status `broken`) and
  flight.
- **The look:** `damageLook.h/.cpp`, one shader also used by the lighting's passes.
- **Repairs:** `repair.h/.cpp`, a repairSystem on each vessel. The tool is F or the spanner button.
- **Derelict start:** `decks::derelictStation`.
- **Content and docs:** the `repair = { iron = 4 }` field; content/README.md "Damage and repairs".
- **Tests:** scratchpad `damage_test.cpp`. The bench is `Lighting2DDemo derelict`.

**Why:** the user wants the game to start as a derelict station that needs repairing.

**How to apply:**
- Keep repair costs data-driven.
- Don't add wear until the user asks.
- See [[simulation-roadmap]] and [[direction-3d]].
