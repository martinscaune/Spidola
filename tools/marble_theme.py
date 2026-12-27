# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes the Marble theme's fonts and pictures in firmware/sim/lab/themes/Marble/; theme.txt there is written by hand.

The pictures: a city of the future carved in white marble with vines growing over it, a marble pedal with a coloured
inlay, and a vine for the corners of the panels.
Run: .venv/bin/python tools/marble_theme.py   (about 6 s, downloads about 0.2 MB)
"""
import pathlib

import numpy as np
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw
from scipy.ndimage import distance_transform_edt, gaussian_filter, zoom

from lab_fonts import latin_font

OUT = pathlib.Path(__file__).resolve().parent.parent / "firmware" / "sim" / "lab" / "themes" / "Marble"
K = 1.5                    # picture px per window px: sharp on a scaled display, 2250 x 1290
W, H = 1500, 860           # window px
TOP, GROUND = 246, 573     # window px: the relief lies behind the chain panel
LIGHT = np.array((-.50, -.62, .60)) / np.linalg.norm((-.50, -.62, .60))  # from the upper left, towards the viewer up
SHADE = np.array((.64, .68, .66))    # what a full shadow leaves of the light: cool, never dark, so text stays readable
GREENS = ((44, 104, 56), (60, 124, 62), (86, 142, 74), (34, 86, 52))  # leaves
STEM = (92, 108, 62)
rng = np.random.default_rng(11)


def noise(h, w, cell):
    """Smooth noise around 0, features of about `cell` px, standard deviation 1."""
    n = zoom(rng.standard_normal((int(h / cell) + 4, int(w / cell) + 4)), cell, order=3)[:h, :w]
    return (n / n.std()).astype(np.float32)


def marble(h, w, k):
    """Polished white marble: faint clouds, soft grey veins and a few thin golden ones; k = px per window px."""
    bend = 34 * k * noise(h, w, 210 * k) + 7 * k * noise(h, w, 50 * k) + 1.8 * k * noise(h, w, 13 * k)  # more would close the veins into rings
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    rgb = np.ones((h, w, 3), np.float32) * (.955, .95, .935) + .010 * noise(h, w, 120 * k)[..., None]
    for period, width, depth, tint in ((330, 13, .085, (1, .92, .86)), (210, 3.2, .085, (1, .95, .92)), (470, 2.2, .16, (.35, .62, 1.25))):
        d = np.abs((xx * .55 + yy * .84 + bend * 1.6 + period * .37 * k) / (period * k) % 1 - .5) * period  # window px from the vein
        strength = np.clip(.45 + .55 * noise(h, w, 90 * k), 0, 1.2)
        rgb -= (depth * strength * np.exp(-(d / width) ** 1.2))[..., None] * np.array(tint)
    return rgb


def lit(z, k, reach):
    """How the light falls on a relief of height z (px): shading, a cast shadow up to `reach` px long and darker corners; 1 is flat stone."""
    gy, gx = np.gradient(z)
    n = np.dstack([-gx, -gy, np.ones_like(z)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    shade = np.clip(n @ LIGHT, 0, None) / LIGHT[2]
    step, m = max(1, int(k)), int(reach) + 2
    far = np.pad(z, m, mode="edge")
    high = z.copy()
    for i in range(1, int(reach / step) + 1):  # the stone towards the light, lowered by the ray's slope
        dx, dy = round(LIGHT[0] * 1.25 * i * step), round(LIGHT[1] * 1.25 * i * step)
        high = np.maximum(high, far[m + dy:m + dy + z.shape[0], m + dx:m + dx + z.shape[1]] - i * step)
    cast = gaussian_filter(np.clip((high - z) / (3 * k), 0, 1), 1.6 * k)
    corner = np.clip((gaussian_filter(z, 7 * k) - z) / (9 * k), 0, 1)
    dark = np.clip(.62 * np.clip(1 - shade, 0, 1) + .55 * cast + .45 * corner, 0, 1)
    return (1 - dark[..., None] * (1 - SHADE)) * (1 + .10 * np.clip(shade - 1, 0, 1))[..., None]


def tower(z, xx, yy, x, y0, y1, half, depth, level):
    """Carves a round tower into z: `half(t)` is its half width at t = 0 (foot) … 1 (tip), px."""
    t = np.clip((y1 - yy) / (y1 - y0), 0, 1)
    hw = np.maximum(half(t), .01)
    u = (xx - x) / hw
    inside = (np.abs(u) < 1) & (yy > y0) & (yy < y1)
    np.copyto(z, np.maximum(z, level + depth * np.sqrt(np.clip(1 - u * u, 0, 1))), where=inside)


def city():
    """The heights of the relief in window px: a rising sun, slender towers and domes, trees and an arcade in front."""
    yy, xx = np.mgrid[0:int(H * K), 0:int(W * K)].astype(np.float32) / K
    z = np.zeros_like(xx)
    dx, dy = xx - 750, yy - 560
    r, a = np.hypot(dx, dy), np.arctan2(-dy, dx)
    ray = np.abs((a / np.pi * 36) % 1 - .5) * 2  # 36 folds over the half circle
    z += 3.2 * ray * np.clip((r - 262) / 60, 0, 1) * np.clip((900 - r) / 500, 0, 1)
    for ring in (232, 246):
        z += 2.6 * np.exp(-((r - ring) / 3.2) ** 2)
    z += 4 * np.clip((222 - r) / 5, 0, 1)

    def needle(w):
        return lambda t: w * (1 - t) ** .55 * (1 + .10 * np.sin(t * 9))

    def bud(w):  # slim at the foot, widest at two thirds, pointed: a closed flower
        return lambda t: np.where(t < .84, w * (.50 + .50 * np.sin(np.clip(t / .84, 0, 1) ** 1.6 * np.pi * .86)), w * .55 * np.clip((1 - t) / .16, 0, 1) ** 1.5 + .8)

    def dome(w, y0, y1):  # a drum with rings, a half sphere and a thin spire
        def half(t):
            top = 1 - (w + 34) / (y1 - y0)
            s = np.clip((t - top) * (y1 - y0) / w, 0, 1)
            return np.where(t < top, w * (1 + .10 * (np.abs(t * (y1 - y0) % 34 - 17) > 14.5)), np.maximum(w * np.sqrt(1 - s * s), 1.3))
        return half
    for x, y0, w, kind, level in ((26, 330, 24, needle, 2), (112, 300, 17, needle, 1), (190, 372, 21, bud, 1), (262, 402, 17, needle, 1), (322, 446, 15, bud, 0),
                                  (1474, 322, 25, bud, 2), (1398, 296, 18, needle, 1), (1306, 378, 22, bud, 1), (1236, 410, 16, needle, 1), (1180, 452, 14, bud, 0)):
        tower(z, xx, yy, x, y0, GROUND, kind(w), w * .62, level)
    for x, y0, w in ((70, 392, 27), (228, 448, 22), (1434, 384, 29), (1270, 452, 22), (1352, 440, 24)):
        tower(z, xx, yy, x, y0, GROUND, dome(w, y0, GROUND), w * .6, 6)
    for x, y, s in ((148, 508, 15), (166, 497, 19), (186, 509, 14), (292, 508, 13), (308, 501, 15), (1216, 507, 14), (1200, 499, 16), (1316, 508, 14), (1392, 498, 18), (1374, 509, 13), (14, 503, 17)):
        ball = s * s - (xx - x) ** 2 - (yy - y) ** 2  # a tree's crown
        np.copyto(z, np.maximum(z, 9 + .8 * np.sqrt(np.clip(ball, 0, None))), where=ball > 0)
        z[(np.abs(xx - x) < 1.6) & (yy > y) & (yy < 524) & (z < 10)] = 10

    q = Image.new("L", (int(W * K), int(H * K)))  # the arcade: a deck on round arches, across the whole width
    d = ImageDraw.Draw(q)
    d.rectangle([0, 520 * K, W * K, GROUND * K], 255)
    for i in range(-1, 26):
        cx = 750 + (i - 12) * 62
        d.rounded_rectangle([(cx - 22) * K, 532 * K, (cx + 22) * K, 640 * K], 22 * K, 0)
    d.rectangle([0, GROUND * K, W * K, H * K], 255)
    depth = distance_transform_edt(np.asarray(q) > 127) / K
    z = np.where(depth > 0, 20 + 3 * np.clip(depth / 3, 0, 1) ** .5, np.where(yy > 528, 4, z))
    z += 2.5 * ((np.abs(yy - 522) < 2.5) | (np.abs(yy - GROUND) < 3))  # mouldings
    fade = np.clip((yy - TOP) / 60, 0, 1) * (yy < GROUND + 40)
    base = 23 * (yy >= GROUND)  # below: a plain polished plinth
    return gaussian_filter(np.where(yy >= GROUND + 3, base, z * fade), .75 * K) * K


def leaf(colour_layer, cx, cy, angle, length, q):
    """A pointed laurel leaf with a lit and a shaded half, from its foot at (cx, cy)."""
    t = np.linspace(0, 1, 18)
    half = length * .23 * np.sin(np.pi * t ** .80) ** .9
    ux, uy = np.cos(angle), np.sin(angle)
    bow = length * .07 * np.sin(np.pi * t)  # leaves are never quite straight
    mid = np.stack([cx + ux * t * length - uy * bow, cy + uy * t * length + ux * bow], 1)
    side = np.array((-uy, ux))
    base = np.array(GREENS[rng.integers(len(GREENS))]) * rng.uniform(.92, 1.10)
    a, b = mid + side * half[:, None], mid - side * half[:, None]
    bright_a = side @ LIGHT[:2] > 0
    for edge, bright in ((a, bright_a), (b, not bright_a)):
        c = np.clip(base * (1.22 if bright else .88), 0, 255).astype(int)
        colour_layer.polygon([tuple(p * q) for p in np.concatenate([mid, edge[::-1]])], tuple(c) + (255,))
    colour_layer.line([tuple(p * q) for p in mid[:-2]], tuple(np.clip(base * 1.45, 0, 255).astype(int)) + (255,), max(1, round(length * .035 * q)))


def vine(size, paths, q, step, length, reach=1.0):
    """A picture (RGBA, `size` px) of vines along `paths` (lists of points): stem, leaves on both sides, smaller towards the tip."""
    big = Image.new("RGBA", (round(size[0] * q), round(size[1] * q)), GREENS[0] + (0,))
    d = ImageDraw.Draw(big)
    for path in paths:
        p = np.array(path, float)
        t = np.linspace(0, 1, 400)
        s = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(p, axis=0).T))]); s /= s[-1]
        curve = np.stack([gaussian_filter(np.interp(t, s, p[:, i]), 14, mode="nearest") for i in (0, 1)], 1)
        run = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(curve, axis=0).T))])
        for i in range(len(curve) - 1):
            w = max(1, round((length * .11 * (1 - .65 * t[i])) * q))
            d.line([tuple(curve[i] * q), tuple(curve[i + 1] * q)], STEM + (255,), w)
        at, k = step * .5, 0
        while at < run[-1]:
            i = min(np.searchsorted(run, at), len(curve) - 2)
            along = np.arctan2(*(curve[i + 1] - curve[max(i - 1, 0)])[::-1])
            size_here = length * (1 - .45 * t[i]) * rng.uniform(.85, 1.1)
            leaf(d, *curve[i], along + (1 if k % 2 else -1) * rng.uniform(.55, .95) * reach, size_here, q)
            at, k = at + step * (1 - .35 * t[i]) * rng.uniform(.85, 1.15), k + 1
        leaf(d, *curve[-1], np.arctan2(*(curve[-1] - curve[-6])[::-1]), length * .6, q)
    return big.resize(size, Image.LANCZOS)


def over(rgb, top, k):
    """Lays a vine on the stone, with its soft shadow."""
    v = np.asarray(top, np.float32) / 255
    a = v[..., 3]
    shadow = gaussian_filter(np.roll(a, (round(4 * k), round(3 * k)), (0, 1)), 2.6 * k)
    rgb = rgb * (1 - .55 * shadow[..., None] * (1 - SHADE))
    return rgb * (1 - a[..., None]) + v[..., :3] * a[..., None]


def save(name, rgb, alpha=None):
    """Writes values of 0 … 1 as a picture."""
    px = (np.clip(rgb, 0, 1) * 255 + .5).astype(np.uint8)
    if alpha is None:
        Image.fromarray(px).save(OUT / name, quality=88)
    else:
        Image.fromarray(np.dstack([px, (np.clip(alpha, 0, 1) * 255 + .5).astype(np.uint8)])).save(OUT / name, optimize=True)


def background():
    """The wall with the carved city, and vines that climb it on both sides, below the panel's texts."""
    size = (int(W * K), int(H * K))
    rgb = marble(size[1], size[0], K) * lit(city(), K, 34 * K)
    climb = [[(-6, 560), (24, 530), (14, 480), (40, 430), (26, 380), (38, 336)], [(24, 516), (70, 508), (104, 470), (98, 424), (116, 384)], [(60, 522), (130, 530), (196, 520), (250, 527)],
             [(1506, 560), (1476, 526), (1488, 474), (1462, 424), (1476, 372), (1466, 326)], [(1478, 514), (1430, 506), (1398, 462), (1406, 414), (1390, 372)], [(1440, 522), (1370, 530), (1304, 520), (1250, 527)]]
    rgb = over(rgb, vine(size, [[(x * K, y * K) for x, y in p] for p in climb], 2, 12 * K, 18 * K), K)
    save("city.jpg", rgb)


