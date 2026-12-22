# SPDX-License-Identifier: GPL-3.0-or-later
"""3D model of the whole pedal: the board (main and I/O parts) from KiCad, the Hammond 1590XX and the panel hardware; renders and a glTF.

Run: .venv/bin/python tools/assembly.py   (about 2 min). Needs kicad-cli 10 and KiCad's 3D library (kicad-packages3d);
set KICAD_CLI to change the command and KICAD3D to point at another 3D library folder.
Writes mechanical/parts/<part>.step (the hand-made parts, rough), docs/figures/mechanical/assembly-*.png and, not in git,
mechanical/build/ (board GLB and spidola-assembly.gltf for any glTF viewer).
Frame of the CAD parts: x = panel x, y = -panel y, z up, z = 0 on the lid top (panel = mm from the lid's top-left corner).
"""
import os
import re
import shlex
import subprocess
from pathlib import Path

import cadquery as cq
import vtk

ROOT = Path(__file__).resolve().parent.parent
HW = ROOT / "hardware"
BUILD = ROOT / "mechanical" / "build"
PARTS = ROOT / "mechanical" / "parts"
FIGS = ROOT / "docs" / "figures" / "mechanical"
TEMPLATE = ROOT / "mechanical" / "design" / "top-panel-template.svg"   # the one source of the top-face holes
KICAD_CLI = shlex.split(os.environ.get("KICAD_CLI", "kicad-cli"))

W, D, BODY_H, BASE = 145.0, 121.0, 36.5, 2.5   # mm: 1590XX outside 145 x 121 x 39 (body + base plate; split estimated)
TOP = 3.0                  # mm: closed-face thickness, estimate until the Hammond drawing (roadmap)
WALL_TOP, WALL_OPEN = 4.7, 2.2   # mm: wall at the closed face and at the open edge (draft), from the 1590J drawing ratio
CORNER_R = 7.0             # mm: outside corner radius, as in the panel template
GAP = 8.5                  # mm: board top to lid inside = display glass height (6 mm FPC fold + 2.5 mm module); leaves 5 mm encoder thread
BOARD_T = 1.6              # mm
ZB = -(TOP + GAP + BOARD_T)   # board bottom (main and I/O parts share one plane)
NMJ_AXIS, DC_AXIS, USB_AXIS = 8.14, 6.4, 1.63   # mm below the I/O part: Neutrik STEP model, Cliff drawing, USB4105 model
SIDE_JACK_Y = 42.0         # panel y of IN (right wall) and OUT (left wall), as JACK_Y in the board placement
SIDE_JACK_Z = ZB - NMJ_AXIS   # same height as the back jacks
SUPPORTS = [(9, 87), (136, 87), (136, 9)]   # H1-H3 on the main board
ENC_LEN, KNOB_D, KNOB_H = 26.5, 15.0, 14.0   # mm: PEC11R shaft end above the board; knob size
B3F_H = 7.3                # mm: B3F-40xx plunger top above the board
LED_H = 1.1                # mm: 0805 LED top above the board
COLOURS = {"case": (0.78, 0.16, 0.12), "knob": (0.08, 0.08, 0.08), "line": (0.96, 0.92, 0.86), "metal": (0.78, 0.78, 0.80),
           "nylon": (0.93, 0.92, 0.88), "pipe": (1.0, 0.45, 0.35), "jack": (0.15, 0.15, 0.15), "ribbon": (0.62, 0.62, 0.66)}
OPACITY = {"pipe": 0.7}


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
    """Top-face holes from the panel template: (cx, cy, r) circles and the screen window (x, y, w, h, rx)."""
    svg = TEMPLATE.read_text()
    cut = svg[svg.index('id="GUIDE_cut_away"'):svg.index('id="GUIDE_hidden_under_hardware"')]
    circles = [tuple(float(v) for v in m) for m in re.findall(r'<circle cx="([\d.]+)" cy="([\d.]+)" r="([\d.]+)"', cut)]
    win = re.search(r'<rect x="([\d.]+)" y="([\d.]+)" width="([\d.]+)" height="([\d.]+)" rx="([\d.]+)"', cut)
    return circles, tuple(float(v) for v in win.groups())


