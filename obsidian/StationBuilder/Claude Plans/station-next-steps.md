# Next steps: per-item settings, cables between levels, thermal

Follows the electrical plan (proud-toasting-cookie.md, goals 1-6, all done 2026-11-14).
Order: A (settings) -> B (risers) -> C (thermal). C reuses A (thermostats later) and B (vertical links for decks).
Work one step at a time; stop after each for the user to try it.

## Decisions (agreed 2026-11-14)
- Generator settings: **on/off switch** and **output voltage** only. Frequency stays a separate item
  (Generator 50 Hz / Generator 60 Hz); rating stays fixed per item (5 kVA).
- Risers: a **riser on both levels** links the same tile on adjacent levels; nothing joins otherwise.
- Thermal pace: **game-tuned** (a heater warms a small room noticeably within minutes at 1x).
- Thermal rooms: **floors + walls**. Floored tiles hold air; walls on a shared edge slow heat; open edges to
  space lose heat fast, walled ones slowly.

## A. Per-item settings  (DONE 2026-11-14: A1 settings data + save, A2 tilePanel, A3 electrical)
Notes from doing it: generators at different voltages circulate current through their small internal impedance
(2 V apart -> 4.5 A; 10 V apart -> ~105% of rating with no load, so they trip). Real behaviour; may want
droop / voltage sharing later if it feels too touchy.
- A1 Settings data: catalogue rows declare settings (name, kind toggle/number, range, default). tileObject holds
  values. Saved inline after the key in the tile string, e.g. `generator{on=0;v=240}`; old saves load unchanged.
  Generator: on (default on), voltage 210-250 V (default 230).
- A2 Selection panel: left click a tile (not in build/delete mode) selects it (outline) and opens a panel: the
  tile's devices, live readings, controls, Reset for tripped generators (replaces click-to-reset). Esc closes.
- A3 Electrical: off = disconnected; EMF from the voltage setting (unequal voltages -> current between generators).
  A setting change marks the level changed and the network compares settings, so it rebuilds at once.
  Off generators drawn dark.
- Tests: save/load round trip with settings, old saves, off -> dead network, voltage difference -> circulating current.

## B. Cables between levels  (DONE 2026-11-14, all four steps in one go)
- B1 "Cable riser" catalogue item (conductor + vertical flag) and art.
- B2 tileNetwork vertical links: networkMedium gets a vertical rule; a node links to the same tile one level up/down
  when both have a vertical conductor. Generic, so thermal decks reuse it.
- B3 Electrical: a vertical branch's impedance comes from the risers only (per-branch impedance in acCircuit).
- B4 Views: up/down marker on riser tiles (power + debug views), inspector "to level 2 above: 5.2 A".
- Tests: network across levels, removing a riser splits it, deleting/reloading levels rebuilds.

## C. Thermal  (C1-C4 DONE 2026-11-14; comfort indicator deliberately left out)
C4 as built: heater settings Running + Thermostat (5-40 C, default 21, +-0.5 C band, senses its own tile); generators
75% efficient (waste heat = output/3 on their tile) and derate above 40 C tile temperature (-1.4%/C, floor 30%);
cable temperature per wired tile = tile + 45 C x (I/rating)^2 with a 20 s lag, amber > 70 C, red map warning > 90 C,
no burn-out (offered to the user). Constants in electricalNetwork.h namespace thermalEffects.
Tuning as built (thermalNetwork.h): open edge 200 W/K (air mixing), wall 0.5 W/K, open to space 20 W/K, deck 4 W/K,
floor 5 kJ/K, generator +20, heater +1; "outside" -60 C (not -270: deep space made walls pointless, a walled room lost
most of a 2 kW heater). Walled 3x3 room + 2 kW heater: 20 -> 33 C in 10 min. Temperatures not saved yet (reload = 20 C).
Each level is a sealed deck (no loss through top/bottom). Debug-build cost per edit on 2x40x40 floors ~35-50 ms.
- C1 Model + catalogue data: floored tile = air node with heat capacity (game-tuned); neighbour conductance open vs
  walled (check which wall slot faces which neighbour: 0 UL, 1 UR, 2 LL, 3 LR vs x-1, y-1, y+1, x+1); loss to space at
  open/walled edges to non-floored tiles or the map edge; decks link vertically; heat in = electricalNetwork::nodeHeatWatts.
- C2 thermalNetwork simulationSystem: tileNetwork with a thermal medium + per-edge conductance; implicit Euler
  (C/dt + G) T = C/dt T_old + Q with nodalSolver<double>, factorised per layout, re-solved each tick; temperatures
  kept across rebuilds; start 20 C.
- C3 Thermal view (T key + thermometer button): blue-green-red tint, inspector (C, heat across each side, sources),
  legend (min/max/avg).
- C4 Effects, choose later: heater thermostats (A setting), hot generators derate, overloaded cables heat tiles, comfort.

## D. Liquids / cooling  (DONE 2026-11-15, in one run, design chosen by me and reported to the user)
Model: one water-like coolant (4180 J/K per L). Pipes always full once primed: pipe 10 L, pump 10 L, exchanger 20 L;
tanks 1000 L placed full; a network whose tanks can't fill it is "not enough liquid" and doesn't flow. Hydraulics in
kPa and L/s on the shared nodal solver: pipes 0.5 (L/s)/kPa per tile, pumps (4 items by side, like walls) are a
straight curve 150 kPa / 2 L/s with Running + Speed settings and need 250 W of electricity; tanks push by fill
(30 kPa full) and stop giving when empty / taking when full. Liquid temperature carried with the flow (upwind,
implicit, unsymmetric matrix via nodalSolver::addEntry); heat exchanger 300 W/K air<->liquid feeds the thermal sim
through tileHeatSource (thermal now takes several heat sources). Tick order electrical -> fluid -> thermal.
Liquid view (L key / droplet button). Not done: pipes between levels, freezing/boiling, components cooled directly
by the liquid, saving tank contents / liquid temperatures.
