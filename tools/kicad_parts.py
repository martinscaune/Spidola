# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate the KiCad parts that the stock libraries lack (symbol, footprints, STEP models) from datasheet dimensions.

Run: .venv/bin/python tools/kicad_parts.py   (about 2 s). Writes hardware/lib/Spidola.kicad_sym,
hardware/lib/Spidola.pretty/<part>.kicad_mod and hardware/lib/Spidola.3dshapes/<part>.step.
Sources and page numbers are in each part's function; the method is in docs/hardware-library.md.
"""
import functools
import math
import re
from pathlib import Path

import cadquery as cq

ROOT = Path(__file__).resolve().parent.parent
LIB = ROOT / "hardware" / "lib"
PRETTY = LIB / "Spidola.pretty"
SHAPES = LIB / "Spidola.3dshapes"
LOGO_FONT = ROOT / "firmware" / "sim" / "lab" / "fonts" / "ClimateCrisis-2015.ttf"  # the concept art's lettering
LOGO_W = 29.0  # mm: width of the logo on the board
MODEL_URI = "${KIPRJMOD}/../lib/Spidola.3dshapes"  # project-relative, so the board opens on any machine
FP_VERSION = 20260206  # KiCad 10.0 footprint file format
SYM_VERSION = 20251024  # KiCad 10.0 symbol file format
SILK_W, FAB_W, CRT_W = 0.12, 0.10, 0.05  # mm: KiCad library line widths
SILK_GAP = 0.11  # mm: silk outline outside the body, as in the KiCad library
CRT_CLEAR = 0.25  # mm: courtyard clearance around body and pads (IPC-7351 nominal density)
CRT_GRID = 0.05  # mm: courtyard rounded outwards to this grid
STEP_DATE = "2000-01-01T00:00:00"  # fixed STEP header time, so regenerated models do not change in git
DISPLAY_FPC_FOLDED = True  # display FPC folded behind the module (maker's bending diagram), as an FH28 on the board needs; False = flat


# ---------- footprint text ----------

def n(v):
    """Format a number for KiCad files (no trailing zeros)."""
    return f"{round(v, 4):g}"


def line(x1, y1, x2, y2, layer, w):
    """One graphic line."""
    return f'(fp_line (start {n(x1)} {n(y1)}) (end {n(x2)} {n(y2)}) (stroke (width {w}) (type solid)) (layer "{layer}"))'


def rect(x1, y1, x2, y2, layer, w):
    """One unfilled rectangle."""
    return f'(fp_rect (start {n(x1)} {n(y1)}) (end {n(x2)} {n(y2)}) (stroke (width {w}) (type solid)) (fill no) (layer "{layer}"))'


def poly(pts, layer, w, fill=False):
    """One polygon."""
    xy = " ".join(f"(xy {n(x)} {n(y)})" for x, y in pts)
    return f'(fp_poly (pts {xy}) (stroke (width {w}) (type solid)) (fill {"yes" if fill else "no"}) (layer "{layer}"))'


def circle(cx, cy, r, layer, w, fill=False):
    """One circle."""
    return f'(fp_circle (center {n(cx)} {n(cy)}) (end {n(cx + r)} {n(cy)}) (stroke (width {w}) (type solid)) (fill {"yes" if fill else "no"}) (layer "{layer}"))'


def courtyard(x1, y1, x2, y2):
    """Courtyard rectangle: the extent of body and pads plus the clearance, on the courtyard grid."""
    lo = lambda v: math.floor(round((v - CRT_CLEAR) / CRT_GRID, 6)) * CRT_GRID
    hi = lambda v: math.ceil(round((v + CRT_CLEAR) / CRT_GRID, 6)) * CRT_GRID
    return rect(lo(x1), lo(y1), hi(x2), hi(y2), "F.CrtYd", CRT_W)


def smd(num, x, y, w, h, shape="roundrect", rratio=0.25, layers=("F.Cu", "F.Paste", "F.Mask"), extra=""):
    """One SMD pad."""
    rr = f" (roundrect_rratio {n(rratio)})" if shape == "roundrect" else ""
    lay = " ".join(f'"{l}"' for l in layers)
    return f'(pad "{num}" smd {shape} (at {n(x)} {n(y)}) (size {n(w)} {n(h)}) (layers {lay}){rr}{extra})'


def tht(num, x, y, w, h, drill, shape="circle"):
    """One plated through-hole pad; drill is a diameter or an oval (w, h)."""
    d = f"(drill oval {n(drill[0])} {n(drill[1])})" if isinstance(drill, tuple) else f"(drill {n(drill)})"
    return f'(pad "{num}" thru_hole {shape} (at {n(x)} {n(y)}) (size {n(w)} {n(h)}) {d} (layers "*.Cu" "*.Mask"))'


def text_prop(key, val, y, layer, hide=False):
    """A footprint property shown as text."""
    h = " (hide yes)" if hide else ""
    return f'(property "{key}" "{val}" (at 0 {n(y)} 0) (layer "{layer}"){h} (effects (font (size 1 1) (thickness 0.15))))'


def write_footprint(name, descr, tags, attr, ref_y, val_y, items, part=True):
    """Write one .kicad_mod with its 3D model reference; part=False: a drawing, with hidden texts and no model."""
    body = [
        f'(footprint "{name}"', f"(version {FP_VERSION})", '(generator "spidola_kicad_parts")', '(layer "F.Cu")',
        f'(descr "{descr}")', f'(tags "{tags}")',
        text_prop("Reference", "REF**", ref_y, "F.SilkS", not part), text_prop("Value", name, val_y, "F.Fab", not part),
        '(fp_text user "${REFERENCE}" (at 0 0 0) (layer "F.Fab") (effects (font (size 0.5 0.5) (thickness 0.08))))' if part else "",
        f"(attr {attr})", *items,
        f'(model "{MODEL_URI}/{name}.step" (offset (xyz 0 0 0)) (scale (xyz 1 1 1)) (rotate (xyz 0 0 0)))' if part else "", ")",
    ]
    (PRETTY / f"{name}.kicad_mod").write_text("\n".join(filter(None, body)) + "\n")


# ---------- 3D models (footprint coordinates: x right, y down; the model flips y) ----------

def box(x1, y1, x2, y2, z1, z2):
    """Axis-aligned box given in footprint coordinates."""
    return cq.Workplane().box(abs(x2 - x1), abs(y2 - y1), abs(z2 - z1)).translate(
        ((x1 + x2) / 2, -(y1 + y2) / 2, (z1 + z2) / 2))


def cyl(x, y, r, z1, z2):
    """Vertical cylinder at a footprint position."""
    return cq.Workplane().circle(r).extrude(z2 - z1).translate((x, -y, z1))


def write_step(name, parts):
    """Write an uncoloured STEP model (colours make the file ~18x larger and change on every run) with fixed header fields."""
    path = SHAPES / f"{name}.step"
    functools.reduce(lambda u, wp: u.union(wp), parts).val().exportStep(str(path), write_pcurves=False)  # one fused solid; no 2D face curves (KiCad does not need them)
    text = re.sub(r"\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d", STEP_DATE, path.read_text())
    path.write_text(re.sub(r"Open CASCADE STEP translator [\d.]+ [\d.]+", name, text))


# ---------- parts ----------

def tac5242_rge0024r():
    """TI TAC5242 codec, RGE0024R VQFN-24 with 4 corner ground pads; datasheet SLASF27A p. 58-60 (drawing 4225246/A)."""
    name = "TI_RGE0024R_VQFN-24-1EP_4x4mm_P0.5mm_EP2.1x2.1mm"
    pitch, row = 0.5, 3.8 / 2                  # pad centres 2X (3.8) apart (pads reach 0.2 past the body), pads 24X (0.6) x (0.24)
    pl, pw, pr = 0.6, 0.24, 0.05                # pad length, width, corner radius (R0.05)
    corner, cs = 3.45 / 2, 0.25                 # corner pads 4X SQ (0.25) at 2X (3.45)
    ep, paste, paste_c = 2.1, 0.94, 0.57         # EP SQ (2.1); paste 4X SQ (0.94) at 2X (0.57), 80 % coverage
    body = 4.0
    items = []
    for i in range(6):
        o = -1.25 + pitch * i
        items += [smd(1 + i, -row, o, pl, pw, rratio=pr / pw), smd(7 + i, o, row, pw, pl, rratio=pr / pw),
                  smd(13 + i, row, -o, pl, pw, rratio=pr / pw), smd(19 + i, -o, -row, pw, pl, rratio=pr / pw)]
    for num, sx, sy in (("A1", -1, -1), ("A2", -1, 1), ("A3", 1, 1), ("A4", 1, -1)):
        items.append(smd(num, sx * corner, sy * corner, cs, cs, rratio=pr / cs))
    items.append(smd(25, 0, 0, ep, ep, shape="rect", layers=("F.Cu", "F.Mask"), extra=" (property pad_prop_heatsink) (zone_connect 2)"))
    for sx in (-1, 1):
        for sy in (-1, 1):
            items.append(smd("", sx * paste_c, sy * paste_c, paste, paste, rratio=pr / paste, layers=("F.Paste",)))
    b, c = body / 2, 1.0
    items.append(poly([(-b + c, -b), (b, -b), (b, b), (-b, b), (-b, -b + c)], "F.Fab", FAB_W))
    s = b + SILK_GAP
    for sx in (-1, 1):
        for sy in (-1, 1):
            items += [line(sx * s, sy * s, sx * s, sy * 1.6, "F.SilkS", SILK_W), line(sx * s, sy * s, sx * 1.6, sy * s, "F.SilkS", SILK_W)]
    items.append(circle(-2.65, -1.25, 0.1, "F.SilkS", SILK_W, fill=True))  # pin 1 dot, clear of pad 1
    items.append(courtyard(-row - pl / 2, -row - pl / 2, row + pl / 2, row + pl / 2))
    write_footprint(name, "TI RGE0024R VQFN, 24 pins + 4 corner VSS pads + EP, 4x4 mm (https://www.ti.com/lit/ds/symlink/tac5242.pdf#page=59)",
                    "VQFN QFN RGE0024R TAC5242", "smd", -3.4, 3.4, items)
    parts = [box(-b, -b, b, b, 0.05, 0.9).edges("|Z").chamfer(0.05),
             box(-0.3, -0.3, 0.3, 0.3, 0.9, 0.91).translate((-1.3, 1.3, 0))]  # pin 1 mark on top
    for i in range(6):
        o = -1.25 + pitch * i
        parts += [box(-b, o - 0.12, -b + 0.4, o + 0.12, 0, 0.2), box(o - 0.12, b - 0.4, o + 0.12, b, 0, 0.2),
                  box(b - 0.4, o - 0.12, b, o + 0.12, 0, 0.2), box(o - 0.12, -b, o + 0.12, -b + 0.4, 0, 0.2)]
    for sx in (-1, 1):
        for sy in (-1, 1):
            parts.append(box(sx * corner - cs / 2, sy * corner - cs / 2, sx * corner + cs / 2, sy * corner + cs / 2, 0, 0.05))
    parts.append(box(-ep / 2, -ep / 2, ep / 2, ep / 2, 0, 0.05))
    write_step(name, parts)


def cliff_fc68148():
    """Cliff FC68148 (DC-10A) 5.5 x 2.1 mm DC jack, through-hole; drawing FC68148 issue 10 (PC layout, component side)."""
    name = "BarrelJack_Cliff_FC68148_Horizontal"
    front = 13.55                                # front face to pin 1 (rear contact); origin at pin 1, opening towards +x
    p3, p2, p2y = front - 7.4, front - 10.7, -5.0  # pin 3 at 7.4, pin 2 at 10.7 from the front, pin 2 offset 5.0 sideways
    slot, ring = (1.0, 3.5), 0.5                 # slots 3.5 x 1.0 (3x); annular ring each side
    pw, ph = slot[0] + 2 * ring, slot[1] + 2 * ring
    w, h, axis, length = 9.0, 11.0, 6.4, 14.2    # body width, height, plug axis height, overall length
    rear = front - length
    items = [tht(1, 0, 0, pw, ph, slot, "rect"), tht(3, p3, 0, pw, ph, slot, "oval"), tht(2, p2, p2y, ph, pw, slot[::-1], "oval"),
             rect(rear, -w / 2, front, w / 2, "F.Fab", FAB_W)]
    s, yb = SILK_GAP, w / 2 + SILK_GAP
    end = front - 1.5                            # silk stops here: the front overhangs the board edge by 1 mm
    items += [line(rear - s, yb, end, yb, "F.SilkS", SILK_W), line(p2 + ph / 2 + 0.3, -yb, end, -yb, "F.SilkS", SILK_W),
              line(rear - s, -yb, p2 - ph / 2 - 0.3, -yb, "F.SilkS", SILK_W),
              line(rear - s, -yb, rear - s, -ph / 2 - 0.35, "F.SilkS", SILK_W), line(rear - s, ph / 2 + 0.35, rear - s, yb, "F.SilkS", SILK_W),
              courtyard(min(rear, -pw / 2), p2y - pw / 2, front, w / 2)]
    write_footprint(name, "Cliff FC68148 DC-10A DC power jack 5.5x2.1 mm, horizontal, slotted pins (https://www.cliffuk.co.uk/products/dcconnectors/FC68148.pdf)",
                    "DC power barrel jack Cliff FC68148 DC-10A", "through_hole", -w / 2 - 2.2, w / 2 + 1.5, items)
    hole = cq.Workplane("YZ").circle(6.3 / 2).extrude(-11).translate((front, 0, axis))
    shell = box(rear + 0.5, -w / 2, front, w / 2, 0, h).cut(hole)
    pin = cq.Workplane("YZ").circle(2.1 / 2).extrude(10).translate((front - 10.5, 0, axis))
    parts = [shell, pin,
             box(-0.25, -1.4, 0.25, 1.4, -3.5, 3.7), box(p3 - 0.1, -1.4, p3 + 0.1, 1.4, -3.5, 0.5),
             box(p2 - 1.4, p2y - 0.25, p2 + 1.4, p2y + 0.25, -3.5, 3.7)]
    write_step(name, parts)


def hirose_fh28d_50s():
    """Hirose FH28D-50S-0.5SH(05) 50-pin 0.5 mm bottom-contact FPC connector; FH28 catalogue 2016.3 p. 3 and 6."""
    name = "Hirose_FH28D-50S-0.5SH_1x50-1MP_P0.50mm_Horizontal"
    count, pitch, a = 50, 0.5, 24.5             # A = pin 1 to pin 50
    sw, sl = 0.3, 1.3                           # signal land 0.3 x 1.3 (paste 0.25 wide)
    hh, jj, mh = 30.6, 27.0, 2.2                # mounting lands: outer H, inner J, height 2.2
    mx, mw = (hh + jj) / 4, (hh - jj) / 2
    ys = -(mh + 3.9 + sl) / 2 + sl / 2          # stacked 2.2 + 3.9 + 1.3, centred on the origin
    ym = ys + sl / 2 + 3.9 + mh / 2
    bw, depth, height = 29.9, 5.7, 2.55         # B, housing depth, height (actuator closed)
    yr = ys - sl / 2 + 0.3 + 0.8                # housing rear: lead tips 0.8 beyond the housing (6.5 - 5.7)
    yf = yr + depth
    items = [smd(1 + i, -a / 2 + pitch * i, ys, sw, sl, shape="rect", extra=" (solder_paste_margin -0.025)") for i in range(count)]
    items += [smd("MP", sx * mx, ym, mw, mh, shape="rect") for sx in (-1, 1)]
    items += [rect(-bw / 2, yr, bw / 2, yf, "F.Fab", FAB_W),
              poly([(-a / 2 - 0.4, yr), (-a / 2 + 0.4, yr), (-a / 2, yr + 0.6)], "F.Fab", FAB_W)]
    s, xb = SILK_GAP, bw / 2 + SILK_GAP
    pad_l, mp_in, mp_top = -a / 2 - sw / 2, mx - mw / 2, ym - mh / 2
    for sx in (-1, 1):
        items += [line(sx * xb, yr - s, sx * (-pad_l + 0.35), yr - s, "F.SilkS", SILK_W),
                  line(sx * xb, yr - s, sx * xb, mp_top - 0.3, "F.SilkS", SILK_W)]
    items += [line(-(mp_in - 0.3), yf + s, mp_in - 0.3, yf + s, "F.SilkS", SILK_W),
              poly([(-a / 2, ys - sl / 2 - 0.25), (-a / 2 - 0.3, ys - sl / 2 - 0.75), (-a / 2 + 0.3, ys - sl / 2 - 0.75)], "F.SilkS", SILK_W, fill=True),
              courtyard(-(mx + mw / 2), ys - sl / 2, mx + mw / 2, max(yf, ym + mh / 2))]
    write_footprint(name, "Hirose FH28D-50S-0.5SH FPC connector, 50 pins, 0.5 mm pitch, bottom contact, flip lock; FPC enters on the mounting-pad side (https://www.hirose.com/product/series/FH28)",
                    "connector Hirose FH28 FPC FFC 50 0.5mm", "smd", ys - 2.0, yf + 1.5, items)
    parts = [box(-bw / 2, yr, bw / 2, yf, 0, height)]
    parts += [box(-a / 2 + pitch * i - 0.1, ys - sl / 2 + 0.3, -a / 2 + pitch * i + 0.1, yr, 0, 0.15) for i in range(count)]
    parts += [box(sx * mx - mw / 2 + 0.2, ym - mh / 2 + 0.2, sx * mx + mw / 2 - 0.2, ym + mh / 2 - 0.2, 0, 0.8) for sx in (-1, 1)]
    write_step(name, parts)


def bourns_pec11r_4xxxf_s(shaft=20.0, flat=10.0):
    """Bourns PEC11R-4xxxF-Sxxxx encoder with switch, pins rear facing (shaft perpendicular to the board); datasheet REV. 04/26 p. 2-3."""
    name = "RotaryEncoder_Bourns_PEC11R-4xxxF-Sxxxx_RearFacing"
    ax, ay = 7.5, 2.5                            # shaft axis: 7.5 from the A-C-B row, 7.0 to the switch row
    drill, pad = 1.1, 1.9                        # holes 1.0 +0.1/-0
    slot = (2.7, 1.9)                            # mounting slots 2.6 +0.2/-0 x 1.8 +0.2/-0 at 13.2 apart
    mp = (slot[0] + 0.8, slot[1] + 0.8)
    bx, by, bz = 13.4, 12.5, 6.5                 # body (rows direction x across), height to the mounting surface
    items = [tht("A", 0, 0, pad, pad, drill, "rect"), tht("C", 0, 2.5, pad, pad, drill), tht("B", 0, 5, pad, pad, drill),
             tht("S1", ax + 7.0, 5, pad, pad, drill), tht("S2", ax + 7.0, 0, pad, pad, drill),
             tht("MP", ax, ay - 6.6, mp[0], mp[1], slot, "oval"), tht("MP", ax, ay + 6.6, mp[0], mp[1], slot, "oval")]
    x1, x2, y1, y2 = ax - bx / 2, ax + bx / 2, ay - by / 2, ay + by / 2
    items += [rect(x1, y1, x2, y2, "F.Fab", FAB_W), circle(ax, ay, 3.0, "F.Fab", FAB_W), circle(ax, ay, 3.5, "F.Fab", FAB_W)]
    s, gap = SILK_GAP, pad / 2 + 0.3
    for x in (x1 - s, x2 + s):
        items += [line(x, y1 - s, x, -gap, "F.SilkS", SILK_W), line(x, 5 + gap, x, y2 + s, "F.SilkS", SILK_W)]
    for y in (y1 - s, y2 + s):
        items += [line(x1 - s, y, ax - mp[0] / 2 - 0.3, y, "F.SilkS", SILK_W), line(ax + mp[0] / 2 + 0.3, y, x2 + s, y, "F.SilkS", SILK_W)]
    items.append(courtyard(-pad / 2, ay - 6.6 - mp[1] / 2, ax + 7.0 + pad / 2, ay + 6.6 + mp[1] / 2))
    write_footprint(name, "Bourns PEC11R-4xxxF-Sxxxx rotary encoder with push switch, rear-facing pins, shaft perpendicular to the board (https://www.bourns.com/docs/product-datasheets/pec11r.pdf)",
                    "rotary encoder Bourns PEC11R switch", "through_hole", y1 - 1.8, y2 + 2.8, items)
    top = bz + 7.0                               # bushing M7 x 0.75, LB = 7
    d_cut = box(ax - 3 + 4.5, ay - 5, ax + 5, ay + 5, bz + shaft - flat, bz + shaft)  # flatted shaft: 4.5 across the flat
    parts = [box(x1, y1, x2, y2, 0, bz), cyl(ax, ay, 3.5, bz, top),
             cyl(ax, ay, 3.0, top, bz + shaft).cut(d_cut)]
    for x, y in ((0, 0), (0, 2.5), (0, 5), (ax + 7, 0), (ax + 7, 5)):
        parts.append(box(x - 0.4, y - 0.15, x + 0.4, y + 0.15, -3.7, 0))
    for sy in (-1, 1):
        parts.append(box(ax - 1.0, ay + sy * 6.6 - 0.25, ax + 1.0, ay + sy * 6.6 + 0.25, -3.0, 0))
    write_step(name, parts)


def note(x, y, txt, layer="F.Fab"):
    """A small text note on a drawing layer."""
    return f'(fp_text user "{txt}" (at {n(x)} {n(y)} 0) (layer "{layer}") (effects (font (size 1 1) (thickness 0.15))))'


def focus_e35rm():
    """Focus LCDs E35RM-I-XS800-N 3.5" display, a placement outline only (no pads); outline drawing p. 4 (rev 1.0, 2020-09-17).

    Origin at the module centre, glass up, back of the module at z = 0: set the 3D offset Z to its height above the board.
    """
    name = "Display_FocusLCDs_E35RM-I-XS800-N_Outline"
    w, h, t = 55.5, 84.96, 2.5                   # backlight outline (BL) and total thickness
    bz = (-w / 2 + 2.06, -h / 2 + 1.76, w / 2 - 2.08, -h / 2 + 1.76 + 75.84)  # upper bezel 51.36 x 75.84
    pol = (-w / 2 + 2.36, -h / 2 + 2.06, w / 2 - 2.38, -h / 2 + 2.06 + 75.24)  # polariser 50.76 x 75.24
    aa = (-w / 2 + 3.26, -h / 2 + 2.96, w / 2 - 3.28, -h / 2 + 2.96 + 73.44)   # active area 48.96 x 73.44
    tail_x = (w / 2 - 15.76 - 25.5, w / 2 - 15.76)  # FPC tail 25.5 wide, 15.76 from the right edge (front view)
    wide_x, wide_l = (-w / 2 + 4.0, w / 2 - 6.3), 15.6  # wide FPC part (backlight components), measured off the drawing
    fpc_len, bent_end, bulge = 41.84, 39.86, 0.8  # flat length; folded: end 39.86 above the bottom edge, bend 0.8 max out
    end = h / 2 - bent_end if DISPLAY_FPC_FOLDED else h / 2 + fpc_len  # FPC end; the 3.5 mm contact area starts there
    contacts = (end, end + 3.5) if DISPLAY_FPC_FOLDED else (end - 3.5, end)
    pin1_x = tail_x[1] - 0.5                     # pin 1 at the right in the front view, 0.5 from the edge; folding keeps x
    items = [rect(-w / 2, -h / 2, w / 2, h / 2, "F.Fab", FAB_W), rect(*aa, "F.Fab", FAB_W), rect(*bz, "Dwgs.User", FAB_W),
             note(0, (aa[1] + aa[3]) / 2, "E35RM active area 48.96 x 73.44"),
             rect(tail_x[0], contacts[0], tail_x[1], contacts[1], "F.Fab", FAB_W),
             note((tail_x[0] + tail_x[1]) / 2, contacts[1] + 2, "FPC contacts (pin 1 right, facing down)" if DISPLAY_FPC_FOLDED else "FPC contacts (facing up)"),
             circle(pin1_x, sum(contacts) / 2, 0.4, "F.Fab", FAB_W, fill=True)]
    write_footprint(name, "Focus LCDs E35RM-I-XS800-N 3.5in 320x480 IPS display, placement outline and 3D model, no pads (https://focuslcds.com)",
                    "display TFT 3.5 ST7796S Focus LCDs outline", "board_only exclude_from_pos_files exclude_from_bom allow_missing_courtyard",
                    -h / 2 - 2, -h / 2 - 4, items)
    parts = [box(-w / 2, -h / 2, w / 2, h / 2, 0, t - 0.2), box(*pol, t - 0.2, t)]
    if DISPLAY_FPC_FOLDED:
        parts += [box(tail_x[0], end, tail_x[1], h / 2 - wide_l, -0.3, 0),       # tail under the module, 0.3 with stiffener
                  box(wide_x[0], h / 2 - wide_l, wide_x[1], h / 2, -1.2, 0),         # wide part, 1.2 max components
                  box(wide_x[0], h / 2, wide_x[1], h / 2 + bulge, -1.2, t - 0.2)]       # the bend
    else:
        parts += [box(wide_x[0], h / 2, wide_x[1], h / 2 + wide_l, 0, 1.2), box(tail_x[0], h / 2 + wide_l, tail_x[1], end, 0, 0.3)]
    write_step(name, parts)


def wire_pads_jack_ts():
    """Two wire pads for a panel-mount mono jack (tip, sleeve): 2.54 mm pitch, 1.0 mm holes for 24-26 AWG wire."""
    name = "Jack_WirePads_TS_P2.54mm"
    pad, hole, pitch = 1.8, 1.0, 2.54
    items = [tht("T", 0, 0, pad, pad, hole, "rect"), tht("S", pitch, 0, pad, pad, hole),
             note(0, 2.3, "T", "F.SilkS"), note(pitch, 2.3, "S", "F.SilkS"),
             courtyard(-pad / 2 - CRT_CLEAR, -pad / 2 - CRT_CLEAR, pitch + pad / 2 + CRT_CLEAR, pad / 2 + CRT_CLEAR)]
    write_footprint(name, "Wire pads for a panel-mount mono jack: T = tip, S = sleeve; 2.54 mm pitch, 1.0 mm holes",
                    "jack wire pads tip sleeve", "through_hole", -2.2, 4.0, items)
    write_step(name, [cyl(x, 0, 0.6, -0.5, 4.0) for x in (0, pitch)])   # wire ends, soldered from the top


# ---------- models for stock footprints that the KiCad 3D library lacks (kicad-packages3D, 2026-12) ----------

def neutrik_nmj(name, pins):
    """Neutrik NMJ4HCD2 / NMJ6HCD2 6.35 mm PCB jack, rough; sizes measured on Neutrik's STEP model d-nmj4hcd2.stp (2017)."""
    ay, az = 8.115, 8.14                         # plug axis: footprint y, height above the board
    ring = cq.Workplane("YZ").circle(5.7).circle(4.15).extrude(3.0).translate((16.7, -ay, az))  # nose 11.4 / 8.3, 3 mm long
    bore = cq.Workplane("YZ").circle(3.3).extrude(-18).translate((16.7, -ay, az))
    parts = [box(-3.91, -0.985, 16.7, 17.215, 0, 15.67).cut(bore), ring, box(-6.83, 3.765, -3.91, 12.465, 3.92, 12.36)]
    parts += [cyl(x, y, 0.6, -4.0, 0.5) for x, y in pins]
    write_step(name, parts)


