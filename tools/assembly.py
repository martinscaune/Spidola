# SPDX-License-Identifier: GPL-3.0-or-later
"""3D model of the whole pedal: the board from KiCad, the Hammond 1590XX and the panel hardware; renders and the web model.

Run: .venv/bin/python tools/assembly.py   (about 13 s). Needs kicad-cli 10 and KiCad's 3D library (kicad-packages3d);
set KICAD_CLI to change the command and KICAD3D to point at another 3D library folder.
Writes mechanical/parts/<part>.step (the hand-made parts, rough), docs/figures/mechanical/assembly-*.png and, not in git,
mechanical/build/Spidola_V1.glb (the board) and mechanical/viewer/spidola.glb (all parts as named groups, for viewer/index.html
and any glTF viewer).
Frame of the CAD parts: x = panel x, y = -panel y, z up, z = 0 on the lid top (panel = mm from the lid's top-left corner).
"""
import json
import math
import os
import re
import shlex
import struct
import subprocess
from pathlib import Path

import cadquery as cq
import numpy as np
import vtk
from vtk.util.numpy_support import numpy_to_vtk, numpy_to_vtkIdTypeArray, vtk_to_numpy

ROOT = Path(__file__).resolve().parent.parent
HW = ROOT / "hardware"
BUILD = ROOT / "mechanical" / "build"
PARTS = ROOT / "mechanical" / "parts"
FIGS = ROOT / "docs" / "figures" / "mechanical"
WEB_MODEL = ROOT / "mechanical" / "viewer" / "spidola.glb"
TEMPLATE = ROOT / "mechanical" / "design" / "top-panel-template.svg"   # the one source of the top-face holes
KICAD_CLI = shlex.split(os.environ.get("KICAD_CLI", "kicad-cli"))

CX, CY = 72.5, 60.5        # panel position of the enclosure centre
W, D, H = 145.2, 121.2, 39.3     # mm: outside size at the open edge, and height (Hammond 1590XX drawing, as all sizes below)
BODY_H, TOP = 35.2, 2.25   # mm: height of the box without its cover; closed-face thickness
IN_TOP, IN_OPEN = (139.0, 115.0), (140.7, 116.7)   # mm: inside size at the closed face and at the open edge (draft)
LEAN = 0.95                # mm: how far the outside leans in at the closed face, measured on the drawing
CORNER_R = 5.1             # mm: outside corner radius at the open edge, measured on the drawing
POST, POST_R = 5.0, 5.4    # mm: cover-screw posts, centre from the outside and radius at the closed face (4.5 at the open edge)
COVER_WEB, LIP = 2.0, 1.5  # mm: cover thickness inside its rim; height of the lip that enters the box
TOL = 0.1                  # mm: manufacturing tolerance, added per side to every tight fit (the template's holes include it)
GAP = 8.5 + TOL            # mm: board top to lid inside: display glass height (6 mm FPC fold + 2.5 mm module); leaves 5.6 mm encoder thread
BOARD_T = 1.6              # mm
ZB = -(TOP + GAP + BOARD_T)   # board bottom
NMJ_AXIS, DC_AXIS, USB_AXIS = 8.14, 6.4, 1.73   # mm below the board: Neutrik STEP model, Cliff drawing, GCT drawing
SIDE_JACK_Y = 52.0         # panel y of IN (right wall) and OUT (left wall): between the encoder pins and the button pins
SIDE_JACK_Z = -23.2        # mm: middle of the space between the board and the cover lip (the jack flange is 19 mm)
SUPPORTS = [(9, 87), (136, 87), (130, 10.5)]   # H1-H3
FRAME_PLAY = 0.1 + TOL     # mm: between the support frame and the inside walls, per side
FRAME_T, BOSS_R = 3.0, 5.0       # mm: support frame thickness; boss radius (2.7 mm of plastic around the insert)
INSERT_R, INSERT_DEPTH = 2.0, 6.7   # mm: hole for an M3 x 5.7 heat-set insert (4.6 mm outside), 1 mm deeper than the insert
USB_HOLE = (13.0, 7.0)     # mm: USB-C wall opening, so that the largest allowed plug body (12.35 x 6.5 mm) goes in
SEAL = (81.45, 108.6, -26.3, -9.3)   # mm: outline of the printed port seal, panel x and z; its left edge touches the EXP jack
SEAL_USB, SEAL_DC, SEAL_BACK = 1.7, 3.25, 4.1   # panel y of its visible faces and its back (board edge: 4.2). USB: 1.5 mm in front of the connector,
                           # a plug body stays 1.85 mm away (GCT drawing); DC: level with the jack, so that the plug seats fully
