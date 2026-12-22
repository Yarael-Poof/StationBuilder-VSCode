# draws the plain roof art, a start to paint over: tiles/roof.png (the plate over a tile, seen from above) and
# tiles/roofEdgeLL.png, tiles/roofEdgeLR.png (the plating between the top of a front wall and the roof), with their normal
# and height maps. their shapes come from floor64.png and the walls, so they meet with no gap. run it from StationBuilder/
# (needs Pillow): python ../tools/art/roof_art.py
from PIL import Image

DECK = 40       # px from a deck's floor to the one above
floor = Image.open('tiles/floor64.png').convert('RGBA')

def rows(im, x):
    ys = [y for y in range(im.height) if im.getpixel((x, y))[3] > 0]
    return (ys[0], ys[-1]) if ys else None

def save(name, pixels, normal, height):
    art, norm, high = (Image.new('RGBA', (64, 64)) for _ in range(3))
    for (x, y), c in pixels.items():
        art.putpixel((x, y), c + (255,))
        norm.putpixel((x, y), normal + (255,))
        h = height(x, y)
        high.putpixel((x, y), (h, h, h, 255))
    art.save('tiles/' + name + '.png')
    norm.save('tiles/' + name + '_normal.png')
    high.save('tiles/' + name + '_height.png')

# the plate: one hull panel a tile, a seam round it, a lighter lip on its lit edges and a rivet by each corner
plate = {}
for x in range(64):
    top, bottom = rows(floor, x)
    for y in range(top, bottom + 1):
        # across the tile, 0..1 each way: u towards the lower right, v towards the lower left
        dx, dy = (x - 31.5) / 64.0, (y - 46.0) / 32.0
        u, v = 0.5 + dx + dy, 0.5 - dx + dy
        edge = min(u, v, 1 - u, 1 - v)
        c = (118, 124, 134)
        if edge < 0.035: c = (70, 75, 84)
        elif min(u, v) < 0.075: c = (142, 148, 158)
        elif min(1 - u, 1 - v) < 0.075: c = (98, 104, 114)
        elif abs(u - 0.5) < 0.018: c = (102, 108, 118)
        if any(abs(u - a) < 0.022 and abs(v - b) < 0.022 for a in (0.16, 0.84) for b in (0.16, 0.84)): c = (74, 79, 88)
        plate[(x, y)] = c
save('roof', plate, (128, 238, 191), lambda x, y: 0)

# the edges: from the roof's rim down to the wall's top
for name, wall, xs, face, lit in (('roofEdgeLL', 'wallLL', range(0, 32), (37, 82, 206), 1.0), ('roofEdgeLR', 'wallLR', range(32, 64), (218, 82, 206), 0.78)):
    walls = Image.open('tiles/' + wall + '.png').convert('RGBA')
    band = {}
    for x in xs:
        top, bottom = rows(floor, x)[1] - DECK + 1, next(y for y in range(64) if walls.getpixel((x, y))[3] == 255) - 1   # (over a see-through rim)
        for y in range(top, bottom + 1):
            c = (112, 118, 128)
            if y - top < 2: c = (146, 152, 162)
            elif y - top == 2 or y == bottom: c = (66, 71, 80)
            elif x in (xs[0], xs[-1]): c = (84, 89, 98)
            elif (y - top) == (bottom - top) // 2 + 2: c = (92, 97, 106)
            band[(x, y)] = tuple(int(k * lit) for k in c)
    save(name, band, face, lambda x, y: max(0, min(255, rows(floor, x)[1] - y)))