def omron_b3f_40xx():
    """Omron B3F-40xx 12 x 12 mm tactile switch, rough: body 12 x 12 x 3.5, plunger to 7.3 mm (B3F catalogue)."""
    parts = [box(0.25, -3.5, 12.25, 8.5, 0, 3.5), cyl(6.25, 2.5, 3.4, 3.5, 7.3)]
    parts += [box(x - 0.5, y - 0.2, x + 0.5, y + 0.2, -3.5, 0.5) for x in (0, 12.5) for y in (0, 5)]
    write_step("SW_SPST_Omron_B3F-40xx", parts)


def xkb_ts_1187a():
    """XKB TS-1187A 5.1 x 5.1 x 1.5 mm SMD tactile switch, rough (TS-1187A drawing)."""
    parts = [box(-2.55, -2.55, 2.55, 2.55, 0, 1.0), cyl(0, 0, 1.0, 1.0, 1.5)]
    parts += [box(sx * 3.4, y - 0.35, sx * 2.55, y + 0.35, 0, 0.2) for sx in (-1, 1) for y in (-1.875, 1.875)]
    write_step("SW_Push_1P1T_XKB_TS-1187A", parts)


def fuse_1812():
    """1812 (4532 metric) SMD fuse, rough: 4.5 x 3.2 x 1.2 mm with end terminals."""
    write_step("Fuse_1812_4532Metric", [box(-1.6, -1.6, 1.6, 1.6, 0, 1.2), box(-2.25, -1.6, -1.6, 1.6, 0, 1.2), box(1.6, -1.6, 2.25, 1.6, 0, 1.2)])