ENC_LEN, KNOB_D, KNOB_H = 26.5, 15.0, 14.0   # mm: PEC11R shaft end above the board; knob size
B3F_H = 7.3                # mm: B3F-40xx plunger top above the board
LED_H = 1.1                # mm: 0805 LED top above the board
COLOURS = {"case": (0.78, 0.16, 0.12), "knob": (0.08, 0.08, 0.08), "line": (0.96, 0.92, 0.86), "metal": (0.78, 0.78, 0.80),
           "frame": (0.16, 0.45, 0.75), "pipe": (1.0, 0.80, 0.25), "jack": (0.15, 0.15, 0.15)}
WIRE_PADS = {"J4", "J5", "SW8", "SW9"}   # bare pads for wires: KiCad's models show pin headers there
BARE = {"LCD1": (0.02, 0.03, 0.05), "SW3": (0.6, 0.6, 0.62), "SW4": (0.6, 0.6, 0.62), "SW5": (0.6, 0.6, 0.62)}   # own models have no colour: these, else black
PANEL_JACKS = {"J1", "J6", "J7", "J8"}   # through-hole connectors on the back wall


def cyl(x, py, r, z1, z2):
    """Vertical cylinder at a panel position."""
    return cq.Workplane().circle(r).extrude(z2 - z1).translate((x, -py, z1))


def ybar(x, z, r, py1, py2):
    """Cylinder along panel y (through the back wall)."""
    return cq.Workplane("XZ").circle(r).extrude(py2 - py1).translate((x, -py1, z))


def xbar(py, z, r, x1, x2):
    """Cylinder along x (through a side wall)."""
    return cq.Workplane("YZ").circle(r).extrude(x2 - x1).translate((x1, -py, z))


def box(x1, x2, py1, py2, z1, z2):
    """Box between panel coordinates."""
    return cq.Workplane().box(x2 - x1, py2 - py1, z2 - z1).translate(((x1 + x2) / 2, -(py1 + py2) / 2, (z1 + z2) / 2))


def hexnut(x, py, across, z1, z2, hole):
    """Hex nut on a vertical axis."""
    return cq.Workplane().polygon(6, across * 2 / 3 ** 0.5).circle(hole).extrude(z2 - z1).translate((x, -py, z1))


def panel_holes():
    """Top-face holes from the panel template: (cx, cy, r, slot length) and the screen window (x, y, w, h, rx)."""
    svg = TEMPLATE.read_text()
    cut = svg[svg.index('id="GUIDE_cut_away"'):svg.index('id="GUIDE_hidden_under_hardware"')]
    holes = [(*map(float, m), 0.0) for m in re.findall(r'<circle cx="([\d.]+)" cy="([\d.]+)" r="([\d.]+)"', cut)]
    win, *slots = [tuple(map(float, m)) for m in
                   re.findall(r'<rect x="([\d.]+)" y="([\d.]+)" width="([\d.]+)" height="([\d.]+)" rx="([\d.]+)"', cut)]
    return holes + [(x + r, y + r, r, h - w) for x, y, w, h, r in slots], win


def footprints(board):
    """Reference -> list of (pad number, panel x, panel y) from a board file (pads rotate with the footprint)."""
    text = (HW / board / f"{board}.kicad_pcb").read_text()
    out = {}
    for block in text.split("\n\t(footprint ")[1:]:
        ref = re.search(r'\(property "Reference" "([^"]+)"', block).group(1)
        at = re.search(r'^\s*\(at ([-\d.]+) ([-\d.]+)(?: ([-\d.]+))?\)', block, re.M).groups()
        x0, y0, t = float(at[0]) - 100, float(at[1]) - 50, math.radians(float(at[2] or 0))
        pads = []
        for num, lx, ly in re.findall(r'\(pad "([^"]*)" \w+ \w+\s*\(at ([-\d.]+) ([-\d.]+)', block):
            lx, ly = float(lx), float(ly)
            pads.append((num, x0 + lx * math.cos(t) + ly * math.sin(t), y0 - lx * math.sin(t) + ly * math.cos(t)))
        out[ref] = pads
    return out


