# Content files

Everything you can build, and every material, is defined in the TOML files in this folder. The game
reads every `.toml` file here and in any subfolder, in path order, when it starts.

- **F5** reads the files again while the game runs. Placed items take on the new numbers, art and settings at once.
- **F6** opens the Content panel. It lists problems found in the files (errors in red, warnings in amber), every
  item and material, and a preview of the item you pick.
- **The designer**, a page outside the game, has a form for everything here (see below). It writes these same files.

The tech tree is beside this folder, in `progression/techtree.toml`, and read with these files. It is made with the
designer, `tools/techtree/techtree.html` (its README has the fields). Items, recipes, materials and regions that a tech unlocks are locked until
it is learnt. F6 always shows materials' real names.

A file can hold any mix of the sections below. Splitting them into files (`power.toml`, `liquids.toml`, ...) is
only for tidiness, so put new things wherever suits you, for example in a subfolder of your own.

When something is wrong, the message names the file, line and field, e.g.
`content/power.toml:14 [item.generator60]` / `electrical.generator.hz: must be a number above 0`.

- **An item with an error** is left out, or keeps its previous definition when reloading.
- **Everything else still loads.**
- **Unknown fields** get a warning, so typos show up.

TOML basics: `key = value`, text in `"quotes"`, `#` starts a comment, `[item.cable]` starts a table, and
`{ a = 1, b = 2 }` is a small table on one line. `electrical.load = { watts = 60 }` is the same as
`electrical = { load = { watts = 60 } }`.

## The designer

`tools/techtree/techtree.html` changes these files for you. Open it in Edge or Chrome, press **Open game folder** and pick
the `StationBuilder` folder, then press **Content**. Save there, then press F5 in the game.

- **The list** on the left has every item (by build menu tab), material, ground and place (`[region]`). Pick one to change
  it, or make a new one with **+ New** or **Duplicate**.
- **The form** in the middle has the fields below, in sections. A green star marks a section with something in it.
- **The picture** on the right shows the art fitted to the footprint, as the game places it, with its ports. `<` and
  `>` turn it. **Click a face** of the footprint to add a port there (it carries what "new ports carry" says). Click a
  port again to change which way it goes. Right-click a port to remove it.
- Below it are the **problems** the game would find, what uses the thing, the tech that unlocks it, and **the text it
  writes**. Nothing is saved while something changed has an error.
- **Undo** and **Redo** go back over every change. **Revert** goes back to what the file has. **Take out** takes the thing
  out of its file.

What saving does to a file:

- Only the values that changed are replaced. The rest of the file, and the comments, stay as they were.
- A new thing goes in the file you pick, `content/custom.toml` unless you choose.
- The first time a file is saved, its old text is kept beside it as `<file>.bak`. The game doesn't read `.bak` files.
- If a thing was also changed in the file since the page read it, the page asks before replacing it.
- A key can't be changed once it is saved, because saves refer to things by it. Duplicate it to make one with a new key.
- Changing an item's layer, wall edge or footprint, or whether it is a machine, needs a restart of the game. F5 isn't
  enough.

It doesn't change families (`[turns]`, `[kinds]`), the menu's tab order or aliases: edit those in the files.

---

## Items: `[item.<key>]`

The key is the item's name in save files. It must start with a letter, then letters, digits and `_` only.
**Don't rename the key of something already placed in a save:** the save would no longer find it.