def logo():
    """The SPĪDOLA lettering as silkscreen polygons; a hole in a letter is joined to its outline by a zero-width cut."""
    ordered = lambda wire: [(p.x, -p.y) for e in wire.Edges() for p in e.positions([i / 8 for i in range(8)] if e.geomType() != "LINE" else [0])]
    faces = cq.Workplane().text("SPĪDOLA", 10, 1, fontPath=str(LOGO_FONT)).faces("<Z").vals()
    box = cq.Compound.makeCompound(faces).BoundingBox()
    k, cx, cy = LOGO_W / box.xlen, box.center.x, -box.center.y
    items = []
    for f in faces:
        ring = ordered(f.outerWire())
        for hole in map(ordered, f.innerWires()):
            i, j = min(((i, j) for i in range(len(ring)) for j in range(len(hole))), key=lambda t: math.dist(ring[t[0]], hole[t[1]]))
            ring = ring[:i + 1] + hole[j:] + hole[:j + 1] + ring[i:]
        items.append(poly([((x - cx) * k, (y - cy) * k) for x, y in ring], "F.SilkS", 0, True))
    write_footprint("Logo_Spidola", "SPIDOLA lettering, silkscreen only", "logo", "board_only exclude_from_pos_files exclude_from_bom allow_missing_courtyard", 0, 0, items, part=False)


