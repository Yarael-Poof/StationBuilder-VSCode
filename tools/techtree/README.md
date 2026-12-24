# Tech tree designer

Open `techtree.html` in Edge or Chrome (double-click it). Press **Open game folder**, pick the `StationBuilder` folder,
and **Save** writes `StationBuilder/progression/techtree.toml`, plus `events.toml` beside it when there are events. The
page's Help has the controls. The items, materials, recipes and regions it offers are read from `content/*.toml`.

The game doesn't read these two files yet. They are kept out of `content/`, where it would warn about sections it doesn't know.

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

`[planned...]` things (items, materials, recipes and regions) are only notes: nothing is made in the game. Once the content
files have the real one under the same key, the tree uses that. A recipe's key is its machine's key, a slash and its name.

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

Fields the page doesn't know are kept when it saves. Comments added by hand are not.
