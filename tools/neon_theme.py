# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes the Neon theme's font and pictures in firmware/sim/lab/themes/Neon/; theme.txt there is written by hand.

The pictures: old Japanese neon signs on a night wall, their light on a wet street, and a sign-box pedal.
Run: .venv/bin/python tools/neon_theme.py   (about 10 s, downloads about 4 MB)
"""
import io
import pathlib

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import gaussian_filter

from lab_fonts import SOURCE, fetch, latin_font

OUT = pathlib.Path(__file__).resolve().parent.parent / "firmware" / "sim" / "lab" / "themes" / "Neon"
SIGN_FONT = fetch(SOURCE + "mplusrounded1c/MPLUSRounded1c-Thin.ttf")  # draws the signs only, not stored
K = 1.5                    # picture px per window px: sharp on a scaled display, 2250 x 1290
W, H = int(1500 * K), int(860 * K)
STREET = 588               # window px: below it the wet street, behind the lower panels
RED, PINK, BLUE, GREEN, AMBER = (1, .10, .05), (1, .12, .42), (.08, .42, 1), (.08, 1, .45), (1, .48, .07)  # gas colours, linear
HALATION = np.array((1, .16, .05))  # the red ring that film shows around bright light
BLOOM = ((3, .55), (10, .22), (32, .10), (110, .05))  # blur in window px, weight
rng = np.random.default_rng(7)
light = np.zeros((H, W, 3), np.float32)   # the coloured light of the tubes
core = np.zeros((H, W), np.float32)       # their white-hot middle


def tube(draw, colour, level=1.0, width=4.0):
    """Adds one glowing tube: `draw(d, w)` paints it white with stroke w (px) on a mask."""
    for w, target in ((width, light), (width * .42, core)):
        m = Image.new("L", (W, H))
        draw(ImageDraw.Draw(m), w * K)
        a = gaussian_filter(np.asarray(m, np.float32) / 255, .5 * K) * level
        if target is light:
            light[:] += a[..., None] * np.array(colour, np.float32)
        else:
            core[:] += a


def sign(text, x, y, size, step, colour, level=1.0, width=3.6):
    """Vertical lettering, centred on x from y down; the long mark is a vertical bar, as in Japanese vertical writing."""
    font = ImageFont.truetype(io.BytesIO(SIGN_FONT), int(size * K))

    def draw(d, w):
        for i, c in enumerate(text):
            cx, cy = x * K, (y + (i + .5) * step) * K
            if c == "ー":
                d.line([(cx, cy - .34 * size * K), (cx, cy + .34 * size * K)], 255, max(1, round(w)))
            else:
                d.text((cx, cy), c, 255, font, anchor="mm", stroke_width=max(0, round((w - 1.5) / 2)))
    tube(draw, colour, level, width)


def box(x0, y0, x1, y1, r, colour, level=1.0, width=3.0):
    """A rounded frame of tube."""
    tube(lambda d, w: d.rounded_rectangle([x0 * K, y0 * K, x1 * K, y1 * K], r * K, outline=255, width=max(1, round(w))), colour, level, width)


def ring(x, y, r, colour, level=1.0, width=3.0):
    """A circle of tube."""
    tube(lambda d, w: d.ellipse([(x - r) * K, (y - r) * K, (x + r) * K, (y + r) * K], outline=255, width=max(1, round(w))), colour, level, width)


def rays(x, y, r0, r1, n, colour, level=1.0, width=3.0):
    """Straight tubes around a centre, long and short in turn."""
    def draw(d, w):
        for i in range(n):
            a, end = np.pi * 2 * i / n, r1 if i % 2 == 0 else r0 + .55 * (r1 - r0)
            d.line([((x + r0 * np.cos(a)) * K, (y + r0 * np.sin(a)) * K), ((x + end * np.cos(a)) * K, (y + end * np.sin(a)) * K)], 255, max(1, round(w)))
    tube(draw, colour, level, width)


def srgb(x):
    """Linear light to display values, bright parts rolled off softly like film."""
    x = 1 - np.exp(-np.clip(x, 0, None))
    return np.where(x <= .0031308, 12.92 * x, 1.055 * x ** (1 / 2.4) - .055)


def background():
    """The wall with its signs, and the street below that mirrors them."""
    boxes = [(48, 304, 122, 562), (150, 322, 206, 542), (1396, 304, 1466, 562)]  # sheet-metal boxes behind the lettering
    box(52, 308, 118, 558, 10, BLUE, .8)
    sign("スピードラ", 85, 316, 44, 47, RED, 1.25, 4.4)
    box(154, 326, 202, 538, 8, PINK, .45, 2.4)
    sign("エフェクト", 178, 332, 31, 40, GREEN, .8, 3.0)
    rays(1262, 434, 88, 124, 24, AMBER, .75)
    ring(1262, 434, 80, RED, 1.0, 3.8)
    ring(1262, 434, 70, PINK, .55, 2.4)
    sign("音", 1262, 380, 92, 108, BLUE, 1.15, 5.0)
    box(1400, 308, 1462, 558, 10, GREEN, .6)
    sign("ギター", 1431, 322, 48, 74, AMBER, 1.0, 4.2)

    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32) / K
    wall = .020 + .010 * gaussian_filter(rng.standard_normal((H, W)), 1.2 * K) * 3 + .006 * gaussian_filter(rng.standard_normal((H, W)), 40) * 60
    wall *= np.where((yy % 26 < 1.3) | ((xx + 32 * (yy // 26 % 2)) % 64 < 1.3), .45, 1)  # tile joints
    for x0, y0, x1, y1 in boxes:
        inside = (xx > x0) & (xx < x1) & (yy > y0) & (yy < y1)
        edge = inside & ((xx < x0 + 2) | (xx > x1 - 2) | (yy < y0 + 2) | (yy > y1 - 2))
        wall = np.where(edge, .09, np.where(inside, .012, wall))
    glow = sum(w * gaussian_filter(light, (s * K, s * K, 0)) * (s / 3) ** .8 for s, w in BLOOM)
    halo = gaussian_filter(light.sum(2) / 3 + core * .5, 7 * K)[..., None] * HALATION
    scene = np.clip(wall, .002, None)[..., None] * (np.array((.35, .32, .6)) * .55 + 26 * glow)  # the wall lit by night and by the signs
    scene += light * 3.2 + core[..., None] * .75 + 1.1 * glow + .5 * halo

    s = int(STREET * K)  # the street: the scene upside down, smeared downwards, broken by ripples
    mirror = (light * 3.2 + 1.1 * glow)[max(0, 2 * s - H):s][::-1]
    mirror = gaussian_filter(mirror, (26 * K, 5 * K, 0))
    ripple = gaussian_filter(rng.standard_normal(mirror.shape[:2]), (3 * K, 30 * K))  # wide and soft: finer ripples look like lettering behind the text
    ripple = 1 + .3 * ripple / ripple.std()
    scene[s:s + len(mirror)] = mirror * np.clip(ripple, .15, 2.2)[..., None] * np.linspace(.20, .03, len(mirror))[:, None, None] + .002  # fades towards the footer's text
    scene[s - 2:s + 2] *= .3
    dark = np.clip((yy - 200) / 90, .12, 1)[..., None]  # the header's text has no panel behind it, so the wall is nearly black there
    out = srgb(scene * dark) + rng.standard_normal((H, W, 1)) * .008
    Image.fromarray((np.clip(out, 0, 1) * 255).astype(np.uint8)).save(OUT / "night.jpg", quality=88)


def pedal():
    """The sign box with its glass tube, dark; and the tube's light, white, to be coloured by the program."""
    q, w, h = 4, 300, 192  # drawn 4 times larger, then reduced

    def mask(inset, r, width=0):
        m = Image.new("L", (w * q, h * q))
        area = [inset * q, inset * q, (w - inset) * q - 1, (h - inset) * q - 1]
        ImageDraw.Draw(m).rounded_rectangle(area, r * q, fill=None if width else 255, outline=255 if width else None, width=int(width * q))
        return np.asarray(m.resize((w, h), Image.LANCZOS), np.float32) / 255
    body, rim, glass, shine = mask(0, 20), mask(0, 20, 3), mask(6, 16, 6), mask(8, 14, 2)
    shade = np.linspace(1.25, .8, h)[:, None, None]
    rgb = np.array((19, 16, 30)) * shade * np.ones((h, w, 1))
    for m, c in ((rim, (70, 66, 88)), (glass, (62, 59, 74)), (shine, (150, 146, 160))):
        rgb = rgb * (1 - m[..., None]) + np.array(c) * m[..., None]
    Image.fromarray(np.dstack([np.clip(rgb, 0, 255), body * 255]).astype(np.uint8)).save(OUT / "pedal.png")
    soft = .55 * gaussian_filter(glass, 5) + .5 * gaussian_filter(glass, 16)
    alpha = np.maximum(glass * .92, np.clip(soft, 0, .8)) * (1 - .55 * shine) * body  # the glass shines through the middle: white-hot
    Image.fromarray(np.dstack([np.full((h, w, 3), 255), alpha * 255]).astype(np.uint8)).save(OUT / "light.png")


latin_font(OUT / "TiltNeon.ttf", "tiltneon", "TiltNeon%5BXROT,YROT%5D.ttf", {"XROT": 0, "YROT": 0})
background()
pedal()