def footprints(board):
    """Reference -> list of (pad number, panel x, panel y) from a board file (pads rotate with the footprint)."""
    import math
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
    """Back-wall connectors on the I/O part: name -> (panel x of the axis, z of the axis, hole radius)."""
    fp = footprints("Spidola_V1")
    mean = lambda pads: sum(p[1] for p in pads) / len(pads)
    return {"RETURN": (mean(fp["J7"]), ZB - NMJ_AXIS, 6.0), "SEND": (mean(fp["J6"]), ZB - NMJ_AXIS, 6.0),
            "EXP": (mean(fp["J8"]), ZB - NMJ_AXIS, 6.0), "USB": (mean(fp["J2"]), ZB - USB_AXIS, None),
            "DC": (mean([p for p in fp["J1"] if p[0] in "13"]), ZB - DC_AXIS, 4.5)}


def enclosure(circles, win, jacks):
    """Hammond 1590XX body with drafted walls, drilled; and its base plate."""
    outer = cq.Workplane().rect(W, D).extrude(-BODY_H).edges("|Z").fillet(CORNER_R)
    cavity = (cq.Workplane().workplane(offset=-BODY_H).rect(W - 2 * WALL_OPEN, D - 2 * WALL_OPEN)
              .workplane(offset=BODY_H - TOP).rect(W - 2 * WALL_TOP, D - 2 * WALL_TOP).loft()
              .edges("not(|X or |Y)").fillet(CORNER_R - WALL_OPEN))
    body = outer.cut(cavity).translate((W / 2, -D / 2, 0))
    x, y, w, h, rx = win
    body = body.cut(cq.Workplane().rect(w, h).extrude(-TOP - 1).edges("|Z").fillet(rx).translate((x + w / 2, -(y + h / 2), 0.5)))
    for cx, cy, r in circles:
        body = body.cut(cyl(cx, cy, r, -TOP - 1, 1))
    for name, (jx, jz, r) in jacks.items():
        body = body.cut(ybar(jx, jz, r, -1, 8) if r else
                        cq.Workplane("XZ").rect(10.0, 4.2).extrude(9).edges("|Y").fillet(2.0).translate((jx, 1, jz)))
    for x1, x2 in ((-1, 8), (W - 8, W + 1)):
        body = body.cut(xbar(SIDE_JACK_Y, SIDE_JACK_Z, 4.9, x1, x2))
    base = cq.Workplane().rect(W, D).extrude(-BASE).edges("|Z").fillet(CORNER_R).translate((W / 2, -D / 2, -BODY_H))
    return body, base