def back_jacks():
    """Back-wall connectors: name -> (panel x of the axis, z of the axis, hole radius)."""
    fp = footprints("Spidola_V1")
    mean = lambda pads: sum(p[1] for p in pads) / len(pads)
    return {"RETURN": (mean(fp["J7"]), ZB - NMJ_AXIS, 6.0 + TOL), "SEND": (mean(fp["J6"]), ZB - NMJ_AXIS, 6.0 + TOL),
            "EXP": (mean(fp["J8"]), ZB - NMJ_AXIS, 6.0 + TOL), "USB": (mean(fp["J2"]), ZB - USB_AXIS, None),
            "DC": (mean([p for p in fp["J1"] if p[0] in "13"]), ZB - DC_AXIS, 6.0 + TOL)}


def taper(w1, d1, r1, w2, d2, r2, z1, z2):
    """Block with rounded corners, w1 x d1 at z1 and w2 x d2 at z2, centred on the enclosure."""
    s1, s2 = (cq.Sketch().rect(w, d).vertices().fillet(r) for w, d, r in ((w1, d1, r1), (w2, d2, r2)))
    return cq.Workplane().placeSketch(s1, s2.moved(cq.Location(cq.Vector(0, 0, z2 - z1)))).loft().translate((CX, -CY, z1))


def posts(r, z1, z2, lean=0.0):
    """The four cover-screw posts from z1 up to z2, radius r at z2, filled out to the corners; lean = draft angle in degrees."""
    q = r * 0.5 ** 0.5
    p = (cq.Workplane().moveTo(-2, -2).lineTo(r, -2).lineTo(r, 0).threePointArc((q, q), (0, r)).lineTo(-2, r).close()
         .extrude(z2 - z1, taper=lean).mirror("XY").translate((POST - CX, POST - CY, z2)))
    p = p.union(p.mirror("YZ"))
    return p.union(p.mirror("XZ")).translate((CX, -CY, 0))


def side_wall(z):
    """Panel x of the outside and the inside of the left wall at height z (the right wall is its mirror image)."""
    k = (-z - TOP) / (BODY_H - TOP)
    return CX - W / 2 + LEAN * (1 + z / BODY_H), CX - (IN_TOP[0] + (IN_OPEN[0] - IN_TOP[0]) * k) / 2


def cover_screws():
    """Panel positions of the four cover screws."""
    return [(CX + i * (W / 2 - POST), CY + j * (D / 2 - POST)) for i in (-1, 1) for j in (-1, 1)]


def enclosure(holes, win, jacks):
    """Hammond 1590XX box with drafted walls and screw posts, drilled; and its cover."""
    cavity = taper(*IN_OPEN, 2.9, *IN_TOP, 2.0, -BODY_H, -TOP).cut(posts(POST_R, -BODY_H, -TOP, 1.56))
    body = taper(W, D, CORNER_R, W - 2 * LEAN, D - 2 * LEAN, CORNER_R - LEAN, -BODY_H, 0).cut(cavity)
    x, y, w, h, rx = win
    body = body.cut(cq.Workplane().rect(w, h).extrude(-TOP - 1).edges("|Z").fillet(rx).translate((x + w / 2, -(y + h / 2), 0.5)))
    for cx, cy, r, slot in holes:
        body = body.cut(cyl(cx, cy, r, -TOP - 1, 1))
        if slot:
            body = body.cut(box(cx - r, cx + r, cy, cy + slot, -TOP - 1, 1)).cut(cyl(cx, cy + slot, r, -TOP - 1, 1))
    for name, (jx, jz, r) in jacks.items():   # the DC and USB-C openings let the plug's body in
        body = body.cut(ybar(jx, jz, r, -1, 8) if r else
                        cq.Workplane("XZ").rect(*USB_HOLE).extrude(9).edges("|Y").fillet(3.4).translate((jx, 1, jz)))
    for x1, x2 in ((-1, 8), (W - 8, W + 1)):
        body = body.cut(xbar(SIDE_JACK_Y, SIDE_JACK_Z, 5.0 + TOL, x1, x2))
    pocket = taper(137.07, 112.78, 1.5, 137.07, 112.78, 1.5, COVER_WEB - H, LIP - BODY_H).cut(posts(6.6, COVER_WEB - H, LIP - BODY_H))
    lip = taper(IN_OPEN[0] - 0.3, IN_OPEN[1] - 0.3, 2.7, IN_OPEN[0] - 0.3, IN_OPEN[1] - 0.3, 2.7, -BODY_H, LIP - BODY_H)
    cover = taper(W, D, CORNER_R, W, D, CORNER_R, -H, -BODY_H).union(lip.cut(posts(4.8, -BODY_H, LIP - BODY_H))).cut(pocket)
    for sx, sy in cover_screws():
        cover = cover.cut(cyl(sx, sy, 3.6, -H - 1, 2.2 - H)).cut(cyl(sx, sy, 1.9, -H - 1, -BODY_H + LIP))
    return body, cover


