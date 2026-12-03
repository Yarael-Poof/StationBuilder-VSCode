# Tile templates

Plain grey shapes to paint over, drawn at the game's angle. `sheet.png` shows them all, named. None of them are in the
game; they are starting points for art.

Each shape comes in its four turns (`UL`, `UR`, `LR`, `LL`, the side of the tile it stands on, clockwise from the upper
left), and each picture has two maps beside it:

- `<name>_normal.png`: the way each pixel faces, so the game's lights shade it.
- `<name>_height.png`: how high each pixel is above the floor (red, in screen pixels), so a lamp lights what is near
  its own height.

## Painting one

1. Copy the picture and its two maps to `tiles/`, giving all three your item's name: `hullWallUL.png`,
   `hullWallUL_normal.png`, `hullWallUL_height.png`.
2. Paint over the picture. Keep its outline (the opaque pixels): the maps line up with it pixel for pixel. The dark
   lines mark where one face turns into another.
3. Point the item's `art` at it in the content files. A wall has one item for each side and a `[turns.<name>]` table
   (see `[turns.Wall]` in `content/structure.toml`).
4. To make something glow, add `<name>_glow.png`: the glowing parts in their colour, clear everywhere else.

The game lights painted art with the normal map, so paint the colours mostly flat (light and shade are added). The
greys here are shaded only to tell the faces apart.

## The shapes

| Shape | What it is |
| --- | --- |
| `wallHalf`, `wallFull` | A wall a quarter of a tile thick, half a deck (20 px, like the station's walls) or a whole deck (40 px) high |
| `cornerOuterHalf`, `cornerOuterFull` | A wall round an outer corner, along its side and the next one clockwise |
| `cornerPostHalf`, `cornerPostFull` | A post in the corner, where two walls meet |
| `ramp10`, `ramp20`, `ramp40` | A ramp over the whole tile, rising from its side to 10, 20 or 40 px at the far side |
| `rampCornerOuter10/20/40` | A ramp's outer corner: sloping down to its side and the next one clockwise |
| `rampCornerInner10/20/40` | A ramp's inner corner: low only at the corner between its side and the next |
| `rampHalf20`, `rampHalf40` | Steeper: rising over half the tile, then flat to the far side |
| `rampWall20`, `rampWall40` | A sloping wall: rising to full height a quarter of a tile in |
| `wingPlate` | A flat plate over the whole tile, 6 px thick |
| `wingPlateHalf` | Half a tile, cut corner to corner (along its side and the side before it) |
| `wingTapered` | A plate thin (2 px) at its side, thick (9 px) at the far side |
| `wingTaperedHalf` | Half a tile, thin along the cut, for a swept wing edge |

## Size and placing

The pictures are 64 px wide. The bottom row is the tile's bottom corner, and taller shapes grow upwards (a 64 x 64
picture holds a tile and 32 px above its back corner). A tile is a 64 x 32 diamond; a deck is 40 px high.

To change the shapes or add more, edit `tools/tileTemplates/make_tile_templates.py` and run it from the repository's
root (`pip install pillow numpy` first).