| Field | Meaning | Default |
|---|---|---|
| `name` | Title in the build menu and panels | the key |
| `tab` | Build menu tab it appears in. Leave it out to keep the item out of the menu (the other walls and pumps, which R turns to) | not in the menu |
| `layer` | Which slot of a tile it takes: `"fixture"` (any number per tile, needs a floor or wall), `"floor"` (one per tile), `"wall"` (one per edge), `"background"` (the blank tile) | `"fixture"` |
| `mount` | `"outside"`: it goes on a bare tile (no floor) beside the hull, or on the roof of the deck below (see Outside) | `"inside"` |
| `hull` | `true`: plating round a hull (outside only). It can also be placed at a corner of the hull, so slopes can run round it | `false` |
| `cut_art` | A list of 8 pictures, one per eighth of a turn, of it cut low. They show while the deck is seen from inside, so tall things outside don't hide the rooms behind them | always `art` |
| `edge` | Walls only: the tile edge it stands on, `"UL"`, `"UR"`, `"LL"` or `"LR"` | required for walls |
| `art` | Image file, a path from the game folder (where `tiles/` is), e.g. `"tiles/heater.png"`. 64 x 64 pixels for one tile; the floor diamond's centre is at (32, 46.5). A machine can give a list of 4, one per quarter turn (see Machines), and anything a list of 8, one per eighth of a turn, for ships that turn (see Eight headings) | required |
| `blocked` | The red message when it can't be placed | "cannot place *name* here" |
| `shape` | `true` for line pieces: placed as Auto, straight, corner or T (Shift+R), turned with R | `false` |
| `draw_arms` | How the art shows its links: `"cross"` (the art is a four-way cross, cut down to the arms that actually link), `"cross_upright"` (the same, keeping an upright like a riser's), or another item's key (the art is drawn over that item's arms, e.g. a pump over `"pipe"` stubs) | as drawn |
| `electrical` | What it does with electricity (below) | nothing |
| `fluid` | What it does with liquid or gas (below) | nothing |
| `thermal` | Heat capacity, walls and air ducts (below) | nothing |
| `storage` | A container of solids: `{ litres = 1000, kg = 2000 }` (below) | not storage |
| `items` | An item tube: `items.tube = { kg_per_s = 20 }`, or a tube riser `items.riser = { kg_per_s = 20 }` (below) | not a tube |
| `settings` | Values the player can change on each placed one (below) | none |
| `footprint` | `[w, h]`: tiles it covers, w along the lower right, h along the lower left (see Machines) | `[1, 1]` |
| `ports` | Its connections, one per face (see Machines) | none |
| `rotates` | `true` to turn with R even with no ports and one tile big | `false` |
| `recipe` | What a machine makes: one `[[item.<key>.recipe]]` table per recipe (see Recipes) | makes nothing |
| `max_temperature` | Machines that make things: they stop while their air is hotter than this, C (see Recipes) | no limit |
| `frame` | Floors only: `true` makes it a frame, open structure outside the hull (see Frames) | `false` |
| `solid` | Floors only: `true` makes it a solid block filling its tile, as rock is (see Regions and the region grid) | `false` |
| `under_floor` | Line pieces that carry power, liquid or items (cables, pipes, item tubes): `true` lets it run under a floor (see Under the floor) | `false` |
| `passable` | Walls and fixtures: `true` lets the player through. A wall that is passable is a door (see The player and doors) | `true` for cables, pipes and tubes; `false` for everything else |
| `kg` | Its own mass, for a ship's mass | floor 400, frame 100, wall 150, cable, pipe or tube 20, other fixtures 300 |
| `engine` | A ship's main engine: `{ newtons, exhaust_velocity, fuel, pushes }` (see Ships) | not an engine |
| `thrusters` | Manoeuvring thrusters: `{ newtons, exhaust_velocity, fuel }` (see Ships) | none |
| `gyroscope` | Turns a ship: `{ newton_metres = 1200000 }` | none |
| `mining` | A mining laser: `{ kg_per_s, reach }` (see Ships) | none |
| `limpet` | A limpet's bay: `{ carry_kg, speed, reach, battery_s }` (see Ships) | none |
| `helm` | `true`: a flight console, which a ship needs (powered) to take orders | `false` |
| `dock` | A docking point: `{ tile = [x, y], face = "LR" }` (see Docking) | not one |

The layer, wall edge and footprint of an item that is already loaded can't change with F5, nor can whether it is a
machine; those need a restart.

### `electrical`: give one or more of these

Every circuit returns through the station hull, so a generator or load sits between its tile and ground.
Loads and generators connect through a cable on their own tile.

| Table | Fields |
|---|---|
| `electrical.conductor` (a cable) | `ohms` per tile (above 0, required), `henries` per tile, `amps` rating (the power view colours by it) |
| `electrical.riser` (a cable that also links to a riser directly above or below) | the same as `conductor` |
| `electrical.generator` | `volts`, `hz`, `va` (its rating), `ohms` internal resistance (all above 0, required), `henries` internal, `efficiency` 0..1 (what it burns that becomes electricity; the rest is waste heat on its tile) |
| `electrical.load` | either `watts` (a resistive load drawing that at 230 V, or at `volts` if given) or `ohms`; plus `henries` and `farads` for motors and the like (they lower the power factor) |

### `fluid`: give exactly one

| Table | Fields |
|---|---|
| `fluid.pipe` | `conductance` in (L/s)/kPa for one tile (above 0, required), `litres` it holds |
| `fluid.riser` | the same as `pipe`, and it also links to a pipe riser directly above or below |
| `fluid.pump` | `kpa` head with nothing flowing, `flow` L/s it can push against no pressure, `conductance`, `litres`. Give it ports: one liquid `in` and one `out`; it pushes from one to the other (and R turns it). With a gas, `flow` is in L/s of it at 100 kPa. A pump with no ports takes `pushes = "UL"` / `"UR"` / `"LL"` / `"LR"` and joins pipes in line (front and back) |
| `fluid.tank` | `litres` it holds, `conductance`, `liquid` (the liquid material it is placed full of; water if it doesn't say), `full = false` to place it empty. A gas tank gives `gas` (the gas material it is placed full of) in place of `liquid`, and `kpa`, the pressure it is full at (default 1000) |
| `fluid.exchanger` | `watts_per_kelvin` between its tile's air and the liquid, `conductance`, `litres` |
| `fluid.radiator` | `area_m2` radiating (both faces, required), `emissivity` 0..1 (default 0.9), `conductance`, `litres`. Outside items only, in practice (see Outside) |

Pipes, pumps, tanks and exchangers are perfectly insulated: only exchangers move heat between liquid and air.

**Liquids in a network.**

- A pipe network holds whatever liquid its tanks hold, and only one.
- If tanks holding different liquids end up joined, the network is *mixed*. Nothing flows until they're separated
  again or one of the tanks is drained. The liquid view shows a mixed network red.
- An empty tank takes whatever liquid fills it.
- Each tank keeps its liquid and how much it holds, and saves them: `tank{@coolant=850}`, or `tank{@empty}`.
- For testing, the tile panel can fill a tank with any liquid, or drain it.

**Gases in a network.** A gas runs in the same pipes, pumps, exchangers and ports as a liquid, with its own tanks:

- A gas tank takes any gas but no liquid, and a liquid tank takes any liquid but no gas. A gas and a liquid, or two gases,
  joined up are *mixed*, and nothing flows.
- A gas needs no filling: it spreads through its tanks and pipes however little there is, from high pressure to low.
- It is kept in kg. Its pressure is how much is packed into how many litres, and rises as it warms. kPa are counted from
  empty space, so 0 is nothing there.
- A full gas tank takes no more. A pump or compressor (`fluid.pump`) packs gas in harder, one way only: gas never runs
  back through it. It pushes with at most 50 times the pressure at its inlet, so it can't empty a tank all the way.
- A network needs a gas tank on it somewhere: the pipes' gas is kept with the tanks.
- Each tank saves its gas in kg: `gasTank{@oxygen=12.5}`.

**Radiators** (`fluid.radiator = { area_m2 = 6, emissivity = 0.9, conductance = 1, litres = 20 }`) shed the liquid's
heat to space as e sigma A (T^4 - Ts^4), with T the liquid's temperature and Ts deep space (-270 C). A hot radiator
sheds far more than a cool one: 6 m2 sheds about 2.3 kW with the liquid at 20 C and 3.8 kW at 60 C. `area_m2` counts
both faces. Like an exchanger, a radiator only works on a full network with liquid flowing through it.

### `thermal`: any of these

| Field | Meaning |
|---|---|
| `mass` | J/K it adds to its tile's heat capacity (a floor is 5000: the deck and its air) |
| `wall` | W/K through it, for walls (0.5 is a well insulated wall) |
| `duct` | W/K of air between its tile and the same tile one level up or down, when both have one (an air duct riser) |

### `storage`: a container of solids

`storage = { litres = 1000, kg = 2000 }`: it holds as much as fits in `litres` (1000 L = 1 m3), each material taking
`kg / density` of it, and if it gives `kg`, no more than that mass. A tile is 2 m x 2 m and a deck 2 m high, so a tile holds
8 m3 at the very most (and a cell of ground, half a deck deep, is 4 m3). It holds several solids at once; liquids go in tanks.

- **Saving.** What it holds is kept on it and saved with it: `crate{@iron_ore=500;@ice=120}`. If a save holds more than
  it fits now (its size changed), it keeps what fits and says so.
- **The tile panel** shows how full it is and what it holds. For testing, it can put a chosen solid in, take it out or
  empty it.
- **Bigger containers** can be machines with a footprint, and item ports for the item tubes (see `storage.toml`).

### `items`: item tubes

An item tube is a line piece like a pipe: give it `shape = true` and `draw_arms = "cross"`, and
`items.tube = { kg_per_s = 20 }` for how fast it carries. A tube riser (`items.riser`) also links to a tube riser
directly above or below. Each tile takes one tube.

**What joins up.** Tubes join containers into an items network: through their item ports (`carries = "items"`), or,
for a one-tile container with no ports, on any side. Each tick a network moves solids at up to its slowest tube's rate
in total (ports touching with no tube between them: 10 kg/s):

1. from `out` ports to `in` ports;
2. what's left over, from `out` ports to containers that go both ways (one-tile containers with no ports: buffers);
3. from buffers to `in` ports that still have room.

**The rules.**

- Buffers never pass things between themselves, and a container never sends to itself.
- A container only takes what it has room for, and only its filter's material if it has one. The filter is picked in
  its tile panel and saved as `accept=ice`.
- When several containers could send or take, the first in line changes every tick, so it evens out.
- An output whose network has receivers but none of them will take it is **blocked**.

The logistics view (I key, or the crate button) shows tubes lit while they move things, item ports, each container's
kg/s in or out, and blocked outputs.

### `settings`: a list, one table per setting

```toml
settings = [
    { key = "on", label = "Running", toggle = true, default = true },
    { key = "v", label = "Output voltage", default = 230, min = 210, max = 250, step = 1, unit = "V" },
]
```

- A **toggle** has `toggle = true` and a `default` of `true` or `false`.
- A **number** has `default`, `min`, `max`, `step` (default 1) and `unit`.
- `hidden = true` keeps a setting out of the tile panel.
- Keys are lower-case letters, digits and `_`. Only values that differ from the default go into save files.

Some keys mean something to the simulations:

| Key | On | Meaning |
|---|---|---|
| `on` | generators, loads, pumps | switched on (a toggle) |
| `v` | generators | output voltage |
| `t` | loads | a thermostat: it only draws power while its tile is colder than this |
| `s` | pumps | speed, % of full |
| `c` | line pieces | reserved for the shape (use `shape = true`) |
| `r` | machines | reserved for the turn (set by R when placed) |
| `rc` | machines that make things | reserved for the recipe (picked in the tile panel) |
| `u` | cables, pipes and tubes | reserved: `1` when it runs under the floor (use `under_floor = true`) |

---

## Machines: footprints, turns and ports

An item with `ports`, a `footprint` bigger than one tile, or `rotates = true` is a **machine**.

**Placing and removing it**

- R turns it a quarter clockwise before it is placed. The turn is saved as its hidden setting `r`.
- It is placed with the tile you point at in its middle.
- A machine bigger than one tile needs every tile of its footprint clear of other fixtures, and has them to itself
  while it stands.
- The bulldozer on any of its tiles removes all of it.

**Its picture.** It is drawn from its front tile (the lowest on screen), so its art can be bigger than one tile:

- For a footprint of w x h, the art is `32 x (w + h)` pixels wide and as tall as you like.
- The footprint's lower corner sits at the bottom of the image, `32 x w` pixels from its left edge. A 1 x 1 item is
  the usual 64 x 64.
- On a quarter turn a non-square machine's art is mirrored left to right, which fits the turned footprint.
- `art` can instead be a list of 4 pictures, unturned and then 1, 2 and 3 quarter turns clockwise, if it should look
  different each way (the pump's arrow).

**Eight headings.** A ship under way is drawn turned to the nearest eighth of a turn, with everything on it. `art` can be a
list of 8 pictures for that, on any item: unturned, then each eighth of a turn clockwise on the screen.

- With `r` quarter turns of its own, on a ship at heading `h` (in eighths), an item shows picture `(2r + h) % 8`. The first,
  third, fifth and seventh pictures are the list of 4.
- Each wall item's list starts at its own side: `wallUR`'s first picture is `wallUL`'s third.
- The odd pictures lie on upright rectangles, 45.25 px across and 22.63 px down a tile (a deck is still 40 px). The middle of
  the footprint is on the picture's middle column, 17.5 px above its bottom for one tile, and `ceil((d - 1) x 11.31)` px more
  for a footprint `d` tiles deep down the screen.
- Four-way art (`draw_arms`) goes up, right, down and left in its odd pictures.
- Pieces that look the same turned repeat their files.
- Without a list of 8: a flat floor is slanted by the game, a wall uses the pictures of the walls round the corner, and
  anything else keeps its nearest picture.

**Ports.** These are its connections, one table each:

```toml
ports = [
    { tile = [0, 0], side = "UL", carries = "liquid", flow = "in" },
    { tile = [1, 0], side = "LR", carries = "liquid", flow = "out" },
    { tile = [1, 0], side = "UR", carries = "power" },
]
```

| Field | Meaning | Default |
|---|---|---|
| `tile` | Which tile of the footprint, unturned: `[0, 0]` is its upper tile, x along the lower right, y along the lower left | `[0, 0]` |
| `side` | The face of that tile: `"UL"`, `"UR"`, `"LL"` or `"LR"`. It must be an outside face of the machine | required |
| `carries` | `"power"`, `"liquid"` (liquids and gases) or `"items"` (for item tubes) | required |
| `flow` | `"in"`, `"out"` or `"both"` (`"any"` is the same as `"both"`) | `"both"` |
| `only` | Liquid ports: the key of the one liquid or gas it passes, e.g. `only = "oxygen"`. A machine that gives two of them needs it on its `out` ports, or the first may fill the other's pipes | anything |

The game marks ports on the placement ghost, round a selected machine, and in the power, liquid and logistics views.
Each port gets a tag labelled **In**, **Out** or **Any** (for `both`), pointing into its face, out of it, or both ways.
Tags are yellow for power, blue for liquid and orange for items. `flow = "any"` is another way to write `"both"`.

How a machine joins the networks:

- **It connects only through its ports.** A cable or pipe on the tile across a port's face, pointing back at it,
  joins it.
- **Power:** one power port at most, used by its `electrical.load` or `electrical.generator`.
  - A machine bigger than one tile needs a power port to use power.
  - A one-tile machine can still use a cable on its own tile, as other devices do.
  - Its waste heat warms every tile it covers.
- **Liquid:** its fluid behaviour (tank, exchanger, pipe body) is on the tile of its first liquid port.
  - Inside a big machine, its liquid ports are one network (a big tank), or pushed from `in` to `out` by
    `fluid.pump`.
  - A machine with liquid ports but no `fluid` behaviour keeps them as separate networks: a machine that makes
    things moves liquid through them itself (see Recipes below).
  - A pump needs one liquid port `in` and one `out`.
- **Ports of the same kind on one tile share that tile's connection.** Give separate inputs and outputs their own
  tiles.
- **Heat capacity** (`thermal.mass`) is shared over its tiles.

See `machines.toml` for a large tank, a large generator and a plate heat exchanger.

## Outside: things mounted on the hull

`mount = "outside"` puts an item outside the station:

- **Where it goes:** on bare tiles (no floor) or frames in the deck's area: beside the hull (a floored tile next to one
  of its tiles), on the roof of the deck below (a floor directly under one of its tiles), or on frames.
- **What can't share its tiles:** no cable, pipe or tube can go on a bare tile, and no floor can be laid under it (a
  frame can).
- **Connections:** it reaches the networks only through its ports. Face a port at the hull, with the cable, pipe or
  tube on the floor across it. The loader insists on the ports it needs: a power port to use or give power, liquid
  ports for liquid, item ports for storage.
- **Exterior view:** outside items show there (O).
- **Roofs:** seen from outside, floors are covered by the items `roof` and `roofEdgeUL`, `UR`, `LL` and `LR` (structure.toml; UL and UR show on turned ships).
  They are never placed. Paint over their pictures, or point their `art` somewhere else, to change the look.

See `outside.toml`:

- **Radiator panel and large radiator:** liquid in at one end and out at the other, ports on the hull side.
- **Solar array:** a generator in constant sunlight.
- **Docking jetty:** a cargo hold reached through its item port at the hull end, ready for ships.

## Frames

A floor with `frame = true` is open structure outside the hull: a truss to build out on. It holds no air (the heat
simulation leaves it out, and a floor next to it has an open edge), and it isn't hull in the exterior view.

- **What goes on it:** cables, pipes, item tubes and their risers, pumps, and anything mounted outside. Things that need
  a floor (lights, heaters, crates, machines) don't.
- **Outside items on frames** count as mounted, however far the frames reach from the hull.

## Under the floor

Cables, pipes and item tubes (anything with `under_floor = true`) can run under a floor, out of the way of the deck.

- **The subfloor view (U, or the button beside the nav map's):** the deck goes faint and what runs under the floor shows
  bright. Building there puts a run under the floor; the bulldozer takes runs up and leaves the floor. Only items with
  `under_floor = true` go there.
- **On the deck:** runs under the floor are hidden, and the bulldozer leaves them alone. Taking up a floor takes up
  what runs under it.
- **They join what is on the floor.** A run under the floor is on the same node as its tile, so a cable under the floor
  links to a cable on the floor next to it, and powers a lamp standing over it. A tile still takes one cable, one pipe
  and one tube, on the floor or under it.
- **They go under machines.** A run under the floor takes no room on the deck, so it can pass under a machine (and a
  machine can be built over one). A cable on the floor still keeps a machine off its tile.
- **Floors only:** not under a frame (it is open: lay the cable on it) or a bare tile.
- **Saved and copied** with the `u` setting, so blueprints keep them under the floor.

## The player and doors

The player walks the decks (W, A, S, D), on floors and frames.

- **What stops it:** walls, and fixtures that aren't `passable`: machines, lamps, crates, risers. Cables, pipes and
  item tubes are passable by default, so it walks over them.
- **Walkways:** outside, on bare tiles, it walks on things mounted outside that are `passable`: the Docking jetty and
  the Docking collar. So it can walk from the station along a jetty and through a docked ship's collar into the ship
  (the starter ship has a door at its collar).
- **What lets it through:**
  - a door, which is a wall with `passable = true`;
  - a wall or fixture that is broken (a breach);
  - anything under the floor.
- **Doors:** `doorUL`, `doorUR`, `doorLR` and `doorLL` in `structure.toml`, turned with R like the walls. For heat and
  light a door is a wall: it keeps its room's warmth and its light in. Its `thermal.wall` says how much heat it lets
  through.
- **Making one:**

  ```toml
  [item.hatchUL]
  name = "Hatch"
  tab = "Walls"
  layer = "wall"
  edge = "UL"
  art = "tiles/hatchUL.png"
  passable = true
  thermal = { wall = 0.3 }
  ```

  Give each of the four edges an item, and a `[turns.<name>]` table so R turns them, as the walls have.
- **Its inventory:** 32 slots and the hotbar's 5, each holding up to 10 kg of one solid (Tab shows them). Standing
  next to a container, its tile panel has Take and Put buttons for each solid.

## Ships

A ship is decks like the station's, with parts that move it (`ships.toml`). On the nav map (N) it flies by Newton: its
mass is every item's `kg` plus what its tanks and containers hold, at the items' places on its grid.

- **`engine = { newtons, exhaust_velocity, fuel, pushes }`:** pushes the ship towards side `pushes` of its grid
  (`"UL"`, `"UR"`, `"LL"` or `"LR"`, unturned; R turns it). It burns `newtons / exhaust_velocity` kg/s of `fuel` (a
  liquid material), taken through its liquid port (flow `"in"` or `"both"`). Its `electrical.load` is drawn only while
  it fires, through its power port. An engine whose push misses the centre of mass turns the ship; the gyroscopes hold
  against it.
- **Electric engines:** leave out `fuel` (and `exhaust_velocity`): it runs on its `electrical.load` alone, its thrust
  following the power it gets, and burns nothing (the panel's delta-v is unlimited when every main engine is
  electric). It needs the load, and a power port if it is a machine. See the Electric drive.
- **Fuels:** any liquid or gas material can be a fuel. A new fuel is a new `[material.<key>]` with `phase = "liquid"`; give
  a tank `liquid = "<key>"` to hold it, and an engine `fuel = "<key>"` to burn it.
- **`thrusters = { newtons, exhaust_velocity, fuel }`:** small pushes any way, through the centre of mass, for fine
  moves. Fuel through a liquid port; with no `fuel`, electric like an engine (a load drawn while they fire).
- **`gyroscope = { newton_metres }`:** turns the ship, on its `electrical.load` (drawn only while turning).
- **`mining = { kg_per_s, reach }`:** a laser that cuts asteroids. While its ship is parked beside one, it cuts the nearest
  rock within `reach` tiles (default 8), `kg_per_s` of it at full power, a cell or a few at a time. Each ground's `yields`
  is thrown off as loose pieces of up to 4 t, which stay in the region until they are fetched; with 12 round it, it stops
  and waits. Its `electrical.load` is drawn only while it cuts. Give it an `on` setting to switch it.
- **`limpet = { carry_kg, speed, reach, battery_s }`:** the bay (one tile) of a small drone that fetches loose pieces into
  the containers on its ship or station, while that is parked: up to `carry_kg` at a time, `speed` tiles/s (default 3),
  from `reach` tiles round (default 20). It is self-contained and draws no power: it flies `battery_s` seconds (default
  240) on its own cells, which fill again on its bay. Give the bay an `on` setting to call it back and keep it in.
- **`helm = true`:** a flight console. A ship takes orders, autopilot or manual, only while one has power.
- **Delta-v:** the panel shows `exhaust_velocity x ln(mass / dry mass)` for the fuel aboard.
- **The designer:** all of these are in its "Ship parts and mass" section, with the fuel picked from the liquids (or electricity),
  the item's own mass, and its docking point.

## Docking

`dock = { tile = [x, y], face = "LR" }` makes an item a docking point: `tile` is a tile of its footprint (`[0, 0]` if
left out) and `face` the outside face of that tile a ship docks against. Both turn with the item (R).

- **How two meet:** a ship docks with one of its docking points against a dock on the station whose face is the
  opposite one (its collar facing UL docks on a jetty end facing LR). It lies square to the station, its docking point
  on the tile across the dock's face, so its grid is the station's moved by whole tiles. It is drawn beside the station
  in the deck and exterior views.
- **Getting there:** the nav panel's Dock order flies it to a point 25 m out from the dock, lines it up and closes in on
  its manoeuvring thrusters, then latches. Flying by hand, "Dock now" latches it when it is within 2 m, 0.5 m/s and 3
  degrees.
- **Docked:** it is held in place. Cargo and liquid can be sent either way through the dock: solids between the
  containers on each side's item network at its dock (the dock itself too, if it holds solids, like the jetty), at 20
  kg/s; liquid between each side's pipes at the dock, at 20 L/s (the same liquid on both sides). Undock pushes it off.
- **The examples:** the Docking jetty (Outside) docks at its far end, with an item port and a liquid port at its hull
  end. The Docking collar (Ship) is a ship's docking point, its ring on the face it docks with and its item and liquid
  ports on the opposite face. The starter ship has one on its nose.

## Regions and the region grid

The game takes place in regions: areas of space about 2 km across, each holding bodies. The station, its ships,
asteroids and derelicts are all bodies, made of tiles like the station. A new game has Home, the station's region, and
a few more charted on the sector map, made from the kinds of region below.

- **The nav map (N)** shows the region the screen is in: its bodies, and its edge.
- **What ticks:** a region ticks while the player, the station or a ship of yours is in it. The others are frozen.
- **The region grid:** bodies at rest sit on it at whole tiles: the station, asteroids, parked ships, and ships docked to
  the station. All are square to it but parked ships, which can be turned. The deck view draws them all together, so you see what is beside you. Click a tile of another
  body to go to it; the player walks across where the floors of two bodies touch.
- **Parking:** the nav panel's Park here brings a ship to rest where it is, facing the way it points, to the nearest of the
  eight headings. It is refused if the ship would overlap something. Leave the grid lets it go again. Landing on a planet
  is the same: the ship turns another way only if there is no flat ground near by that it fits on as it points. Docking
  still lines a ship up with the dock.
- **Asteroids:** lumps of rock: floors with `solid = true` (in `terrain.toml`: `rock`, `ironRock`, `iceRock`), each
  a block filling its tile, with no air, not part of any hull, with nothing built on it, and not walked on. Regions make
  them (below); the nav panel's "Add asteroid (test)" adds one of plain rock.
- **Derelicts:** someone else's wrecks, made from the layouts in `derelicts/` (blueprint files, as the Blueprints menu
  saves them, kept out of the menu), worn and holding salvage. Dock at one, or park beside it, and walk in.
- **Travel (the sector map, M):** the regions where they lie from each other, in megametres. A region nobody has been
  to yet shows as unexplored: its bodies are made when a ship first arrives. "New region (test)" charts another, of a
  kind picked by weight. Pick a ship and a region: Travel here flies
  it to its region's edge on that side, pays its fuel there, and it is in transit (in no region, its own systems still
  running, so you can stay aboard) until it arrives on the far region's edge, facing in. "Jump here (debug, free)" puts
  it there at once. These are placeholders until ships have their own drives:
  - 6 game seconds in transit for each megametre;
  - 0.4 kg of fuel for each tonne of ship and megametre (none for a ship whose main engines are all electric).
  It needs its flight console powered and a main engine, and it can't go while docked (a parked ship leaves the grid
  by itself).
