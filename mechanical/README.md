# mechanical

Enclosure CAD: native files, a STEP export of every part, and 1:1 drill templates (PDF and DXF). Units are mm.

- `design/`: top-panel artwork.
  - `top-panel-template.svg`: 1:1 drawing template in mm (open it in Illustrator and draw in the ARTWORK group).
  - `top-panel-template.png`: a 300 dpi export for raster apps. Regenerate it inside `design/` with `magick -density 300 -background none top-panel-template.svg top-panel-template.png`.
- `parts/`: STEP of the hand-made parts, from `tools/assembly.py`: the drilled 1590XX body and base plate (sizes from Hammond's drawing), the 3D-printed support frame that is glued under the lid (it reaches the walls, which place it), the 3D-printed seal around the USB-C and DC connectors, and the rough panel hardware (knobs, button caps, footswitches, light pipes, panel jacks, ferrules), all in place.
- `viewer/`: 3D view in the browser with an animated assembly; parts can be hidden or pulled apart.
  - Its model `spidola.glb` is not in git: run `tools/assembly.py` first. Any glTF viewer (e.g. Blender) opens it too.
  - Start: `python3 -m http.server -d mechanical/viewer 8000`, then open `http://localhost:8000`. It loads three.js from the internet.
- `build/` (not in git): the board as KiCad exports it.
- Tight fits get 0.1 mm per side for manufacturing tolerance (`TOL` in `tools/assembly.py`; the template's holes include it).
- Single source: the top-face holes come from `design/top-panel-template.svg`, the back-wall holes from the jack positions on the board in KiCad.