def pedal():
    """A polished slab with a rounded edge; and its inlay (a thin frame and a sprig), white, to be coloured by the program."""
    w, h, q = 300, 192, 4
    m = Image.new("L", (w * q, h * q))
    ImageDraw.Draw(m).rounded_rectangle([0, 0, w * q - 1, h * q - 1], 24 * q, 255)
    body = np.asarray(m.resize((w, h), Image.LANCZOS), np.float32) / 255
    pad = np.pad(body > .5, 1)
    edge = np.clip(distance_transform_edt(pad)[1:-1, 1:-1] / 9, 0, 1)
    z = 7 * np.sqrt(1 - (1 - edge) ** 2)
    m = Image.new("L", (w * q, h * q))
    d = ImageDraw.Draw(m)
    d.rounded_rectangle([11 * q, 11 * q, (w - 11) * q, (h - 11) * q], 15 * q, outline=255, width=5 * q)
    sprig = np.asarray(vine((w, h), [[(206, 40), (236, 37), (268, 30)]], 4, 11, 21), np.float32)[..., 3] / 255
    inlay = np.maximum(np.asarray(m.resize((w, h), Image.LANCZOS), np.float32) / 255, sprig)
    save("pedal.png", np.clip(marble(h, w, 2) + .02, 0, 1) * lit(gaussian_filter(z, .8), 1, 1), body)
    save("inlay.png", np.ones((h, w, 3)), inlay)