def hardware(circles, jacks):
    """Panel hardware, rough: knobs, nuts, button caps, footswitches, light pipes, supports, panel jacks, ribbon."""
    parts = {k: [] for k in COLOURS if k != "case"}
    for cx, cy, r in circles:
        if r < 3:            # LED hole: light pipe from the LED to 0.8 mm above the lid
            parts["pipe"] += [cyl(cx, cy, 1.5, ZB + BOARD_T + LED_H + 0.1, -TOP), cyl(cx, cy, r - 0.1, -TOP, 0.8)]
        elif r < 4:          # encoder: nut, washer, knob with a line
            parts["metal"] += [hexnut(cx, cy, 9.5, 0.5, 2.5, 3.5), cyl(cx, cy, 5.5, 0, 0.5).cut(cyl(cx, cy, 3.6, -1, 1))]
            top = ZB + BOARD_T + ENC_LEN + 1.0
            parts["knob"].append(cyl(cx, cy, KNOB_D / 2, top - KNOB_H, top).edges(">Z").fillet(1.2))
            parts["line"].append(box(cx - 0.6, cx + 0.6, cy - KNOB_D / 2 + 1.5, cy - 2.0, top - 0.3, top + 0.05))
        elif r < 6.2:        # footswitch: washer, nut and plunger above; bushing, body and lugs below
            parts["metal"] += [cyl(cx, cy, 9.0, 0, 0.8), hexnut(cx, cy, 16.0, 0.8, 3.3, 6.0), cyl(cx, cy, 6.0, -10, 4.0),
                               cyl(cx, cy, 5.0, 4.0, 9.0).edges(">Z").fillet(2.0), hexnut(cx, cy, 16.0, -TOP - 2.5, -TOP, 6.0)]
            parts["jack"] += [box(cx - 8.5, cx + 8.5, cy - 8.5, cy + 8.5, -27, -10)]
            parts["metal"] += [box(cx + dx - 0.6, cx + dx + 0.6, cy - 1.5, cy + 1.5, -31, -27) for dx in (-5, 0, 5)]
        else:                # tact button: cap with a flange under the lid
            z0 = ZB + BOARD_T + B3F_H
            parts["knob"] += [cyl(cx, cy, r + 1.25, z0, -TOP - 0.3), cyl(cx, cy, r - 0.35, z0, 1.5).edges(">Z").fillet(0.8)]
    for sx, sy in SUPPORTS:
        parts["nylon"].append(cyl(sx, sy, 3.0, ZB + BOARD_T, -TOP).cut(cyl(sx, sy, 1.5, ZB, 0)))
    for name, (jx, jz, r) in jacks.items():   # Neutrik chrome ferrules, screwed in from outside
        if r == 6.0:
            parts["metal"].append(ybar(jx, jz, 7.0, -1.6, 0).cut(ybar(jx, jz, 3.4, -2, 1)))
    for xo, s in ((0.0, 1), (W, -1)):         # IN/OUT panel jacks (open frame, 3/8" bushing), nut outside
        wall = WALL_TOP - (WALL_TOP - WALL_OPEN) * (-SIDE_JACK_Z - TOP) / (BODY_H - TOP)
        xi = xo + s * wall
        a, b = sorted((xo - s * 2.5, xi + s * 2.0))
        parts["metal"] += [xbar(SIDE_JACK_Y, SIDE_JACK_Z, 4.75, a, b).cut(xbar(SIDE_JACK_Y, SIDE_JACK_Z, 3.4, a - 1, b + 1))]
        a, b = sorted((xo - s * 2.5, xo))
        parts["metal"].append(cq.Workplane("YZ").polygon(6, 16.2).circle(4.8).extrude(b - a).translate((a, -SIDE_JACK_Y, SIDE_JACK_Z)))
        a, b = sorted((xi + s * 2.0, xi + s * 30.0))
        parts["jack"].append(box(a, b, SIDE_JACK_Y - 6.25, SIDE_JACK_Y + 6.25, SIDE_JACK_Z - 6.25, SIDE_JACK_Z + 6.25))
    centre = lambda pads: (sum(p[1] for p in pads) / len(pads), sum(p[2] for p in pads) / len(pads))
    fp = footprints("Spidola_V1")
    (x1, y1), (x2, y2) = centre(fp["J11"]), centre(fp["J10"])
    for hx, hy in ((x1, y1), (x2, y2)):        # 16-way 2.54 mm IDC sockets on the ribbon headers, flat cable between them
        parts["jack"].append(box(hx - 12.7, hx + 12.7, hy - 3.0, hy + 3.0, ZB - 11.5, ZB - 2.5))
    flat = [(x1 - 10.2, -y1), (x1 + 10.2, -y1), (x2 + 10.2, -y2), (x2 - 10.2, -y2)]   # 20.3 mm cable, skewed between the headers
    parts["ribbon"].append(cq.Workplane("XY").polyline(flat).close().extrude(0.8).translate((0, 0, ZB - 12.3)))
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


def merged_board_actors(path):
    """Board GLB as one actor per colour (the importer makes one per face set: ~20 000), in mm at the board plane."""
    imp = vtk.vtkGLTFImporter()
    imp.SetFileName(str(path))
    imp.SetRenderWindow(vtk.vtkRenderWindow())
    imp.Update()
    groups = {}
    acts = imp.GetRenderer().GetActors()
    acts.InitTraversal()
    for _ in range(acts.GetNumberOfItems()):
        a = acts.GetNextActor()
        pd = a.GetMapper().GetInput()
        if pd is None or pd.GetNumberOfPoints() == 0:
            continue
        t = vtk.vtkTransform()
        t.Translate(0, ZB, 0)
        t.Scale(1000, 1000, 1000)
        t.Concatenate(a.GetMatrix())
        f = vtk.vtkTransformPolyDataFilter()
        f.SetInputData(pd)
        f.SetTransform(t)
        f.Update()
        p = a.GetProperty()
        key = tuple(round(v, 2) for v in (*p.GetColor(), p.GetOpacity(), p.GetMetallic(), p.GetRoughness()))
        groups.setdefault(key, vtk.vtkAppendPolyData()).AddInputData(f.GetOutput())
    actors = []
    for (r, g, b, op, met, rough), app in groups.items():
        app.Update()
        actors.append(make_actor(app.GetOutput(), (r, g, b), op, met, rough))
    return actors