def support_frame():
    """3D-printed frame glued under the lid. Walls, corner posts and lid place it; its bosses take M3 heat-set inserts for the board (H1-H3)."""
    zb, z1, z2 = -TOP - GAP, -TOP - FRAME_T, -TOP
    w, d = IN_TOP[0] / 2 - FRAME_PLAY, IN_TOP[1] / 2 - FRAME_PLAY
    f = box(CX - w, CX + w, CY - d, CY + d, z1, z2).cut(posts(POST_R + 0.6, z1, z2))
    f = f.cut(box(0, 124.7, 0, 74, z1, z2)).cut(box(120, 135.7, 17, 74, z1, z2))   # display, encoders, buttons
    f = f.cut(box(22, 123, 84, 111, z1, z2)).cut(box(15, 130, 84, 101, z1, z2))   # footswitches and their LEDs
    for x in (22, 123):
        f = f.cut(cyl(x, 101, 10, z1, z2))
    f = f.clean()
    n = POST + POST_R + 0.6 - (CX - w)   # where the post cut-outs meet the walls
    notch = [(CX + i * (w - a), CY + j * (d - b)) for i, j in ((-1, 1), (1, 1), (1, -1)) for a, b in ((0, n), (n, 0))]
    for r, corners in ((8.0, [(15, 93.86), (130, 93.86)]), (6.0, [(135.7, 17), (135.7, 74), (15, 84), (130, 84)]),
                       (3.0, [(124.7, 17), (CX - w, 74)]), (1.5, [(124.7, CY - d)]), (1.0, notch)):   # no sharp corners or grooves
        for x, y in corners:
            f = f.edges(cq.selectors.BoxSelector((x - 0.1, -y - 0.1, z1 - 1), (x + 0.1, -y + 0.1, z2 + 1))).fillet(r)
    f = f.faces("<Z or >Z").edges().chamfer(0.6)   # the upper one clears the rounding between lid and walls
    room = f.faces("<Z").wires().toPending().extrude(-FRAME_T, combine=False)   # the outline, continued downwards
    for sx, sy in SUPPORTS:
        foot = cq.Workplane().circle(BOSS_R).workplane(offset=1.2).circle(BOSS_R + 1.2).loft().translate((sx, -sy, z1 - 1.2))
        f = f.union(cyl(sx, sy, BOSS_R, zb, z2 - 1).edges("<Z").chamfer(0.6)).union(foot.intersect(room))
    for sx, sy in SUPPORTS:
        f = f.cut(cyl(sx, sy, INSERT_R, zb, zb + INSERT_DEPTH).union(cyl(sx, sy, INSERT_R + 0.4, zb, zb + 0.4).edges(">Z").chamfer(0.39)))
    return f


def port_seal(jacks):
    """3D-printed plate between the back wall and the board edge: closes the wall openings around the USB-C and DC connectors."""
    x1, x2, z1, z2 = SEAL
    wall = [CY - (IN_TOP[1] + (IN_OPEN[1] - IN_TOP[1]) * (-z - TOP) / (BODY_H - TOP)) / 2 + FRAME_PLAY for z in (z1, z2)]
    f = (cq.Workplane("YZ").polyline([(-wall[0], z1), (-SEAL_BACK, z1), (-SEAL_BACK, z2), (-wall[1], z2)]).close()
         .extrude(x2 - x1).translate((x1, 0, 0)).edges("|Y").fillet(2.0))
    (ux, uz, _), (dx, dz, dr) = jacks["USB"], jacks["DC"]
    b = FRAME_PLAY
    slab = lambda w, h, r, y1, y2: cq.Workplane("XZ").rect(w, h).extrude(y2 - y1).edges("|Y").fillet(r).translate((ux, -y1, uz))
    f = f.union(slab(USB_HOLE[0] - 2 * b, USB_HOLE[1] - 2 * b, 3.2, SEAL_USB, 2.9).edges(">Y").chamfer(0.3))   # fills the USB-C opening
    f = f.cut(slab(8.94 + 2 * b, 3.16 + 2 * b, 1.5, 0, 9))      # slot: USB4105 shell, GCT drawing
    f = f.cut(ybar(dx, dz, dr + 0.2, 0, SEAL_DC))
    return f.cut(box(dx - 4.5 - b, dx + 4.5 + b, 0, 9, dz + DC_AXIS - 11.0 - b, dz + DC_AXIS + b))   # DC jack body: 9 x 11 mm, Cliff drawing