- **Saving:** `<station>.world` lists the regions (`[[region]]`) and every body (`[[body]]`) with the folder its decks
  are saved in (ships in `ships/`, other bodies in `bodies/`), and a ship's travel if it is on its way. A region not
  made yet is saved with `generated = false`. A save from before regions loads as Home.

### Kinds of region: `[region.<key>]`

`regions.toml` holds them. A new game charts five regions (18-80 Mm from home, the nearest one with asteroids), each of
a kind picked by its weight, with a seed of its own: the same seed makes the same region. A region is made the first
time a ship arrives: its derelicts near its middle, its asteroids scattered round it.

| Field | Meaning |
|---|---|
| `name` | What the sector map calls the kind ("Asteroid field"). Default: the key |
| `weight` | How often a new game picks it, against the others' weights; 0 never. Default 1 |
| `radius_m` | How far the region reaches from its middle, 200-20000 m. Default 1000 |
| `names` | Names for regions of this kind; one not taken is picked, then "<name> 2", "<name> 3"... |
| `asteroids` | `{ count = [low, high], across = [low, high] }`: how many, and how many tiles across each one. A range can be one number |
| `rocks` | `{ rock = 70, ironRock = 22 }`: grounds (`[ground.<key>]`) and their shares. The largest share is each asteroid's body; the others lie in clusters through it, each about its share of the cells (more or less, asteroid to asteroid). Left out: plain `rock`. Each asteroid is a floating lump of terrain, rounded to rough, its underside hanging below its rim, now and then with a cave in it |

