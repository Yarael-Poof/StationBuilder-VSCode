# makes the tile templates (StationBuilder/tiles/templates/): plain grey shapes to paint over, in the game's isometric
# view, each in its four turns, with the normal and height maps the lighting reads. paint over a template, keep its
# outline, and the maps beside it still fit.
#
#   pip install pillow numpy
#   python tools/tileTemplates/make_tile_templates.py      (from the repository's root)
#
# the view: a tile is a 64 x 32 diamond, its top corner at (32, 30.5) and its bottom corner at (32, 62.5) in a 64 px
# wide picture whose bottom row is the tile's bottom (taller art grows upwards); a deck is 40 px high. tile coordinates
# x, y run 0..1 (x towards the lower right, y towards the lower left); the sides: UL is x = 0, UR y = 0, LR x = 1,
# LL y = 1. each shape is made for its UL turn and turned clockwise (UL -> UR -> LR -> LL) for the others.
import os
import numpy as np
from PIL import Image, ImageDraw

OUT = os.path.join('StationBuilder', 'tiles', 'templates')
SS = 4                              # samples a pixel, each way
METRES_PER_TILE = 2.0
METRES_PER_PX_UP = 1.7 / 22.6       # the lighting's height scale (lighting.cpp: heightScale / perMetre)

# the view's axes in the world (X, Y towards the tile's x, y; Z up): right, up the picture, towards you
RIGHT = np.array([1.0, -1.0, 0.0]) / np.sqrt(2.0)
UP = np.array([-0.5, -0.5, np.sqrt(2.0) * 0.8660]) / np.sqrt(2.0)
TOWARDS = np.array([0.8660, 0.8660, np.sqrt(2.0) * 0.5]) / np.sqrt(2.0)
# the light the greys are shaded by (from the upper right, high), so the faces read apart
KEY = np.array([0.55, -0.35, 1.0]); KEY /= np.linalg.norm(KEY)


def ramp(v, v0, v1, z0, z1):
    t = np.clip((v - v0) / (v1 - v0), 0.0, 1.0)
    return z0 + (z1 - z0) * t


def nothing(x):
    return np.full_like(x, np.nan)


# ---- the shapes, for their UL turn: (x, y) -> height (px), nan where there is nothing ----
# d: in from the UL side (x); walls are a quarter of a tile thick
WALL = 0.25


def wall(height):
    return lambda x, y: np.where(x < WALL, height, np.nan)


def corner_outer(height):
    # round an outer corner: along the UL and UR sides
    return lambda x, y: np.where(np.minimum(x, y) < WALL, height, np.nan)


def corner_post(height):
    # an inner corner's post: where two walls of the tiles beside meet (the corner at the top)
    return lambda x, y: np.where((x < WALL) & (y < WALL), height, np.nan)


def ramp_full(height):
    # rising from the UL side (0) to the far side (height), over the whole tile
    return lambda x, y: height * x


def ramp_half(height):
    # rising over the half of the tile by the UL side, then flat to the far side (a block with a sloping front)
    return lambda x, y: height * np.minimum(x / 0.5, 1.0)


def ramp_wall(height):
    # a sloping wall: up from the UL side to its full height a quarter of a tile in
    return lambda x, y: np.where(x < WALL, height * x / WALL, np.nan)


def ramp_corner_outer(height):
    # an outer corner of a ramp: down to both the UL and UR sides
    return lambda x, y: height * np.minimum(x, y)


def ramp_corner_inner(height):
    # an inner corner of a ramp: low only at the top corner, rising away from it
    return lambda x, y: height * np.maximum(x, y)


def plate(thick):
    return lambda x, y: np.full_like(x, float(thick))


def plate_half(thick):
    # half a tile, cut corner to corner: its left half (along the UL and LL sides)
    return lambda x, y: np.where(y >= x, float(thick), np.nan)


def tapered(thin, thick):
    # thin at the UL side (a wing's edge), thick at the far side
    return lambda x, y: thin + (thick - thin) * x


def tapered_half(thin, thick):
    # half a tile cut corner to corner, thin along the cut (the swept edge)
    return lambda x, y: np.where(y >= x, thin + (thick - thin) * np.clip((y - x) / 0.5, 0, 1), np.nan)