def hardware(holes, jacks):
    """Panel hardware, rough: (assembly group, colour) -> shapes."""
    parts = {}
    add = lambda group, colour, *shapes: parts.setdefault((group, colour), []).extend(shapes)
    for cx, cy, r, _ in holes:
        if r < 3:            # LED hole: light pipe from the LED to 0.8 mm above the lid
            add("pipes", "pipe", cyl(cx, cy, 1.5, ZB + BOARD_T + LED_H + 0.1, -TOP), cyl(cx, cy, r - 2 * TOL, -TOP, 0.8))
        elif r < 4:          # encoder: nut, washer, knob with a line
            add("nuts", "metal", hexnut(cx, cy, 9.5, 0.5, 2.5, 3.5), cyl(cx, cy, 7.0, 0, 0.5).cut(cyl(cx, cy, 3.6, -1, 1)))
            top = ZB + BOARD_T + ENC_LEN + 1.0
            add("knobs", "knob", cyl(cx, cy, KNOB_D / 2, top - KNOB_H, top).edges(">Z").fillet(1.2).cut(cyl(cx, cy, 3.0, 0, top - 1.0)))
            add("knobs", "line", box(cx - 0.6, cx + 0.6, cy - KNOB_D / 2 + 1.5, cy - 2.0, top - 0.3, top + 0.05))
        elif r < 6.25:       # footswitch: washer and nut above; bushing with plunger, inner nut, body and lugs below
            add("switchnuts", "metal", cyl(cx, cy, 9.0, 0, 0.8).cut(cyl(cx, cy, 6.0, -1, 1)), hexnut(cx, cy, 16.0, 0.8, 3.3, 6.0))
            add("switches", "metal", cyl(cx, cy, 6.0, -10, 4.0), cyl(cx, cy, 5.0, 4.0, 9.0).edges(">Z").fillet(2.0),
                hexnut(cx, cy, 16.0, -TOP - 2.5, -TOP, 6.0),
                *[box(cx + dx - 0.6, cx + dx + 0.6, cy - 1.5, cy + 1.5, -31, -27) for dx in (-5, 0, 5)])
            add("switches", "jack", box(cx - 8.5, cx + 8.5, cy - 8.5, cy + 8.5, -27, -10))
        else:                # tact button: plain cap, pressed onto the plunger from outside
            add("caps", "knob", cyl(cx, cy, r - 0.35, ZB + BOARD_T + B3F_H, 1.5).edges(">Z").fillet(0.8))
    add("frame", "frame", support_frame())
    add("seal", "jack", port_seal(jacks))
    for sx, sy in SUPPORTS:   # M3 x 6 screws from below, into brass inserts
        add("screws", "metal", cyl(sx, sy, 2.75, ZB - 2.0, ZB), cyl(sx, sy, 1.45, ZB, ZB + 4.0))
    for sx, sy in cover_screws():   # 6-32 screws
        add("coverscrews", "metal", cyl(sx, sy, 3.4, 0.1 - H, 2.1 - H).cut(box(sx - 3, sx + 3, sy - 0.4, sy + 0.4, -H, 0.9 - H)),
            cyl(sx, sy, 1.7, 2.1 - H, 12.0 - H))
    for name, (jx, jz, r) in jacks.items():   # Neutrik chrome ferrules, screwed in from outside
        if name in ("RETURN", "SEND", "EXP"):
            add("ferrules", "metal", ybar(jx, jz, 7.0, -1.4, 0.2).cut(ybar(jx, jz, 3.4, -2, 1)))
    out, inn = side_wall(SIDE_JACK_Z)
    y, z = SIDE_JACK_Y, SIDE_JACK_Z           # OUT jack, REAN NYS229 (sizes from its drawing); IN is its mirror image
    bush = xbar(y, z, 4.75, inn - 7.0, inn + 1.4).cut(xbar(y, z, 3.2, inn - 8, inn + 2))
    spring = box(inn + 3.0, inn + 25.0, y + 7.0, y + 9.5, z - 3.5, z + 3.5)   # tip spring, turned towards the footswitches
    flange = xbar(y, z, 9.5, inn + 1.4, inn + 3.0).cut(xbar(y, z, 3.2, inn, inn + 4))
    nut = cq.Workplane("YZ").polygon(6, 15.0).circle(4.8).extrude(2.5).translate((out - 3.0, -y, z))
    for side, turn in (("out", lambda s: s), ("in", lambda s: s.mirror("YZ", (CX, 0, 0)))):
        add(f"{side}jack", "metal", turn(bush), turn(spring))
        add(f"{side}jack", "jack", turn(flange))
        add(f"{side}nut", "metal", turn(nut))
    return parts


