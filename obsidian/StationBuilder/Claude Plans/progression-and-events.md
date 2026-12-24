# Tech tree and events in the game

24 Dec 2026. Agreed by Mike: techs are earned with materials and time at a powered research console, some locked until the
player finds something; events have a trigger and actions, and missions are chains of them; materials not learnt yet show as
unknown, with iron ore known from the start; the starting station has a broken research console to repair as a first goal; and
ships get a scanner that shows what an asteroid is made of. The details are proposals, to change as each step is tried.

## Files

- `StationBuilder/progression/techtree.toml` and `events.toml`, written by the designer (`tools/techtree/`, format in its README).
- Read at the start and by F5. Problems are listed in the content panel (F6), as for the content files.
- With no `techtree.toml`, everything is unlocked, as now.
- New games' regions leave out kinds a tech unlocks.

## What a locked thing does

- **Buildables and ship parts:** left out of the build menu. A blueprint with locked parts can't be pasted, and says which.
  Anything already standing keeps working and can be repaired, so a derelict can hold things you can't build yet.
- **Recipes:** left out of the machine's list, and a machine set to one doesn't run it.
- **Materials:** one you don't know shows as "Unknown ore", "Unknown material" (something made, not dug) or "Unknown liquid".
  It can still be mined, carried and stored. Iron ore is known from the start by putting it in a tech marked "Known from the
  start", as the designer's sample does.
- **Places:** learning the tech puts one place of that kind on the sector map.
- **Abilities:** a name the code can ask about. Each needs its own code (a scanner, for example) when we get to it.
- Anything no tech unlocks is there from the start.

## The asteroid scanner

- **A ship part:** a new content field, `scanner = { reach, seconds }`, on an item with an `electrical.load`.
- **Scanning:** with the ship parked beside an asteroid or flying near it, pick the asteroid and scan it. It takes a few
  seconds of power.
- **What it gives:** the asteroid's details list what it is made of and in what shares, and each of those materials is learnt,
  by name, from then on. They also count as found, so techs waiting for them open up.
- The scanner can itself be unlocked by a tech, like any other part.

## Research

- **The console:** a new content field, `research = true`, on any item with an `electrical.load`.
- **Learning:** pick a tech at the console. It runs for its `minutes` of game time, slower on low power, stopped with none.
- **Materials:** taken bit by bit from containers on the same station or ship, as repairs do. Short of something, it waits and says what for.
- **One tech at a time.** More consoles don't make it faster. Changing tech keeps the progress made.
- **Found:** a material counts as found the first time some of it is in your hands, or in a container on your station or a ship of yours.

## Events

```toml
[event.relay_signal]
name = "A signal from the old relay"
when = { tech = "long_range" }
do = [
    { message = "A faint signal repeats on an old channel." },
    { chart = "derelict_station" },
    { objective = "Go and look at the relay", until = { arrive = "derelict_station" } },
    { start = "relay_found", after = 2 },
]
```

- **Triggers (`when`):** `tech` learnt, `found` a material, `arrive` at a kind of place, `built` an item (with a `count`),
  `minutes` of game time, or none, if only a tech or another event starts it.
- **`needs`:** other events that must have happened first.
- **Actions (`do`):** `message`, `objective` (done when its `until` happens), `chart` a place, `unlock` a tech, `start` another
  event, `after` some minutes if given.
- **Each event happens once.**
- **A mission** is a chain: an objective's end is the next event's trigger.
- The parts of the game that see things happen (building, arriving, storing) report them to one event manager, which checks
  the triggers. New triggers and actions can be added later without changing the files already written.

## Saving

A `[progress]` table in the station's `.world` file: techs known, the one being learnt and how far it is, materials found,
events that have happened or are waiting, and open objectives. A save from before this has everything unlocked.

## On screen

- **Tech tree:** a full panel in the terminal look, laid out as in the designer, with a button and a key. You can look at it
  anywhere, but choosing what to learn needs a console.
- **Messages:** a short notice, kept in a log.
- **Objectives:** a short list under the object list.
- **Testing:** a debug switch that unlocks everything, and one that learns a tech at once.

## Steps, stopping after each for testing

1. Load the tree, lock what it unlocks, save progress, and the debug switches. Built 24 Dec 2026, waiting for Mike's test
   in the game: `progression.h/.cpp`, `progression_test`.
2. The asteroid scanner, and keeping track of what has been found.
3. The tech tree panel.
4. The research console, with its costs and time, broken on the starting station.
5. The event manager, with messages, objectives and the first triggers and actions.
6. Triggers and actions in the designer, in place of the note an event has now.
