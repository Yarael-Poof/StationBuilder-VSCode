# Gameplay designer

Open `techtree.html` in Edge or Chrome (double-click it). Press **Open game folder**, pick the `StationBuilder` folder,
and **Save** writes what you changed. Then press F5 in the game. The page's Help has the controls. It has two sides:

- **Tech tree** writes `StationBuilder/progression/techtree.toml`, plus `events.toml` beside it when there are events. The
  items, materials, recipes and regions it offers are read from `content/*.toml`.
- **Content** changes the items, materials, grounds and places in `content/*.toml`. `StationBuilder/content/README.md` has
  the fields, and what saving does to a file. When you add a field to the game's loader, add it to `ORDER`, `FORMS` and
  the checks in the page too. A field it doesn't know is kept, but not shown.

The game reads `techtree.toml` when it starts and with F5, and lists what is wrong with it in the content panel (F6). It
doesn't read `events.toml` yet. What a tech unlocks is locked in a new game until it is learnt. There is no way to earn a
tech yet: debug mode (the bug button) has a switch for each, and one for everything. Saves from before the tree have
everything unlocked. A tech's abilities, events, cost, minutes and `found` do nothing yet.

## `techtree.toml`

```toml
[branch.industry]                       # a group of techs, for its colour
name = "Industry"
colour = "#d8b04a"

[tech.smelting]
name = "Smelting"
text = "What the player reads."
branch = "industry"
at = [34, 2]                            # its place in the tree, in steps of 20 px
requires = ["prospecting", "liquid_loops"]
found = ["iron_ore"]
minutes = 15
cost = { iron = 400 }
unlocks.items = ["crusher", "smelter"]
unlocks.recipes = ["smelter/Smelt FeNi"]
unlocks.events = ["first_smelt"]

[ability.resource_scanner]              # something the player can do that isn't an object
name = "Resource scanner"
text = "Notes."

[planned.items.slip_coil]               # on the tree, but not in content/ yet
name = "Slip coil"
text = "Notes."
ship = true                             # listed with the ship parts

[planned.materials.liquid_argon]
name = "Liquid argon"
phase = "liquid"                        # or "solid"
colour = "#4aa3d8"

[planned.recipes."plasma_furnace/Smelt copper"]
name = "Smelt copper"
machine = "plasma_furnace"
```

`[planned...]` things (items, materials, recipes and regions) are only notes: nothing is made in the game. **Make it in the
game** starts the real one on the Content side. Once the content files have it under the same key, the tree uses that. A recipe's key is its machine's key, a slash and its name.

| Field of `[tech.<key>]` | Meaning | Default |
|---|---|---|
| `name`, `text` | What the player reads | the key, nothing |
| `branch` | A `[branch.<key>]` | the first |
| `start` | `true`: known in a new game | `false` |
| `requires` | Techs to learn first | none |
| `any` | `true`: one of `requires` is enough | `false`: all of them |
| `found` | Materials the player must have come across first | none |
| `minutes` | Time it takes to learn | 0 |
| `cost` | Materials it uses up, kg | nothing |
| `unlocks.items` | `[item.<key>]`: buildables and ship parts. For walls, the one in the build menu stands for all four | none |
| `unlocks.materials` | `[material.<key>]` the player now knows about | none |
| `unlocks.recipes` | `"<item key>/<recipe name>"` | none |
| `unlocks.regions` | `[region.<key>]`: kinds of place to put on the sector map | none |
| `unlocks.abilities` | `[ability.<key>]` | none |
| `unlocks.events` | `[event.<key>]` in `events.toml`, started when it is learnt | none |

Anything no tech unlocks is available from the start.

## `events.toml`

```toml
[event.relay_signal]
name = "A signal from the old relay"
text = "What should happen."            # a note until the game has an event manager
```

In these two files, fields the page doesn't know are kept when it saves. Comments added by hand are not.