Each `[[region.<key>.derelict]]` is a derelict it may hold:

| Field | Meaning |
|---|---|
| `layout` | A blueprint file in `derelicts/`, without `.toml` (required) |
| `chance` | 0-1: whether the region has it. Default 1 |
| `count` | `[low, high]` of them when it does. Default 1 |
| `damage` | `[low, high]`, 0 as new to 1 broken: how worn it is, in patches. Floors break through, walls are breached and things are broken where it is worst, more of them the higher `high` is. Its docks stay whole, with a way in from them |
| `loot` | `{ iron = [300, 800] }`: kg of solid materials spread over its containers (not its docks, nothing mounted outside). Its tanks keep at most a quarter of what they held |

A kind of region can be a planet's **landing site** instead: `surface = {...}` makes one big terrain (see "Terrain and
grounds") in the middle of the region the first time a ship arrives, its flat ground level with the grid's deck 0.
Park here over it becomes **Land here**: the ship sets down on the nearest ground flat at one whole deck under all of it.
Walk out of the ship's door onto the ground, and back in the same way.

| `surface` field | Meaning |
|---|---|
| `size` | Tiles square, 32-512. Default 256 |
| `height` | Half steps the ground can reach, 8-60 (its decks: half as many). Default 24 |
| `hills` | 0 flat plains to 1 rugged hills. Default 0.5 |
| `plateaus` | 0-1: how much is raised into mesas with cliffs round them (two tiers). Default 0.35 |
| `caves` | Tunnels running into the cliffs. Default 3 |
| `top`, `top_depth` | The ground of its skin, and how many cells deep. Default regolith, 1 |
| `rock` | The ground under the skin. Default rock |
| `seams` | `{ ironRock = 0.12 }`: grounds in seams through the rock, and their shares |
| `water`, `shore` | The share of the site under water, 0-0.6 (lakes in its low ground, and one near where ships land), and the ground at the water's edge and under it. Nobody walks, lands, builds or levels on water. Newly made sites only. Default 0, and its `top` |
| `sea` | `"coast"`: the sea along one side of the site, with surf, a beach and stacks of rock. `"islands"`: all sea, with ships landing on an island in the middle. Either way without the lake or rivers. Only with `water`. Newly made sites only. Default `"none"` |
| `rivers` | 0-4 rivers winding across the site, the first through the lake near where ships land. Only with `water`. Newly made sites only. Default 0 |
| `flat_radius` | Tiles of flat ground round its middle, where a ship can always land. Default 20 (the starter ship is 34 tiles long) |

