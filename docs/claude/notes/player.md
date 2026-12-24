# player

The player character (a non-humanoid cylinder) - inventory, hotbar, torch, controls; user decisions of 2026-11-25

Asked for on 2026-11-25: a player, non-humanoid (a cylinder for now), with an inventory of 4 x 8 = 32 slots of 10 kg
each, a hotbar of 5 quick slots (top left since 2026-12-23), and a torch toggle that lights a small area the way it last moved.

User decisions:
- **Controls:** WASD moves it (screen directions), 1-5 pick the hotbar slot. To free those keys the Decks panel moved
  from D to Shift+D and the speeds 1x/2x/4x moved from 1/2/3 to F1/F2/F3. H toggles the torch, Tab the inventory.
- **Walls:** walls and solid things (machines, lamps...) block it; a door was added (a wall item with
  `passable = true`, which still counts as a wall for heat and light). The derelict room got one.
- **Hotbar:** 5 more slots of their own (37 in all), 10 kg each; the picked one is "in hand" for tools and building later.
- **Filling it:** from crates by hand (Take/Put in a container's tile panel when the player is next to it). Repairs are
  unchanged: they still take from the station's storage.

**Why:** the user is moving the game from a pure builder view towards a character in the station.

**How to apply:** repairs and building don't use the player's inventory unless the user asks. See [[damage-system]] and
[[simulation-roadmap]].