SHAPES = [
    # walls and corners, half a deck (like the station's walls) and a whole deck high
    ('wallHalf', wall(20)),
    ('wallFull', wall(40)),
    ('cornerOuterHalf', corner_outer(20)),
    ('cornerOuterFull', corner_outer(40)),
    ('cornerPostHalf', corner_post(20)),
    ('cornerPostFull', corner_post(40)),
    # ramps over a whole tile, rising a quarter, half and a whole deck: shallow, middling and steep
    ('ramp10', ramp_full(10)),
    ('ramp20', ramp_full(20)),
    ('ramp40', ramp_full(40)),
    ('rampCornerOuter10', ramp_corner_outer(10)),
    ('rampCornerOuter20', ramp_corner_outer(20)),
    ('rampCornerOuter40', ramp_corner_outer(40)),
    ('rampCornerInner10', ramp_corner_inner(10)),
    ('rampCornerInner20', ramp_corner_inner(20)),
    ('rampCornerInner40', ramp_corner_inner(40)),
    # steeper: over half a tile, and sloping walls
    ('rampHalf20', ramp_half(20)),
    ('rampHalf40', ramp_half(40)),
    ('rampWall20', ramp_wall(20)),
    ('rampWall40', ramp_wall(40)),
    # wings: flat plates and tapered ones, whole tiles and halves cut corner to corner
    ('wingPlate', plate(6)),
    ('wingPlateHalf', plate_half(6)),
    ('wingTapered', tapered(2, 9)),
    ('wingTaperedHalf', tapered_half(2, 9)),
]
TURNS = ['UL', 'UR', 'LR', 'LL']


def turned(fn, turns):
    # the shape turned clockwise: a world point goes back to the UL turn's frame
    def f(x, y):
        for _ in range(turns):
            x, y = y, 1.0 - x
        return fn(x, y)
    return f


def height_at(fn, x, y):
    inside = (x >= 0) & (x <= 1) & (y >= 0) & (y <= 1)
    h = np.asarray(fn(np.clip(x, 0, 1), np.clip(y, 0, 1)), float)
    h = np.broadcast_to(h, x.shape)
    return np.where(inside, h, np.nan)


def render(fn, size_h=128, zmax=64.0):
    W = 64
    px = (np.arange(W * SS) + 0.5) / SS
    py = (np.arange(size_h * SS) + 0.5) / SS
    sx, sy = np.meshgrid(px, py)
    sy0 = sy - (size_h - 64)
    k = (sx - 32.0) / 32.0                          # x - y along the ray
    zoff = sy0 - 30.5                               # z = 16 s - zoff, s = x + y
    s_hi = np.minimum(2.0 - np.abs(k), (zmax + zoff) / 16.0)
    s_lo = np.maximum(np.abs(k), zoff / 16.0)       # the floor
    ds = 1.0 / 96.0
    hit_s = np.full(sx.shape, np.nan)
    first = np.zeros(sx.shape, bool)
    for i in range(int(np.ceil(2.0 / ds)) + 1):
        s = s_hi - i * ds
        live = np.isnan(hit_s) & (s >= s_lo)
        if not live.any():
            if i > 0:
                break
            continue
        sl = s[live]
        x, y = (sl + k[live]) / 2.0, (sl - k[live]) / 2.0
        z = 16.0 * sl - zoff[live]
        h = height_at(fn, x, y)
        hit = np.zeros(sx.shape, bool)
        hit[live] = ~np.isnan(h) & (z <= h)
        hit_s = np.where(hit, s, hit_s)
        if i == 0:
            first = hit.copy()
    covered = ~np.isnan(hit_s)
    # refine between the hit and the step before it (a miss)
    lo = np.where(covered, hit_s, 0.0)
    hi = np.where(covered & ~first, np.minimum(hit_s + ds, s_hi), lo)
    for _ in range(10):
        mid = (lo + hi) / 2.0
        x, y = (mid + k) / 2.0, (mid - k) / 2.0
        z = 16.0 * mid - zoff
        h = height_at(fn, x, y)
        hitm = ~np.isnan(h) & (z <= h)
        lo = np.where(hitm, mid, lo)
        hi = np.where(hitm, hi, mid)
    s = lo
    x, y = (s + k) / 2.0, (s - k) / 2.0
    z = 16.0 * s - zoff
    h = height_at(fn, x, y)
    side = covered & ((h - z > 0.35) | first)
    # normals, in the world: the top's from the height field's slope; a side's level, facing down its drop
    def hf(xx, yy):
        return np.nan_to_num(height_at(fn, xx, yy), nan=0.0)
    e = 0.0025
    dhx = (hf(x + e, y) - hf(x - e, y)) / (2 * e)
    dhy = (hf(x, y + e) - hf(x, y - e)) / (2 * e)
    scale = METRES_PER_PX_UP / METRES_PER_TILE
    top_n = np.stack([-dhx * scale, -dhy * scale, np.ones_like(x)], -1)
    e2 = 0.02
    gx = hf(x + e2, y) - hf(x - e2, y)
    gy = hf(x, y + e2) - hf(x, y - e2)
    # at the tile's own edge (the first sample hit): it faces out of the tile
    gx = np.where(first & (k > 0), -1.0, np.where(first & (k <= 0), 0.0, gx))
    gy = np.where(first & (k <= 0), -1.0, np.where(first & (k > 0), 0.0, gy))
    side_n = np.stack([-gx, -gy, np.zeros_like(x)], -1)
    n = np.where(side[..., None], side_n, top_n)
    n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-9)
    height = np.where(side, z, np.minimum(z, np.nan_to_num(h, nan=0.0)))
    # the grey: each face shaded by the light, so the faces read apart
    grey = 70.0 + 150.0 * np.clip(n @ KEY, 0.0, 1.0)
    pn = np.stack([n @ RIGHT, n @ UP, n @ TOWARDS], -1)
    return downsample(covered, grey, pn, height, size_h)


