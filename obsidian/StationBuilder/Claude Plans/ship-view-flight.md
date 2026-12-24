# Flying in the ship view, in eight headings

Status: agreed in part (2026-12-22): the deck turns with the ship. Questions 2 and 3 go by the recommendation unless Mike
says otherwise. Step 1 is built (shipView.h/.cpp, shipview_test, shipview_render), tried and liked; its trails were then made
shorter and slower. Step 2 is built (turning.h/.cpp, below), tried and liked; both are on
master. Step 3 is built and on master too. Step 4 is built and on master too. Step 5 is built and on master too.

## What was asked (Mike, 2026-12-22)
- Player ships turn in 45 degree steps in the game. The Black Works art is made in eight headings from now on.
- The nav screen is only for choosing routes. Then the player goes back to the ship and sees it moving through space.
- Moving star trails show the movement for now. Painted backdrops come later.

## How it is today
- The flight sums already use a smooth heading, position and speed. None of that needs to change.
- A flying ship is only seen moving on the nav map. In the deck and outside (O) views it is always drawn unturned and
  alone: other bodies are drawn with it only when it is parked, landed or docked.
- Docking, parking and landing always finish at heading 0, on whole tiles.
- Manual flying only works while the nav map is open. W, A, S and D walk the player in the other views.

## The design

### The ship in flight
- The ship turns on screen, inside and outside, to the nearest of eight headings (Mike, 2026-12-22: every item gets eight
  facings, so the deck view always matches what the ship is doing). It changes a few degrees past half way, so it doesn't
  flicker between two.
- Picking a route on the nav map closes it and shows the ship from outside. O goes inside.
- A small flight strip in the ship view: order, speed, distance left, Stop.

### Star trails
- Three layers of stars, the nearer ones moving faster. A trail points along the ship's real movement, not its nose, so
  drifting and braking look right. Its length follows the speed; at rest the stars are points.
- They follow the game's clock: still when paused, faster at 2x and 4x.
- Between regions: long streaks (a placeholder, like the travel itself, until slip-depth FTL).
- Not drawn on planet surfaces.
- They are drawn behind everything and unlit. A backdrop picture can later go behind them, chosen by the kind of region.

### Drawing the ship turned
- Even headings use the 64 x 32 diamond grid with the tiles' places turned. Odd headings use the art thread's grid of
  upright rectangles: 45.25 px across, 22.63 px down, a deck still 40 px.
