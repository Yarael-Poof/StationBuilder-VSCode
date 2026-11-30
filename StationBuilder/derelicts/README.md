# Derelicts

The layouts derelicts are made from: blueprint files, the same format the Blueprints menu saves (see
`blueprints/README.md`), kept here so they aren't in the menu. A kind of region names one by its file name without
`.toml` (`content/regions.toml`, `[[region.<key>.derelict]]`, `layout = "old_relay"`).

When a region is made, each derelict is pasted onto a deck of its own, then:

- worn by the damage its kind of region gives it, in patches, with holes where it is worst;
- its containers emptied and given the region's loot, and its tanks drained to at most a quarter.

Its docks keep whole enough to dock at, and the floors near them whole, so there is a way in.

| File | What it is |
|---|---|
| `old_relay.toml` | A small relay station: a hall with a generator, crates and a tank; a workshop with a smelter; a docking jetty on the lower right |
| `wrecked_freighter.toml` | A small freighter's hull: a cockpit, a hold of containers, an engine room, an engine and a propellant tank on frames; a docking collar on the hold's lower right side |

To make one: build it on a deck, copy it (C, then drag), save it from the Blueprints menu (B), and move the file from
`blueprints/` to here. Its docks must face the lower right (LR), as the docking jetty does unturned: a docked ship lies
square to what it docks at, and the starter ship's collar faces the upper left.