def downsample(covered, grey, pn, height, size_h):
    W = 64
    def blocks(a):
        return a.reshape(size_h, SS, W, SS, *a.shape[2:])
    cov = blocks(covered.astype(float))
    count = cov.sum(axis=(1, 3))
    solid = count >= (SS * SS) / 2.0
    denom = np.maximum(count, 1)
    g = (blocks(grey) * cov).sum(axis=(1, 3)) / denom
    nrm = (blocks(pn) * cov[..., None]).sum(axis=(1, 3))
    nrm /= np.maximum(np.linalg.norm(nrm, axis=-1, keepdims=True), 1e-9)
    hgt = (blocks(height) * cov).sum(axis=(1, 3)) / denom
    return solid, g, nrm, hgt


def outline(solid, g, nrm):
    # a dark line round the shape and where one face turns into another, to paint by
    out = g.copy()
    edge = np.zeros(solid.shape, bool)
    for dy, dx in ((1, 0), (0, 1)):
        nb_n = np.roll(np.roll(nrm, dy, 0), dx, 1)
        nb_s = np.roll(np.roll(solid, dy, 0), dx, 1)
        edge |= solid & nb_s & (np.sum(nrm * nb_n, -1) < 0.97)
    rim = solid.copy()
    for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        rim &= np.roll(np.roll(solid, dy, 0), dx, 1)
    rim = solid & ~rim
    out = np.where(edge | rim, 40.0, out)
    return out


def save(name, fn):
    solid, g, nrm, hgt = render(fn)
    g = outline(solid, g, nrm)
    rows = np.where(solid.any(axis=1))[0]
    top = rows.min() if len(rows) else 64
    # crop to the art's top (in steps of 4), keeping the bottom row where it is
    keep = max(64, int(np.ceil((solid.shape[0] - top) / 4.0) * 4))
    sl = slice(solid.shape[0] - keep, solid.shape[0])
    solid, g, nrm, hgt = solid[sl], g[sl], nrm[sl], hgt[sl]
    alpha = np.where(solid, 255, 0).astype(np.uint8)
    gv = np.clip(g, 0, 255).round().astype(np.uint8)
    base = os.path.join(OUT, name)
    Image.fromarray(np.dstack([gv, gv, gv, alpha]), 'RGBA').save(base + '.png')
    nmap = np.clip((nrm * 0.5 + 0.5) * 255.0, 0, 255).round().astype(np.uint8)
    Image.fromarray(np.dstack([nmap, alpha]), 'RGBA').save(base + '_normal.png')
    hv = np.clip(hgt, 0, 255).round().astype(np.uint8)
    Image.fromarray(np.dstack([hv, hv, hv, alpha]), 'RGBA').save(base + '_height.png')
    return np.dstack([gv, gv, gv, alpha])


def main():
    os.makedirs(OUT, exist_ok=True)
    made = {}
    for name, fn in SHAPES:
        for t, turn_name in enumerate(TURNS):
            made[(name, turn_name)] = save(name + turn_name, turned(fn, t))
        print('made', name)
    # a sheet of them all, named, at twice the size
    cell_w, cell_h, label = 150, 170, 18
    sheet = Image.new('RGBA', (cell_w * 4, (cell_h + label) * len(SHAPES)), (30, 32, 36, 255))
    draw = ImageDraw.Draw(sheet)
    for r, (name, _) in enumerate(SHAPES):
        y0 = r * (cell_h + label)
        for c, turn_name in enumerate(TURNS):
            a = made[(name, turn_name)]
            im = Image.fromarray(a, 'RGBA').resize((128, a.shape[0] * 2), Image.NEAREST)
            im = im.crop((0, max(0, im.size[1] - cell_h), 128, im.size[1]))
            sheet.alpha_composite(im, (c * cell_w + 11, y0 + label + cell_h - im.size[1]))
            draw.text((c * cell_w + 11, y0 + 3), name + turn_name, fill=(230, 180, 90, 255))
    sheet.save(os.path.join(OUT, 'sheet.png'))
    print('wrote', os.path.join(OUT, 'sheet.png'))


if __name__ == '__main__':
    main()
