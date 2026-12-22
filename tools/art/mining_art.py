# draws the mining art: tiles/limpet.png (a small 3d model of the drone seen at eight headings, 32 x 32 each, from the
# grid's x round towards its y), tiles/orePiece.png (three grey lumps, 24 x 24, coloured by their material in the game) and
# tiles/limpetBay.png. run it from StationBuilder/ (needs Pillow): python ../tools/art/mining_art.py
import math, random
from PIL import Image, ImageDraw

LINE = (24, 26, 32, 255)

def outline(im):
    out = im.copy()
    for y in range(im.height):
        for x in range(im.width):
            if im.getpixel((x, y))[3] == 0 and any(0 <= x + a < im.width and 0 <= y + b < im.height and im.getpixel((x + a, y + b))[3]
                                                   for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                out.putpixel((x, y), LINE)
    return out

# boxes: forward from..to, sideways from..to, up from..to (metres), colour
BODY, DARK, BAND, EYE, JET = (190, 194, 204), (92, 97, 110), (236, 176, 44), (120, 225, 255), (70, 130, 235)
MODEL = [
    ((-0.50, 0.38), (-0.32, 0.32), (0.28, 0.66), BODY),
    ((-0.12, 0.06), (-0.34, 0.34), (0.27, 0.68), BAND),
    ((0.38, 0.62), (-0.22, 0.22), (0.32, 0.58), DARK),
    ((0.62, 0.66), (-0.13, 0.13), (0.38, 0.53), EYE),
    ((-0.66, -0.50), (-0.20, 0.20), (0.34, 0.60), DARK),
    ((-0.70, -0.66), (-0.13, 0.13), (0.40, 0.54), JET),
    ((-0.40, -0.16), (0.32, 0.54), (0.38, 0.56), DARK), ((-0.40, -0.16), (-0.54, -0.32), (0.38, 0.56), DARK),
    ((0.16, 0.26), (0.24, 0.34), (0.00, 0.28), DARK), ((0.16, 0.26), (-0.34, -0.24), (0.00, 0.28), DARK),
    ((-0.42, -0.32), (0.24, 0.34), (0.00, 0.28), DARK), ((-0.42, -0.32), (-0.34, -0.24), (0.00, 0.28), DARK),
    ((-0.34, -0.26), (-0.04, 0.04), (0.66, 0.84), DARK),
]

def limpet(heading):
    im = Image.new('RGBA', (32, 32))
    depth = {}
    a = heading * math.pi / 4
    c, s = math.cos(a), math.sin(a)
    step = 0.02
    def span(lo, hi):
        n = max(1, int(round((hi - lo) / step)))
        return [lo + (hi - lo) * k / n for k in range(n + 1)]
    for f, w, u, colour in MODEL:
        for axis in range(3):
            for end in (0, 1):
                n = [0, 0, 0]
                n[axis] = 1 if end else -1
                nx, ny = n[0] * c - n[1] * s, n[0] * s + n[1] * c
                if nx + ny + 1.2 * n[2] <= 0.01:
                    continue            # facing away
                # light from above, the left faces (towards y) brighter than the right (towards x)
                bright = 1.0 if n[2] else 0.60 + 0.17 * ny - 0.10 * nx
                if colour in (EYE, JET):
                    bright = 1.0
                ranges = [span(*r) for r in (f, w, u)]
                ranges[axis] = [(f, w, u)[axis][end]]
                for q in ranges[0]:
                    for r in ranges[1]:
                        for z in ranges[2]:
                            x, y = q * c - r * s, q * s + r * c
                            px, py = int(math.floor(16 + (x - y) * 16)), int(math.floor(22 + (x + y) * 8 - z * 20))
                            d = x + y + z * 1.2
                            if 0 <= px < 32 and 0 <= py < 32 and d > depth.get((px, py), -9):
                                depth[(px, py)] = d
                                im.putpixel((px, py), tuple(int(min(255, k * bright)) for k in colour) + (255,))
    return outline(im)

strip = Image.new('RGBA', (256, 32))
for h in range(8):
    strip.paste(limpet(h), (32 * h, 0))
strip.save('tiles/limpet.png')

lumps = Image.new('RGBA', (72, 24))
for k in range(3):
    rnd = random.Random(40 + k)
    im = Image.new('RGBA', (24, 24))
    d = ImageDraw.Draw(im)
    ring = [(12 + math.cos(i * math.pi / 4 + 0.3 * k) * rnd.uniform(8.0, 10.5), 12.5 + math.sin(i * math.pi / 4 + 0.3 * k) * rnd.uniform(6.5, 8.5)) for i in range(8)]
    peak = (11 + rnd.uniform(-2, 2), 9 + rnd.uniform(-1.5, 1))
    for i in range(8):
        p, q = ring[i], ring[(i + 1) % 8]
        mx, my = (p[0] + q[0]) / 2 - 12, (p[1] + q[1]) / 2 - 12
        g = int(max(70, min(235, 165 - 5.5 * mx - 9.0 * my + rnd.uniform(-12, 12))))
        d.polygon([p, q, peak], fill=(g, g, g, 255))
    lumps.paste(outline(im), (24 * k, 0))
lumps.save('tiles/orePiece.png')

# the bay: a low plinth with a cradle for the drone, and warning stripes on its rim
bay = Image.new('RGBA', (64, 64))
d = ImageDraw.Draw(bay)
def box(base, w, h, top, left, right):
    q = w // 2
    d.polygon([(32 - w, base - q - h), (32, base - h), (32, base), (32 - w, base - q)], fill=left, outline=LINE)
    d.polygon([(32 + w, base - q - h), (32, base - h), (32, base), (32 + w, base - q)], fill=right, outline=LINE)
    d.polygon([(32, base - 2 * q - h), (32 + w, base - q - h), (32, base - h), (32 - w, base - q - h)], fill=top, outline=LINE)
box(62, 26, 9, (104, 109, 122, 255), (78, 82, 93, 255), (60, 63, 72, 255))
for k in range(0, 24, 6):
    d.line([(7 + k, 41 + k // 2 + 1), (9 + k, 42 + k // 2 + 1)], fill=(236, 176, 44, 255), width=2)
    d.line([(33 + k, 53 - k // 2), (35 + k, 52 - k // 2)], fill=(190, 140, 36, 255), width=2)
d.ellipse([18, 33, 46, 47], fill=(66, 70, 81, 255), outline=LINE)
d.ellipse([22, 35, 42, 45], fill=(84, 89, 101, 255), outline=(46, 49, 58, 255))
bay.save('tiles/limpetBay.png')