- One "placement" (heading -> tile to screen, screen to tile, a tile's outline, drawing order) used by everything below.
- The simulations, saves and tile coordinates never turn. Only what is drawn and what the mouse means do.

### What has to turn with the deck
- **Drawing order:** rows by depth on the screen, not by grid row; which walls are at the back and which in front changes
  with the heading. Back walls, then what stands on the tile, then side and front walls.
- **Picking:** the tile under the mouse, on the deck and in the whole stack.
- **Tools:** the build ghost, bulldozer, repair and copy drags, blueprint ghosts, deck areas. R still turns a piece clockwise on
  screen. A wall goes on the edge it is shown on.
- **Overlays:** power, heat, liquid, items, port markers, the picked tile and the guides draw diamonds now. They take the tile's outline
  from the placement instead.
- **Walking:** W, A, S and D stay screen directions; the player, its torch and its front walls follow the placement.
- **Lighting:** lamp, vent and spark places, and the room each sprite is seen in (front walls change). Normal maps are already in
  screen directions.
- **Camera:** when the ship steps to a new heading, the view stays on the player (or the ship's middle).
- Roofs, mining beams and limpets.

### Art (agreed with the art thread)
- Files `<name>_<t>.png`, t 0 to 7, eighths of a turn clockwise on screen, with `_normal`, `_height` and `_glow` maps.
- `art` may list 8 pictures as well as 1 or 4, starting with the item's own unturned view. With r quarter turns on a ship at
  heading h, entry (2r + h) % 8 shows. Each wall item's list starts at its own edge.
- Odd pictures: the footprint's middle on the middle column, 17.5 px above the bottom for 1 x 1, plus ceil((depth - 1) x 11.31).
- Cables, pipes and tubes: a four-way cross at t 0 and 1; the game cuts the arms.

### Older art, until it is redrawn
- Walls, doors and four-picture machines already have pictures for the four even headings.
- On the diagonals, flat pieces (floors, roofs, wall faces, frames) may be slanted to fit by the game. To be tried.
- Boxy things show their nearest picture. They look slightly wrong on the diagonals, but nothing goes missing.

### Meeting things on the normal grid
- Docking, parking and landing still end square at heading 0, as now. The ship is seen turning square as it closes in, so
  a diagonal ship never joins the normal grid. (Question 2.)
- The station, asteroids and other ships in the region are drawn where they really are around a flying ship.
- There are no collisions yet, so a flying ship is drawn over anything it crosses.

## Steps, each stopping for testing
1. Star trails, the flight strip, and the nav map handing over to the ship view. The ship isn't turned yet.
2. The ship turning, looked at only: drawing order, eight-picture lists, older art, lighting, roofs, the camera.
   Built 2026-12-22, with all the items switched to the eight-heading Black Works art. As built:
   - Only a ship under way turns. Walking, clicking tiles and the picked tile's outline already work turned. A tool or a view
     (power, heat, liquid, items) puts the deck square while it is on.
   - The stars keep their way while the ship turns, then settle to pass straight back along its nose.
   - Front walls are now drawn over what stands on their tile, at every heading (things used to show through the hull).
   - The blank "Empty" grid isn't drawn under way.
3. Working on a turned deck: picking, building and the other tools, overlays, walking. (Added by turning the deck too. Until
   it is in, picking a tool shows the deck unturned.)
   Built 2026-12-22. As built:
   - Nothing puts the deck square any more: every tool and view works at all eight headings (this replaces step 2's rule).
   - The deck doesn't turn in the middle of a drag (copy, repair, deck areas). It catches up when the mouse is let go.
   - A ghost is made as the placed thing is, so it shows just what a click places (isometricLevel::ghostOf).
   - The panels name sides as they lie on the screen ("upper", "right") on a turned deck.
   - The blank grid shows while building, placing a blueprint or changing the deck's area, and is hidden otherwise under way.
4. The station, asteroids and other ships drawn around a flying ship, so leaving and docking can be watched.
   Built 2026-12-22/23 (surroundings.h/.cpp, surroundings_test, surroundings_render), waiting for a try in the game. As built:
   - Everything is drawn where it really is, turned by its own heading, inside and outside. From a body at rest, ships flying
     past show too.
   - A square ship close to something shares its grid, so each hides what is behind it. A turned ship is drawn over the
     station and asteroids. Over a planet a flying ship is drawn over all of the ground.
   - Ships have a height (vessel::height, in decks): they come level with a dock or parking place on the way in, and fly 6
     decks over a planet's flat ground, coming down as they land. They latch only once level.
   - Near other bodies (400 m) the stars go past as the ship really moves, not straight back along the nose as drawn.
5. Flying by hand from the ship view. (Question 3.)
   Built 2026-12-23 (helm.h/.cpp, helm_test). As built:
   - E next to a flight console takes the helm, and the ship is shown from outside. W and S thrust forwards and back, A and D
     turn, Q and E slide. Esc lets go, and the autopilot brings the ship to a stop.
   - Taking the helm changes nothing by itself: a trip or docking goes on until the first flying key.
   - Buttons at the helm: Undock, Leave or Lift off; Dock at the nearest dock (within 150 m); Park here or Land here.

Also 2026-12-23, a separate change: the sun lights ships and buildings (roofs, hull, what stands outside), not only the
ground. The ground's own lighting is unchanged.

After Mike's first try at the helm (2026-12-23), built, tried and liked the same day:
- S, A, D, Q and E were too weak to see. A tap of A or D now turns the ship to the next of the eight headings, held it keeps
  turning. The thrusters went from 4,000 to 24,000 N and the gyroscope from 300,000 to 1,200,000 N m (ships.toml). The helm
  says why a key does nothing.
- Landing: the ship squares up in one turn, the ground moves smoothly between ticks, and the turned art's maps are made ahead.
- A ship in the air throws a shadow on the ground (lighting::shadowCaster), by the sun's way and height, softer in rain, none
  at night. It fades out as the ship lands: nothing at rest throws one yet. A flying ship is in the world's haze and rain too.

Smooth turning between the eight headings (Mike, 2026-12-23, from a sample: "great for now"), built, tried and liked the same day:
- For ships in flight only, inside and out. The tools, the views and the unlit picture keep the 45 degree steps.
- The ship is drawn whole at each heading once, into pictures (lighting::renderer::keepPicture), and any angle is made from the
  two nearest by a shader that uses the height maps to keep tall parts upright. Lamps, the sun, the shadow, the player and the
  mouse follow (lighting::swing). Within two degrees of a heading, and still, it settles square and is drawn the usual way.
- Pipes still jump a little as one picture hands over to the other: accepted for now.
- turning_render draws the angles and times the frames.

The slow inside view (Mike, 2026-12-23), fixed. insideview_render times it against outside:
- Landed, or parked by an asteroid, every bare tile of the land in view was gone to each frame, because the ship's own grid was
  shown. Now only the ship's own tiles and what is built are.
- Coming down over a planet, the ground was cut and made again at each deck. From inside a ship in the air it is now whole, as
  from outside; it is cut at the shown deck once landed.

Each step gets tests, and steps 1 to 4 get a hidden render to look at.

## Questions
1. Should the deck turn with the ship inside too? **Yes** (Mike, 2026-12-22): 8 ways on every item, no disconnect.
2. Docking, parking and landing end square at heading 0, flown by the autopilot. **Yes** (Mike, 2026-12-22). Docking at any quarter turn could
   follow later. It changes walking across, cargo and overlap checks.
3. Flying by hand: stand at the flight console and take the helm; W, A, S and D fly the ship until you let go. *Assumed; Mike can
   change it.*

## In and out of transit (24 Dec 2026)

- A ship in transit is drawn turned along its course. It used to be drawn square, as a docked ship is, while the stars
  went past along its real heading.
- It flies through its region's edge without braking, so it no longer turns round there. It keeps its speed and spin
  into transit, comes round to its course, then speeds up to `travelTuning::cruise`. It slows to a stop over the last
  12 seconds and arrives facing the way it flew. The time a trip takes is unchanged.
- The ship's marker on the sector map points along its route.

## Parking and landing the way the ship points (24 Dec 2026)

Mike asked for this. It replaces the answer to question 2 for parking and landing; docking still ends square.

- Park here and Land here keep the nearest of the eight headings to the way the ship points.
- It works turned: walking out and back, mining lasers and limpets, clicking on it from outside, saving and loading.
- If no flat ground near by takes the ship as it points, it lands turned as little as it can be.