def corner():
    """The vine over a panel's top left corner, twice the size it is drawn; the panel's corner is 24 px in from both sides."""
    size = (230, 170)
    v = vine(size, [[(24, 80), (23, 40), (40, 24), (100, 25), (150, 22), (196, 25)], [(24, 60), (25, 90), (22, 116), (25, 138)]], 4, 17, 25, .8)
    a = np.asarray(v, np.float32) / 255
    shadow = .30 * gaussian_filter(np.roll(a[..., 3], (4, 3), (0, 1)), 3)
    alpha = a[..., 3] + shadow * (1 - a[..., 3])
    save("vine.png", a[..., :3] * (a[..., 3] / np.maximum(alpha, 1e-3))[..., None] + .22 * (shadow * (1 - a[..., 3]) / np.maximum(alpha, 1e-3))[..., None], alpha)


def title_font():
    """Marcellus cut to Latin, under a name of its own: its licence reserves the name for the unchanged font."""
    out = OUT / "MarbleTitle.ttf"
    latin_font(out, "marcellus", "Marcellus-Regular.ttf", {})
    font = TTFont(out, recalcTimestamp=False)
    font["name"].names = [n for n in font["name"].names if n.nameID != 7]  # the trademark line
    for i, name in ((1, "Marble Title"), (3, "Marble Title: cut from an OFL font"), (4, "Marble Title"), (6, "MarbleTitle-Regular")):
        font["name"].setName(name, i, 3, 1, 0x409)
    font.save(out)


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    title_font()
    latin_font(OUT / "Jost.ttf", "jost", "Jost%5Bwght%5D.ttf", {"wght": 500})
    background()
    pedal()
    corner()
