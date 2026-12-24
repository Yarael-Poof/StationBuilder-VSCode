# StationBuilder

An isometric space-station builder in C++, using SFML and Dear ImGui. You lay out decks, rooms and machines tile by
tile, and the station runs: power flows through the cables, rooms warm and cool, coolant carries heat out to
radiators, and machines turn ore into metal. Then you take a ship out: to asteroids to mine, to derelicts, and down to
the surface of planets.

The end goal is a space trading and empire game. The player will run several space stations, outposts and planetary
bases, plus a fleet of spacecraft, and build all of them in the same tile editor.

![The starter ship, a bulk hauler, landed on a dusty moon](docs/screenshots/landed-moon.jpg)

> Early development. Everything shown here is in the game now, and all of it may change.

**Contents:** [Your first station](#your-first-station) · [Building](#building) ·
[Simulations](#simulations) · [Ships](#ships) · [Mining](#mining) · [Planets](#planets) ·
[Tech tree](#tech-tree) · [Making your own content](#making-your-own-content) · [Controls](#controls) ·
[Compiling the game](#compiling-the-game) · [Roadmap](#roadmap)

## Your first station

![A new game: a dark, damaged room lit by red emergency lights](docs/screenshots/derelict.jpg)

A new game starts on a derelict: rust, holes in the floor, breached walls, a broken generator and red emergency lights.
You are the small cylinder with the torch.

- **Repair it.** Damaged things work worse and broken ones stop. Mark them with the repair tool (F) and they mend over
  time, using materials from storage.
- **Carry things.** You have 32 slots and 5 hand slots, 10 kg each. Stand next to a crate to take things out or put them in.
- **Light and power go together.** Lamps light their rooms while they have power. When it fails, they turn red.

With the power back on and some machines in, it can look like this:

![A working station: lit rooms, a glowing smelter, heaters, and steam from the heat exchangers](docs/screenshots/station.jpg)

## Building

![Build mode: the Industry tab open, and a crusher about to be placed with its ports marked](docs/screenshots/building.jpg)

- Place floors, walls, cables, pipes, item tubes and machines tile by tile. Cables, pipes and tubes join their neighbours
  on their own, or can be given a fixed shape.
- Machines can cover several tiles and turn with R. The preview marks their ports (power, liquid or gas,
  items) and which way each one goes.
- Run cables, pipes and tubes under the floor (U) to keep them out of the way.
- Stack decks of any shape. Risers carry cables, pipes, air and item tubes between them.
- Copy and paste any part of a station, or save it as a blueprint: a small TOML file you can share.

| Blueprints (B) | From outside (O) |
| --- | --- |
| ![The Blueprints menu with its four examples](docs/screenshots/blueprints.jpg) | ![The same station from outside, with its roofs on, solar arrays and a docking jetty](docs/screenshots/exterior.jpg) |

## Simulations

Everything runs on one clock, ten ticks a second, and each simulation has its own view. These are all the same station.

### Power (P)

![The power view: tiles coloured by voltage, and one tile's voltage and currents](docs/screenshots/power.jpg)

- An AC network solved every tick, with voltage drop, reactive power and power factor.
- An overloaded generator sags, then trips. Generators at different frequencies on one network fault it. Overloaded
  cables heat up.

### Heat (T)

![The heat view: the smelter warms its hall, while floors open to space go cold](docs/screenshots/heat.jpg)

- Every floored tile holds air that warms and cools. Walls insulate, and an open edge loses heat to space.
- Heaters have thermostats. Generators give off waste heat, and give less power when they are hot.

### Liquids and gases (L)

![The liquid view: a pump drives coolant round two heat exchangers and out to a radiator](docs/screenshots/liquid.jpg)

- Pipes, pumps and tanks with real pressures and flows. The liquid carries its heat along with it.
- Heat exchangers take heat out of a room, and radiators on the hull shed it to space.

![Hydrogen being pumped from one gas tank into another, with the filling tank's pressure in the panel](docs/screenshots/gas.jpg)

- Gases run in the same pipes, but keep to tanks of their own, and a network holds one liquid or one gas. A gas spreads
  from high pressure to low, and its pressure rises as it warms.
- A compressor packs gas into a tank, up to 5,000 kPa. Above, it is filling the marked tank with hydrogen.
- Hydrogen and oxygen are in the game now. Engines can burn a gas and machines can use or make one, but none of the
  game's own do yet: they are there for you to add.

### Items and machines (I)

![The logistics view: what each machine is doing, and the smelter's recipe and progress](docs/screenshots/industry.jpg)

- Item tubes carry materials between machines and containers. A crate can be set to take only one material.
- The view shows what each machine is doing and where an output is blocked. Above, the crusher and separator are waiting
  because the smelter is the slowest step.

**Example: rock to metal.** This is the line at the top of the picture, with the recipes in the game now:

| Step | Machine | In | Out | Time |
| --- | --- | --- | --- | --- |
| 1 | Crusher | 4 kg stony-iron chunks | 4 kg crushed stony-iron | 6 s |
| 2 | Magnetic separator | 4 kg crushed stony-iron | 10 kg FeNi powder, 1 kg olivine powder | 10 s |
| 3 | Smelter | 10 kg FeNi powder | 1 kg FeNi ingot | 20 s |

The smelter needs 10 kW, more than one ordinary cable can carry. Here a large generator is joined straight to it.

## Ships

![The hauler flying past the station and an asteroid](docs/screenshots/flight.jpg)

Ships are built from the same tiles as stations, with hull plating, engines, thrusters, gyroscopes and a flight console,
and they run the same simulations. The starter ship is a bulk hauler, 30 tiles long.

- **Fly by hand:** stand by the flight console and press E. Flight is Newtonian, with real mass, thrust and fuel.
- **Or give orders:** on the nav map (N), right click where the ship should go and the autopilot flies it there.
- **Park** facing any of eight headings, or **dock** at a station's jetty to move cargo, liquids and gases across.
- **Travel** to other regions from the sector map (M): asteroid fields, ice fields, old relays and planets. It takes
  time and fuel.

| Nav map (N) | Sector map (M) |
| --- | --- |
| ![The nav map: a ship's course past the station](docs/screenshots/nav-map.jpg) | ![The sector map: the regions round home, and what a trip takes](docs/screenshots/sector-map.jpg) |

## Mining

![A small ship cutting an asteroid with its laser](docs/screenshots/mining.jpg)

Park beside an asteroid with a sub-surface laser and a container. The laser cuts pieces of rock loose, and a limpet, a
small drone with its own bay, flies out to fetch them. The hole it leaves is real: asteroids and planets are made of
layers of ground, with seams of ore, cliffs and caves.

## Planets

![The hauler in orbit over a coastal world](docs/screenshots/orbit.jpg)

A ship arrives in orbit. Order it to land and it goes down through the clouds and sets itself down on flat ground.

![Three moments between orbit and the ground: over the planet, in the clouds, and low over the woods](docs/screenshots/descent.jpg)

- Six kinds of world: dusty moons, ice moons, and temperate worlds with woods, coasts, islands or wetlands.
- Each landing site is 256 x 256 tiles (about 512 m across) with hills, caves, day and night. Temperate worlds have
  water and haze, and the wetlands have rain.
- Walk out of the ship and explore. Level the ground (G) to build on it; the rock you cut goes into storage.

![The hauler landed among the trees on an island](docs/screenshots/landed-isles.jpg)

## Tech tree

![The designer's tech tree side, showing its sample tree](docs/screenshots/tech-tree.jpg)

Techs unlock things to build, ship parts, recipes, materials and kinds of region. In a new game, whatever a tech unlocks is
locked until it is learnt, and materials you haven't learnt about show as unknown.

This is the first step, so there are limits:

- The game doesn't come with a tree yet, so everything is unlocked. Draw one in the
  [designer](tools/techtree/README.md), which starts with the sample above, and save it.
- There is no way to earn a tech yet. Debug mode (the bug button) has a switch for each one.

## Making your own content

![The designer: the smelter's definition, its art and ports, and the TOML it writes](docs/screenshots/editor.jpg)

Every item, material, recipe, ground and kind of region is a few lines of TOML in
[StationBuilder/content/](StationBuilder/content/). The smelter's recipe, for example:

```toml
[[item.smelter.recipe]]
name = "Smelt FeNi"
time = 20                          # seconds a cycle
in = { ironnickel_powder = 10 }    # kg
out = { ironnickel_ingot = 1 }
heat = 400                         # watts given off while it works
```

- Change a file and press F5: the running game reads it again. F6 lists what loaded and any problems.
- The [designer](tools/techtree/README.md) is a page you open in a browser. It writes the files for you, and the tech tree
  too. Save there, then press F5.
- The [content README](StationBuilder/content/README.md) describes every field.

## Controls

F4 shows these in the game. A controller works too: the game finds an Xbox One pad or a Steam Deck by itself and shows
its buttons in place of the keys.

| Keys | What they do |
| --- | --- |
| **Moving about** | |
| W A S D | Walk; the camera follows |
| Right drag, mouse wheel | Move and zoom the view |
| Page Up, Page Down | A deck up or down |
| Left click | Select a tile, or use the current tool |
| 1 to 5, Tab, H | Hand slot, inventory, torch |
| Esc | Step back out of a tool, panel or map |
| **Building** | |
| R, Shift+R | Turn what you are placing; change a cable's, pipe's or tube's shape |
| Delete | Bulldozer |
| F, G | Repair tool; levelling tool, on a planet (hold Shift to call either off) |
| C, Ctrl+C, Ctrl+V, B | Select tiles, copy, paste, blueprints |
| Shift+D | Decks panel |
| **Views** | |
| P, T, L, I | Power, heat, liquids, items |
| O, U, Insert | Outside; under the floor; the ground whole or cut away |
| N, M | Nav map, sector map |
| **Flying** (E by a flight console, Esc to let go) | |
| W S, A D, Q E | Thrust and back, turn, slide |
| **The game** | |
| Space, F1, F2, F3 | Pause; 1x, 2x, 4x speed |
| F4 | The guide |
| F5, F6 | Reload the content files and the tech tree, list them |
| F8, Shift+F8 | Screen effects; orange or amber |
| F9, Shift+F9 | Lighting; its settings |
| Ctrl +, Ctrl - | Panel size |

Build mode, save and load are buttons on the left of the screen.

## Compiling the game

**Windows** (MSVC from Visual Studio 2022 or its Build Tools, CMake 3.21 or newer, and Ninja):

1. Install SFML 2.6 to `%USERPROFILE%\source\SFML`. Build Boost 1.87 (serialization and filesystem) staged at
   `%USERPROFILE%\source\boost_1_87_0\stage`. To use other locations, change `CMAKE_PREFIX_PATH` in
   [CMakePresets.json](CMakePresets.json).
2. From a Visual Studio x64 command prompt, run `cmake --preset debug`, then `cmake --build build/debug`. CMake
   downloads Dear ImGui, ImGui-SFML, Eigen and toml++ itself. The `release` preset makes a faster build.
3. Run the game from the `StationBuilder/` folder, which holds its art, content and fonts. The VS Code launch
   configuration does this.

**Linux** (Ubuntu or Debian): used for development and tests.

```sh
bash scripts/cloud-setup.sh      # installs the compiler, SFML and Boost
cmake --preset linux-debug && cmake --build --preset linux-debug
cd StationBuilder && ../build/linux-debug/StationBuilder
```

The screenshots here were taken in the running game, on test stations and ships made to show each part.

## Roadmap

**Implemented**

- The isometric tile engine, building, saving and loading
- Electrical, heat and liquid simulations, sharing one tick and one network solver
- Content defined in files, with recipes, item logistics and an in-game editor
- Blueprints, copy and paste
- Placeholder machines, with a lot of their recipes not related to a off-planet base. Lore writing to help steer what these machines are their technologies
- Decks of any shape, the exterior view, and equipment mounted on the hull

**Next**
- Background universe, lore and justification
- Designable ships that require systems, power, cooling.
- An electro-magnetic emissions simulation that punishes players for lazy and inefficient designs. 
- FTL and sub-light travel mechanics that require dedicated ship's system.
- Multiple tiers of FTL travel that balance between speed, fuel usage and emissions. 
  "Silent slip is loud traversal"
  "Silent traversal is a shallow noisy slip"
  Slip depth: skim, shallow, middle, deep. The deeper the slip the lower the travel emissions, but more power consumption. Deeper slips require heavier traversals which produce the most emissions. Large fast ships travel silently but announce their arrival/departure. Skimmers have <1c capability but faster than sublight
- Planetary simulation with land and orbital based resource extraction
- Saving the simulation's state: temperatures, tank contents and generator trips
- More electrical parts to support the (breakers, batteries, transformers, power electronics)
- Liquids that freeze and boil, and machines cooled directly by liquid
- Building from the exterior view, and growing the station's grid
- Art for the world, to match the GUI

**Further out:** the trading and empire game itself, with several stations, outposts, planetary bases and a fleet.

## Credits

- [VT323](StationBuilder/fonts/VT323-OFL.txt) font by Peter Hull, under the SIL Open Font License 1.1.
- Built with [SFML](https://www.sfml-dev.org/), [Dear ImGui](https://github.com/ocornut/imgui),
  [ImGui-SFML](https://github.com/SFML/imgui-sfml), [Eigen](https://eigen.tuxfamily.org/),
  [toml++](https://marzer.github.io/tomlplusplus/) and [Boost](https://www.boost.org/).