`haze = { all, low, colour }` gives it hazy air: `all` (0-0.9) is how much it hides everywhere, `low` how much more over
water and low ground, thinning upwards, and `colour` its `"#rrggbb"` in full light. It lies outdoors only, goes dark with
the sun, and is hidden while a view (power, heat...) is on. Left out: clear air.

`rain = { heavy, share }` gives it showers: `heavy` (0-1, default 0.7) is how hard it rains, `share` (0-1, default 1) about
how much of the time. Rain falls outdoors only, dulls the sun and wets the ground. It changes nothing but the look.

`sun = { strength, azimuth, elevation, day_minutes }` gives the region its sun (strength 0-3; azimuth: degrees clockwise
from up the screen, the way to the sun at noon; elevation: degrees over the horizon at noon). Without it, a region has
none. `day_minutes` (default 20; 0: it stays put) is its day in game minutes: the sun rises a quarter turn before its
noon way, peaks at noon, sets on the other side, warmer near the horizon, and is gone at night. Each region starts at
its own time of day, shown by its name in the corner; Shift+F9 changes the region's sun, its day and the time of day.

```toml
[region.dusty_moon]
name = "Dusty moon"
surface = { size = 256, height = 24, hills = 0.55, plateaus = 0.4, caves = 4, top = "regolith", rock = "rock", seams = { ironRock = 0.12 } }
sun = { strength = 1.0, azimuth = 235, elevation = 40 }
```