def make_actor(pd, colour, opacity=1.0, metallic=0.0, roughness=0.5):
    """PBR actor for a mesh."""
    m = vtk.vtkPolyDataMapper()
    m.SetInputData(pd)
    a = vtk.vtkActor()
    a.SetMapper(m)
    p = a.GetProperty()
    p.SetInterpolationToPBR()
    p.SetColor(*colour)
    p.SetOpacity(opacity)
    p.SetMetallic(metallic)
    p.SetRoughness(roughness)
    return a


def cad_actor(shapes, name):
    """Mesh cadquery parts and turn them into the glTF frame (y up, z = panel y)."""
    app = vtk.vtkAppendPolyData()
    for s in shapes:
        for v in s.vals():
            app.AddInputData(v.toVtkPolyData(0.05, 0.2, True))
    app.Update()
    t = vtk.vtkTransform()
    t.RotateX(-90)
    f = vtk.vtkTransformPolyDataFilter()
    f.SetInputData(app.GetOutput())
    f.SetTransform(t)
    f.Update()
    metal = name == "metal"
    return make_actor(f.GetOutput(), COLOURS[name], OPACITY.get(name, 1.0), 0.3 if metal else 0.0, 0.3 if metal else 0.55)  # no environment map: full metallic renders black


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
    c.SetFocalPoint(W / 2, -18, D / 2)
    c.SetPosition(W / 2, -18, D / 2 + 400)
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
    return rw


def main():
    """Build the parts, export the board, write STEP parts, renders and the glTF scene."""
    circles, win = panel_holes()
    jacks = back_jacks()
    body, base = enclosure(circles, win, jacks)
    parts = hardware(circles, jacks)
    PARTS.mkdir(parents=True, exist_ok=True)
    FIGS.mkdir(parents=True, exist_ok=True)
    cq.exporters.export(body, str(PARTS / "enclosure-1590XX-drilled.step"))
    cq.exporters.export(base, str(PARTS / "enclosure-1590XX-base.step"))
    hw = cq.Assembly()
    for name, shapes in parts.items():
        for i, s in enumerate(shapes):
            hw.add(s, name=f"{name}{i}", color=cq.Color(*COLOURS[name]))
    hw.export(str(PARTS / "panel-hardware.step"))
    boards = merged_board_actors(kicad_glb("Spidola_V1"))
    case, plate = cad_actor([body], "case"), cad_actor([base], "case")
    hw_actors = [cad_actor(shapes, name) for name, shapes in parts.items() if shapes]
    rw = render([case, plate] + hw_actors + boards, FIGS / "assembly-closed.png", -35, 30)
    render([case, plate] + hw_actors + boards, FIGS / "assembly-back.png", 155, 18)
    exp = vtk.vtkGLTFExporter()
    exp.SetRenderWindow(rw)
    exp.SetInlineData(True)
    exp.SetSaveNormal(True)
    exp.SetFileName(str(BUILD / "spidola-assembly.gltf"))
    exp.Write()
    case.GetProperty().SetOpacity(0.18)
    render([case] + hw_actors + boards, FIGS / "assembly-inside.png", 200, -40)
    render(hw_actors + boards, FIGS / "assembly-internals.png", 150, 28)
    for f in sorted(PARTS.glob("*.step")) + sorted(FIGS.glob("assembly-*.png")) + [BUILD / "spidola-assembly.gltf"]:
        print(f"{f.relative_to(ROOT)}: {f.stat().st_size / 1024:.0f} KiB")


if __name__ == "__main__":
    main()