# ---------- symbol ----------

def pin(kind, x, y, rot, name, num, hide=False):
    """One symbol pin, 2.54 mm long."""
    h = " (hide yes)" if hide else ""
    f = "(effects (font (size 1.27 1.27)))"
    return f'(pin {kind} line (at {n(x)} {n(y)} {rot}) (length 2.54){h} (name "{name}" {f}) (number "{num}" {f}))'


def sym_prop(key, val, x, y, hide=False, justify=""):
    """A symbol property."""
    h = " (hide yes)" if hide else ""
    j = f" (justify {justify})" if justify else ""
    return f'(property "{key}" "{val}" (at {n(x)} {n(y)} 0){h} (effects (font (size 1.27 1.27)){j}))'


def tac5242_symbol():
    """TAC5242 symbol: digital pins left, analogue right, supplies top, VSS (A1-A4, pad 25) stacked at the bottom; datasheet p. 4-5."""
    g = 2.54
    left = [("BCLK", 2, "bidirectional"), ("FSYNC", 3, "bidirectional"), ("DIN", 5, "input"), ("DOUT", 4, "output"), None,
            ("MD0", 13, "input"), ("MD1", 7, "input"), ("MD2", 8, "input"), ("MD3", 9, "input"), ("MD4", 10, "input"),
            ("MD5", 12, "input"), None, ("GPO", 11, "output")]
    right = [("IN1P", 15, "input"), ("IN1M", 16, "input"), ("IN2P", 17, "input"), ("IN2M", 18, "input"), None,
             ("OUT1P", 20, "output"), ("OUT1M", 19, "output"), ("OUT2P", 21, "output"), ("OUT2M", 22, "output"), None,
             ("MICBIAS", 14, "power_out"), ("VREF", 24, "passive"), ("DREG", 1, "power_out")]
    top = 6 * g
    pins = []
    for i, p in enumerate(left):
        if p:
            pins.append(pin(p[2], -5 * g, top - i * g, 0, p[0], p[1]))
    for i, p in enumerate(right):
        if p:
            pins.append(pin(p[2], 5 * g, top - i * g, 180, p[0], p[1]))
    pins += [pin("power_in", -g, top + 3 * g, 270, "AVDD", 23), pin("power_in", g, top + 3 * g, 270, "IOVDD", 6)]
    bottom = top - 15 * g
    for k, num in enumerate(("25", "A1", "A2", "A3", "A4")):
        pins.append(pin("power_in" if k == 0 else "passive", 0, bottom, 90, "VSS", num, hide=k > 0))
    body = f"(rectangle (start {n(-4 * g)} {n(top + 2 * g)}) (end {n(4 * g)} {n(bottom + g)}) (stroke (width 0.254) (type default)) (fill (type background)))"
    props = [sym_prop("Reference", "U", -4 * g, top + 4 * g, justify="left"), sym_prop("Value", "TAC5242", 4 * g, top + 4 * g, justify="right"),
             sym_prop("Footprint", "Spidola:TI_RGE0024R_VQFN-24-1EP_4x4mm_P0.5mm_EP2.1x2.1mm", 0, bottom - 2 * g, hide=True),
             sym_prop("Datasheet", "https://www.ti.com/lit/ds/symlink/tac5242.pdf", 0, bottom - 3 * g, hide=True),
             sym_prop("Description", "Stereo audio codec, 24-bit ADC and DAC, I2S/TDM, controller or target, VQFN-24", 0, 0, hide=True),
             sym_prop("LCSC", "C47122155", 0, 0, hide=True), sym_prop("MPN", "TAC5242IRGER", 0, 0, hide=True),
             sym_prop("ki_keywords", "audio codec ADC DAC I2S TDM", 0, 0, hide=True), sym_prop("ki_fp_filters", "*RGE0024R*", 0, 0, hide=True)]
    return "\n".join([
        '(symbol "TAC5242" (exclude_from_sim no) (in_bom yes) (on_board yes)', *props,
        f'(symbol "TAC5242_0_1" {body})', '(symbol "TAC5242_1_1"', *pins, ")", "(embedded_fonts no)", ")"])