def kicad_glb(board):
    """Export a board with its 3D models as GLB (metres, y up, x = panel x, z = panel y)."""
    BUILD.mkdir(parents=True, exist_ok=True)
    out = BUILD / f"{board}.glb"
    extra = ["-D", f"KICAD10_3DMODEL_DIR={os.environ['KICAD3D']}"] if "KICAD3D" in os.environ else []
    subprocess.run(KICAD_CLI + ["pcb", "export", "glb", "-f", *extra, "--user-origin", "100x50mm", "--include-pads",
                                "--include-silkscreen", "--include-soldermask", "-o", str(out), str(HW / board / f"{board}.kicad_pcb")],
                   check=True, capture_output=True)
    return out


def board_meshes(path):
    """Board GLB as (assembly group, linear RGB, opacity, metallic, roughness) -> [vertices, normals, triangles], mm, y up."""
    raw = path.read_bytes()
    size = struct.unpack_from("<I", raw, 12)[0]
    doc, data = json.loads(raw[20:20 + size]), raw[28 + size:]
    out = {}

    def read(index):
        a = doc["accessors"][index]
        kind, width = {5126: ("<f4", 3), 5125: ("<u4", 1), 5123: ("<u2", 1)}[a["componentType"]]
        start = doc["bufferViews"][a["bufferView"]].get("byteOffset", 0) + a.get("byteOffset", 0)
        return np.frombuffer(data, kind, a["count"] * width, start).reshape(-1, 3)

    def walk(index, move, turn, group, ref=None):
        node = doc["nodes"][index]
        x, y, z, w = node.get("rotation", (0, 0, 0, 1))
        r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                      [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                      [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
        t = np.array(node.get("translation", (0, 0, 0)))
        move, turn = move + turn @ t, turn @ r
        name = node.get("name", "")
        if re.fullmatch(r"[A-Z]+\d+", name):
            if name in WIRE_PADS:
                return
            ref = name
            group = "display" if name == "LCD1" else "jacks" if name in PANEL_JACKS else "smd" if t[1] < 0 else "controls"
        for p in doc["meshes"][node["mesh"]]["primitives"] if "mesh" in node else ():
            mat = doc["materials"][p["material"]]["pbrMetallicRoughness"] if "material" in p else {"baseColorFactor": (*BARE.get(ref, (0.03, 0.03, 0.03)), 1.0)}
            key = (group, *(round(v, 2) for v in (*mat["baseColorFactor"], mat.get("metallicFactor", 0.0), mat.get("roughnessFactor", 0.5))))
            v, n, f = read(p["attributes"]["POSITION"]), read(p["attributes"]["NORMAL"]), read(p["indices"])
            out.setdefault(key, []).append(((v @ turn.T + move) * 1000 + (0, ZB, 0), n @ turn.T, f))
        for child in node.get("children", ()):
            walk(child, move, turn, group, ref)

    for index in doc["scenes"][0]["nodes"]:
        walk(index, np.zeros(3), np.eye(3), "pcb")
    return {k: joined(m) for k, m in out.items()}


def joined(meshes):
    """Several (vertices, normals, triangles) as one."""
    first = np.cumsum([0] + [len(v) for v, _, _ in meshes])
    return [np.vstack([v for v, _, _ in meshes]), np.vstack([n for _, n, _ in meshes]), np.vstack([f + o for (_, _, f), o in zip(meshes, first)])]


def cad_mesh(shapes):
    """Mesh cadquery parts in the glTF frame (y up, z = panel y)."""
    out = []
    for s in shapes:
        for v in s.vals():
            tri = vtk.vtkTriangleFilter()
            tri.SetInputData(v.toVtkPolyData(0.001, 0.12, True))
            tri.PassLinesOff()
            tri.PassVertsOff()
            tri.Update()
            pd = tri.GetOutput()
            xyz, nrm = (vtk_to_numpy(a)[:, [0, 2, 1]] * (1, 1, -1) for a in (pd.GetPoints().GetData(), pd.GetPointData().GetNormals()))
            out.append((xyz, nrm, vtk_to_numpy(pd.GetPolys().GetConnectivityArray()).reshape(-1, 3)))
    return joined(out)


def cad_material(colour):
    """Linear RGB, opacity, metallic and roughness of a CAD colour."""
    metal = colour == "metal"
    return (*COLOURS[colour], 0.7 if colour == "pipe" else 1.0, 0.3 if metal else 0.0, 0.3 if metal else 0.55)  # no environment map: full metallic renders black


def make_actor(mesh, material):
    """PBR actor for a mesh."""
    xyz, nrm, tri = mesh
    pd, pts, cells = vtk.vtkPolyData(), vtk.vtkPoints(), vtk.vtkCellArray()
    pts.SetData(numpy_to_vtk(xyz.astype("f4"), deep=1))
    cells.SetData(3, numpy_to_vtkIdTypeArray(tri.astype("i8").ravel(), deep=1))
    pd.SetPoints(pts)
    pd.SetPolys(cells)
    pd.GetPointData().SetNormals(numpy_to_vtk(nrm.astype("f4"), deep=1))
    m = vtk.vtkPolyDataMapper()
    m.SetInputData(pd)
    a = vtk.vtkActor()
    a.SetMapper(m)
    p = a.GetProperty()
    p.SetInterpolationToPBR()
    p.SetColor(*material[:3])
    p.SetOpacity(material[3])
    p.SetMetallic(material[4])
    p.SetRoughness(material[5])
    return a


def write_web_model(meshes, path):
    """Small GLB: one node per assembly group, 16-bit positions (0.005 mm steps) and 8-bit normals (KHR_mesh_quantization)."""
    doc = {"asset": {"version": "2.0"}, "extensionsUsed": ["KHR_mesh_quantization"], "extensionsRequired": ["KHR_mesh_quantization"],
           "scene": 0, "scenes": [{"nodes": []}], "nodes": [], "meshes": [], "materials": [], "accessors": [], "bufferViews": [], "buffers": []}
    data = bytearray()

    def store(array, count, kind, target, **more):
        doc["bufferViews"].append({"buffer": 0, "byteOffset": len(data), "byteLength": array.nbytes, "target": target, **more.pop("view", {})})
        data.extend(array.tobytes())
        data.extend(bytes(-len(data) % 4))
        doc["accessors"].append({"bufferView": len(doc["bufferViews"]) - 1, "count": count, **kind, **more})
        return len(doc["accessors"]) - 1

    for (group, *mat), (xyz, nrm, tri) in meshes.items():
        nodes = [n["name"] for n in doc["nodes"]]
        if group not in nodes:
            doc["scenes"][0]["nodes"].append(len(nodes))
            doc["nodes"].append({"name": group, "mesh": len(nodes), "scale": [0.005] * 3})
            doc["meshes"].append({"primitives": []})
            nodes.append(group)
        v = np.c_[np.round(xyz * 200), np.zeros(len(xyz)), np.round(nrm * 127)].astype("i2")
        v, back = np.unique(v, axis=0, return_inverse=True)
        tri = back.reshape(-1)[tri]
        tri = tri[(tri[:, 0] != tri[:, 1]) & (tri[:, 1] != tri[:, 2]) & (tri[:, 0] != tri[:, 2])]
        small = len(v) < 65536
        *rgba, metallic, rough = mat
        doc["materials"].append({"pbrMetallicRoughness": {"baseColorFactor": rgba, "metallicFactor": metallic, "roughnessFactor": rough},
                                 "doubleSided": True, **({"alphaMode": "BLEND"} if rgba[3] < 1 else {})})
        doc["meshes"][nodes.index(group)]["primitives"].append({"material": len(doc["materials"]) - 1, "attributes": {
            "POSITION": store(v[:, :4].copy(), len(v), {"componentType": 5122, "type": "VEC3"}, 34962, view={"byteStride": 8},
                              min=v[:, :3].min(0).tolist(), max=v[:, :3].max(0).tolist()),
            "NORMAL": store(np.c_[v[:, 4:], v[:, 3]].astype("i1"), len(v), {"componentType": 5120, "normalized": True, "type": "VEC3"},
                            34962, view={"byteStride": 4})},
            "indices": store(tri.astype("<u2" if small else "<u4"), tri.size, {"componentType": 5123 if small else 5125, "type": "SCALAR"}, 34963)})
    doc["buffers"].append({"byteLength": len(data)})
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(struct.pack("<4sIIII", b"glTF", 2, 28 + len(text) + len(data), len(text), 0x4E4F534A) + text
                     + struct.pack("<II", len(data), 0x004E4942) + data)


def render(actors, path, azimuth, elevation, zoom=1.0, size=(2400, 1600)):
    """Offscreen render of a set of actors to a PNG."""
    r = vtk.vtkRenderer()
    r.GradientBackgroundOn()
    r.SetBackground(0.86, 0.86, 0.86)
    r.SetBackground2(1, 1, 1)
    r.SetUseDepthPeeling(True)
    r.SetUseFXAA(True)
    for a in actors:
        r.AddActor(a)
    kit = vtk.vtkLightKit()
    kit.AddLightsToRenderer(r)
    rw = vtk.vtkRenderWindow()
    rw.SetOffScreenRendering(1)
    rw.SetSize(*size)
    rw.SetAlphaBitPlanes(1)
    rw.AddRenderer(r)
    c = r.GetActiveCamera()
    c.SetFocalPoint(CX, -18, CY)
    c.SetPosition(CX, -18, CY + 400)
    c.SetViewUp(0, 1, 0)
    c.Azimuth(azimuth)
    c.Elevation(elevation)
    c.OrthogonalizeViewUp()
    r.ResetCamera()
    c.Zoom(zoom)
    rw.Render()
    w = vtk.vtkWindowToImageFilter()
    w.SetInput(rw)
    png = vtk.vtkPNGWriter()
    png.SetFileName(str(path))
    png.SetInputConnection(w.GetOutputPort())
    png.Write()


def main():
    """Build the parts, export the board, write STEP parts, renders and the glTF scene."""
    holes, win = panel_holes()
    jacks = back_jacks()
    body, cover = enclosure(holes, win, jacks)
    parts = hardware(holes, jacks)
    PARTS.mkdir(parents=True, exist_ok=True)
    FIGS.mkdir(parents=True, exist_ok=True)
    cq.exporters.export(body, str(PARTS / "enclosure-1590XX-drilled.step"))
    cq.exporters.export(cover, str(PARTS / "enclosure-1590XX-base.step"))
    cq.exporters.export(parts["frame", "frame"][0], str(PARTS / "support-frame.step"))
    cq.exporters.export(parts["seal", "jack"][0], str(PARTS / "port-seal.step"))
    hw = cq.Assembly()
    for (group, colour), shapes in parts.items():
        for i, s in enumerate(shapes):
            hw.add(s, name=f"{group}_{colour}{i}", color=cq.Color(*COLOURS[colour]))
    hw.export(str(PARTS / "panel-hardware.step"))
    board = board_meshes(kicad_glb("Spidola_V1"))
    cad = {(g, c): cad_mesh(s) for (g, c), s in {("case", "case"): [body], ("cover", "case"): [cover], **parts}.items()}
    srgb = lambda m: (*(round(v ** 2.2, 4) for v in m[:3]), *m[3:])   # glTF colours are linear, the renders use them as they are
    write_web_model({**board, **{(g, *srgb(cad_material(c))): m for (g, c), m in cad.items()}}, WEB_MODEL)
    boards = [make_actor(m, k[1:]) for k, m in board.items()]
    actors = {k: make_actor(m, cad_material(k[1])) for k, m in cad.items()}
    case, plate = actors.pop(("case", "case")), actors.pop(("cover", "case"))
    inner = [a for k, a in actors.items() if k[0] != "coverscrews"]
    render([case, plate, *actors.values(), *boards], FIGS / "assembly-closed.png", -35, 30)
    render([case, plate, *actors.values(), *boards], FIGS / "assembly-back.png", 155, 18)
    case.GetProperty().SetOpacity(0.18)
    render([case, *inner, *boards], FIGS / "assembly-inside.png", 200, -40)
    render([*inner, *boards], FIGS / "assembly-internals.png", 150, 28)
    for f in sorted(PARTS.glob("*.step")) + sorted(FIGS.glob("assembly-*.png")) + [WEB_MODEL]:
        print(f"{f.relative_to(ROOT)}: {f.stat().st_size / 1024:.0f} KiB")


if __name__ == "__main__":
    main()