```toml
[region.asteroid_field]
name = "Asteroid field"
weight = 3
asteroids = { count = [8, 14], across = [6, 14] }
rocks = { rock = 70, ironRock = 22, iceRock = 8 }

[[region.asteroid_field.derelict]]
layout = "wrecked_freighter"
chance = 0.35
damage = [0.35, 0.85]
loot = { iron = [80, 300], iron_ore = [200, 900] }
```

A derelict's layout is built like anything else: build it on a deck, copy it with the Blueprints menu, and move the file
from `blueprints/` into `derelicts/`. Its docks must face the lower right (LR), as the docking jetty does unturned: a
docked ship lies square to what it docks at, and the starter ship's collar faces the upper left.

## Terrain and grounds: `[ground.<key>]`

Terrain is the ground of a body: an asteroid, a planet's surface. For now the only terrain is the test patch from the
nav panel's "Add terrain (test)": rolling hills, a cliff with a cave in it, seams of iron rock under a skin of regolith.

- **Heights** go in half steps: half a deck, 20 px on screen. Each tile corner has a height shared by the tiles meeting
  there, so slopes run on unbroken. A tile's top slopes up at most 3 half steps; where a corner is higher than that,
  the ground drops there as a cliff.
- **Cells:** each half step of each tile's column is a cell of one ground, or empty (a cave, or the air above).
- **Drawing:** the surface takes its colour from the ground under it. Rock shows only where the ground really drops
  (cliffs, the terrain's edges), in bands a half step high (the strata), each in its cell's face colour; a cave cut
  through shows dark. The deck view draws the ground's heights from the shown deck's floor, so going up a deck lowers
  it.
- **Light:** a region can have a sun (Shift+F9, "Sun (this region)": its strength, the way to it, its height,
  its colour), saved with the region. It lights what is out in the open on a body with terrain: the ground, and floors
  on it with no walls round them. On such a body floors and open ground share a room where no wall stands between
  them, so a lamp out on the ground lights the ground round it. "Add terrain (test)" turns its region's sun on.
- **Saving:** a body's terrain is saved beside its decks, in `terrain.dat` in its folder.

| Field | Meaning |
|---|---|
| `name` | Its name. Default: the key |
| `top` | `"#rrggbb"`: its surface |
| `face` | `"#rrggbb"`: its rock where the ground drops. Default: its top, darker |
| `kg` | One cell's mass (a tile across, half a deck deep), above 0. Default 10000 |
| `yields` | The solid material (`[material.<key>]`) cutting it gives. The levelling tool puts what it cuts in containers, and fills with it from them. Left out: the ground can't be levelled |
| `strewn` | 0-1: how many of its tiles have something lying or growing on them. Default 0.05. Only grounds with art |
| `woods` | 0-1: the things on its art are plants, and this share of it is woods. Default 0: they are stones |

A ground's art is `tiles/terrain/<key>.png` with its normals in `<key>_normal.png`; without them it keeps a plain grain.

```toml
[ground.ironRock]
name = "Iron rock"
top = "#946450"
face = "#8a5440"
kg = 16000
yields = "stonyiron_chunk"
```

## Lighting: lights, glow, steam and smoke

The deck view is lit:
- Lamps and machines light the room they are in, and walls keep their light in.
- The sides of things are lit from where the light is.
- The bright parts of the art glow.
- Steam and smoke rise.

**F9** turns the lighting off and on. **Shift+F9** opens its settings: ambient light (how dark the unlit parts are),
glow, normal maps, rooms, particles and emergency lights. While a view (power, heat, liquid, items) is on, the deck is
lit brighter, so you can read the view.

The simulation drives it:
- A lamp gives the light its power allows.
- A heater glows while its thermostat has it on.
- A generator's status light is green while it runs, and red and blinking when it is switched off or has tripped.
- The smelter's fire and smoke follow how fast it works.
- A lamp whose power has failed (its network has generators, but no power) pulses red.
- Sparks fly from cables running past their insulation's rating, and from a generator as it trips.

### `light`: the light an item gives

```toml
light = { colour = "#ffd69e", brightness = 1.2, reach = 12, height = 26, emergency = true, glow = 0.85 }
```

| Field | Default | What it does |
| --- | --- | --- |
| `colour` | `"#ffffff"` | The light's colour, `"#rrggbb"`. |
| `brightness` | `1` | 1 is a lamp's brightness. 0: its art glows, but it lights nothing round it. |
| `reach` | `6` | How far its light reaches, in m. A lamp reaches 12 m; a status light, 3. |
| `height` | `20` | Where the light is in its art, in px above the floor. The lamp's bulb is 26 px up; a heater's coils, 12. Lower lights catch the floor at a flatter angle. |
| `follows` | `"power"` for an electrical load, else `"always"` | What drives it:<br>- `"power"`: its share of its rated power.<br>- `"running"`: a generator. Its colour while it runs; red and blinking while it is stopped.<br>- `"working"`: a machine that makes things, by how fast it works.<br>- `"always"`: always on.<br>- `"blink"`: a beacon. |
| `flicker` | `0` | 0 to 1: firelight. The smelter has 0.3. |
| `emergency` | `false` | `true`: it pulses red while its power has failed (for lamps). |
| `glow` | `0.8` | Which pixels of its art glow, when it has no glow map: pixels at least this bright (0 to 1) that are coloured, or near white. 0: nothing glows. |

A light sits over the middle of the item's footprint. A docking point's light sits at its dock. Items without a
`light` don't glow.

### `emits`: steam or smoke

```toml
emits = { kind = "smoke", at = [64, 18], follows = "working" }
```

| Field | Default | What it does |
| --- | --- | --- |
| `kind` | (needed) | `"steam"` or `"smoke"`. |
| `at` | the top of its art | Where it comes from, in px from its art's top left, as the art is drawn unturned. A mirrored turn is mirrored for you. |
| `follows` | `"always"` | What drives it, as for `light` (for example, smoke only while a machine works). |
| `rate` | `1` | 1 is 12 puffs of steam a second, or 7 of smoke. |

The designer has all of these under **Light, glow, steam and smoke**.

### The art's maps: making the textures for the lighting

Every item's art can have three more pictures beside it. All are optional, the same size as the art, and lined up with
it pixel for pixel:

| File | What it says |
| --- | --- |
| `tiles/<art>_normal.png` | The normal map: the way each pixel's surface faces. This is what lights a side facing a lamp and leaves the far side dark. |
| `tiles/<art>_glow.png` | The glow map: what glows, painted in the colour it glows, and clear everywhere else. |
| `tiles/<art>_height.png` | The height map: how high each pixel's surface is above the floor, in screen pixels, as its red (0-255). It matters for art that isn't a box, such as sloping hull plates: a lamp lights what is near its own height. |

`tiles/templates/` has grey shapes to paint over (walls, corners, ramps, wings), each with its normal and height maps
(see its README.md).

For example, `tiles/heater.png` has `tiles/heater_normal.png` and `tiles/heater_glow.png`. Art with its own picture
for each turn (the pump, the docking collar) has maps for each of those files.

**Without them, the game makes both from the art:**
- **The normal map** comes from the art's outline. Every item is a box seen from the game's angle, so the game can
  work out which pixels are the top and which are the left and right sides. Flat art (floors, cables, a lamp's pool of
  light) is all top.
- **The glow** is the art's bright, coloured pixels (the `glow` field). Hand-made maps do better on anything that isn't
  a plain box: round tanks, sloped tops, pipes, bevels, panel lines.

#### The normal map's colours

Each pixel's colour is the direction its surface faces:

| Channel | Meaning |
| --- | --- |
| Red | Right. 0 faces left, 128 straight on, 255 right. |
| Green | Up the picture. 0 faces down, 128 straight on, 255 up. |
| Blue | Towards you. 128 is side-on, 255 straight at you. |

This is the usual "OpenGL" kind of normal map, with green up. If your tool makes "DirectX" maps, flip the green.

The game sees boxes from 30 degrees above, turned 45 degrees, so the faces of a box are these colours:

| Face | Colour (r, g, b) | Hex |
| --- | --- | --- |
| Top (the floor too) | 128, 238, 191 | `#80eebf` |
| Left side | 37, 82, 206 | `#2552ce` |
| Right side | 218, 82, 206 | `#da52ce` |
| The side facing you (a round tank's front) | 128, 64, 238 | `#8040ee` |
| Facing straight out of the screen | 128, 128, 255 | `#8080ff` |

- **A round tank or pipe standing up:** blend across its side from the left colour, through the facing-you colour, to
  the right colour. Its top is the top colour.
- **A slope:** between the colours of the faces it lies between. A roof sloping down to the right is between the top
  and the right side.
- **A bevel or raised edge:** a thin line of the colour of the way it leans.

Heights come from the art's outline either way, so the map only needs the colours.

#### Making one

1. Open the item in the designer. Under **Light, glow, steam and smoke**, press **Write a normal map**. This saves the game's own
   map beside the art (`tiles/<art>_normal.png`) as a start.
2. Open it in any paint program with layers: Aseprite, Krita, GIMP, Photoshop. It is easiest with the art on a layer
   under it, at half opacity. Paint over the made map using the colours above, with flat colour and no soft edges.
   Normal-map tools such as Laigter or SpriteIlluminator can help with curves; their output may need the green flipped.
3. Press **F5** in the game: it reads the maps again. Shift+F9 has **Read the maps again** too.

For a glow map, paint the glowing parts (a screen, a bulb, coils, a status lamp) in their glowing colour on a clear
picture the size of the art, and save it as `tiles/<art>_glow.png`. Its brightness follows the item's `light` (power,
working, blinking...). Give the item a `light` with `brightness = 0` if it should glow without lighting the room.

**Exceptions:**
- Items with `draw_arms` (cables, pipes, and the heat exchanger, whose art is cut to the arms it links) always use made
  maps.
- A map that isn't the size of its art is left out, with a note in the console.

## Damage and repairs

Anything placed can be damaged, from 0% (as new) to 100% (broken). A new game starts on a derelict station, damaged
throughout, so the first job is repairing it.

### What damage does

A damaged thing works worse:

| Thing | Damaged |
| --- | --- |
| Generator | Its rating falls with its condition: 60% damaged gives 40% of its VA. |
| Cable | Its resistance rises, up to 5 times at the worst. |
| Pump | Its head and flow fall with its condition. |
| Heat exchanger | Its exchange falls with its condition. |
| Radiator | Its area falls with its condition. |
| Pipe | Its flow falls with its condition. |
| Item tube | Its rate falls with its condition. |
| Machine that makes things | It works slower ("Damaged: working at 40%"). |
| Engine, thrusters, gyroscope | Their thrust or torque falls with their condition. |
| Wall | It lets more heat through, up to 10 times its own. |
| Floor | It leaks heat to space through its cracks. |
| Light | It stutters, dropping out now and then. |

A broken thing does nothing. It drops out of every network, as if it weren't there:
- a broken generator gives no power;
- a broken cable breaks the circuit;
- a broken machine says "Broken";
- a broken floor is a hole (no air, open to space);
- a broken wall is a breach.

Broken things still weigh what they did on a ship.

### Repairing

**The repair tool** (F, or the spanner button by the bulldozer):
- Click a tile, or drag over an area, to mark everything damaged there for repair. Hover a tile to see what is
  damaged on it and what mending it takes. Shift+drag calls repairs off.
- A tile's panel also shows each thing's damage, with a **Repair** button.
- Marked things mend over game time: 10 s from broken, if what they need is there. A bar on each shows how far it has
  got.
- As a thing mends it takes its share of what its item's `repair` lists, from storage anywhere on its station or ship.
  Short of something, it waits, with the bar amber and "needs Iron" under it, and goes on when the material is there.

```toml
repair = { iron = 4 }       # kg of solids a full repair takes; a part-damaged one takes its share
```

An item that lists nothing repairs free. A material that isn't a solid, or isn't a material at all, is left out with a
warning (the item still loads). As shipped, these list iron:

| Item | Iron for a full repair |
| --- | --- |
| Floor | 4 kg |
| Walls | 6 kg each |
| Frame | 3 kg |
| Cable | 1 kg |
| Light | 2 kg |
| Generators | 60 kg each |
| Heater | 10 kg |

The designer has this under **Repair**.

### How damage looks

No item needs damage art. A shader draws the damage over the item's own sprite, growing with it:
- grime, and patches of rust that keep the art's light and shade;
- scratches of bare metal along the iso lines;
- cracks, and dents (the lighting's normal maps bend with them, so they catch the light);
- scraps of metal lying on it;
- from half damaged, holes punched through with scorched rims. A floor's holes are dark pits; anything else's are see
  through.

It works on the art's own pixels, so it stays pixel art. Each thing's pattern is its own.

### The derelict start

A new game's station (`decks::derelictStation`) has:
- The room on the lowest deck: worn in patches, with holes in its floor and a breach in its front wall.
- A broken generator, with cables broken in two places, three damaged lamps and a damaged heater. With no power, the
  lamps glow red on their emergency light.
- A breached annex beside the room, open to it where the wall broke.
- A wrecked room on the deck above.
- A crate of 450 kg of salvaged iron, to begin with. Mending everything takes more than that.

Damage is saved with the station (`damage=0.6` in a thing's settings). Copies and blueprints place things new.

## Recipes: machines that make things

A machine with one or more `[[item.<key>.recipe]]` tables makes things. Each placed one runs one recipe, picked in
its tile panel (saved as its hidden setting `rc`).

```toml
[[item.smelter.recipe]]
name = "Smelt iron"
time = 8                         # seconds a cycle takes at full power
in = { iron_ore = 10 }           # what a cycle takes
out = { iron = 6, slag = 4 }     # what a cycle gives
heat = 2000                      # W it gives off while working (optional; negative cools)
```

| Field | Meaning | Default |
|---|---|---|
| `name` | Shown in the tile panel's recipe list | `Recipe 1`, ... |
| `time` | Seconds one cycle takes at full power, above 0 | required |
| `in` | Materials a cycle takes: kg of a solid or gas, L of a liquid | nothing |
| `out` | Materials a cycle gives, the same way | nothing |
| `heat` | W of heat it gives off while working, on top of its power's own heat | 0 |

A recipe needs `in`, `out` or both: a mining intake has only `out`.

**How it runs.**

- It holds up to two cycles of each input and each output, in its own buffers. A cycle starts once it has a whole
  cycle of every input and room for a whole cycle of every output.
- It works at the speed its power allows: at full power a cycle takes `time`; at half power, twice as long. It takes
  its inputs and gives its outputs when the cycle finishes.
- With nothing to do (waiting for an input, its output full, switched off, too hot) it switches its power off, so it
  costs nothing while it waits.
- `max_temperature = 60` on the item: it stops while the air on any of its tiles is hotter than this (C), and starts
  again 2 C below it.
- An `on` setting switches it off and on.

**Where things go in and out.**

- **Solids** through item ports (`carries = "items"`): an `in` port takes the solids its recipe uses, an `out` port
  gives what it has made, and a `both` port does both. The item tubes treat it like a container (see `items` above).
- **Liquids and gases** through liquid ports, straight from and to the tanks on that pipe network (up to 2 L/s of a
  liquid or 1 kg/s of a gas a port). A gas goes to and from the nearest gas tanks, never backwards through a pump. It
  takes only from a full network of the liquid it needs, and gives only to a network holding that liquid or none yet.
- The loader checks it has the ports it needs: a recipe that gives a liquid needs a liquid port with `flow = "out"`
  or `"both"`, and so on.
- A machine that makes things can't also be storage, a tank or a pump.

**Saving.** What is in its buffers is saved with it: `@iron_ore=10` for an input, `@>iron=6` for an output. How far
through its cycle it is isn't saved; a loaded machine starts its cycle again.

**The tile panel** shows its recipe (with a list to change it), what it is doing, how far through its cycle it is,
and its buffers. Changing the recipe sends inputs the new one doesn't use back out through its output port. For
testing, it can fill its inputs and empty its outputs. The logistics view (I) labels every machine with what it is
doing.

See `industry.toml` for a mining intake, a smelter and a recycler.

## Aliases: `[aliases]`

An old key, from saves made before an item changed, and what it loads as now: an item, with settings if needed.

```toml
[aliases]
pumpLR = "pump{r=2}"   # the old pump for each direction is now one pump, turned
```

## Families

**`[turns.<name>]`**: items that are one menu entry, which R turns through (walls: each edge is its own item). Give 4
keys, clockwise from the upper left: UL, UR, LR, LL. The first is the one shown in the menu (give it a `tab`, and leave the others
without one).

```toml
[turns.Wall]
items = ["wallUL", "wallUR", "wallLR", "wallLL"]
```

**`[kinds.<name>]`**: items that are one menu entry, whose kind the player picks in the build menu and can change on a
placed one from its tile panel (the riser: cable, pipe or air duct).

```toml
[kinds.Riser]
items = ["riser", "riserPipe", "riserDuct"]
labels = ["Cable", "Pipe", "Air duct"]
```

## The menu: `[menu]`

```toml
[menu]
tabs = ["Floors", "Walls", "Cables"]   # tabs in this order; any others follow in the order met
```

## Materials: `[material.<key>]`

| Field | Meaning | Default |
|---|---|---|
| `name` | Shown in panels | the key |
| `phase` | `"solid"`, `"liquid"` or `"gas"` | required |
| `colour` | `"#rrggbb"`, used in the views | white |
| `icon` | A picture for it in the panels, e.g. `"tiles/parts/chips.png"`. Any size, on a clear background; the empty edges are cut off | a square of its `colour` |
| `density` | kg/m3 (solids: as they pack, gaps included; gases: at 100 kPa and 20 C) | required |
| `heat_capacity` | J/(kg K) | required |

Liquids are what pipes and tanks hold. Their heat per litre (`heat_capacity` x `density` / 1000: water 4180
J/K, the coolant 3531 J/K) sets how much heat each litre carries away from an exchanger. Their `colour` tints
the pipes in the liquid view. A liquid can be added with no code: give it a `[material]` table, and a tank with
`liquid = "<its key>"` to start it off. Solids are what containers hold (`storage`). Their `density`, as they pack
with the gaps, sets how many litres each kg takes up.

Parts that are made to be used by other machines, such as electronic components, are solid materials too. They are kept in
containers, moved by tubes, carried by hand and named in recipes, repairs and the tech tree like any other, in kg, and
can't be placed. Give them an `icon`:

```toml
[material.electronics]
name = "Electronic components"
phase = "solid"
colour = "#3f9a5f"
icon = "tiles/parts/electronics.png"
density = 900
heat_capacity = 800
```

---

## An example: a bigger heater

Put this in a new file, e.g. `content/mine.toml`, and press F5 in the game:

```toml
[item.bigHeater]
name = "Big heater"
tab = "Heating"
art = "tiles/heater.png"
electrical.load = { watts = 5000 }
thermal = { mass = 3000 }
settings = [
    { key = "on", label = "Running", toggle = true, default = true },
    { key = "t", label = "Thermostat", default = 18, min = 5, max = 40, step = 1, unit = "°C" },
]
```