def write_symbols():
    """Write the project symbol library."""
    text = f'(kicad_symbol_lib (version {SYM_VERSION}) (generator "spidola_kicad_parts") (generator_version "10.0")\n{tac5242_symbol()}\n)\n'
    (LIB / "Spidola.kicad_sym").write_text(text)


if __name__ == "__main__":
    PRETTY.mkdir(exist_ok=True)
    SHAPES.mkdir(exist_ok=True)
    write_symbols()
    tac5242_rge0024r()
    cliff_fc68148()
    hirose_fh28d_50s()
    bourns_pec11r_4xxxf_s()
    focus_e35rm()
    wire_pads_jack_ts()
    neutrik_nmj("Jack_6.35mm_Neutrik_NMJ4HCD2_Horizontal", [(0, 0), (12.7, 0), (0, 16.23), (12.7, 16.23)])
    neutrik_nmj("Jack_6.35mm_Neutrik_NMJ6HCD2_Horizontal", [(x, y) for x in (0, 6.35, 12.7) for y in (0, 16.23)])
    omron_b3f_40xx()
    xkb_ts_1187a()
    fuse_1812()
    logo()
    for f in sorted(SHAPES.glob("*.step")) + [LIB / "Spidola.kicad_sym"]:
        print(f"{f.relative_to(ROOT)}: {f.stat().st_size / 1024:.0f} KiB")
