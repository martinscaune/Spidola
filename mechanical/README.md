# mechanical

Enclosure CAD: native files, a STEP export of every part, and 1:1 drill templates (PDF and DXF). Units are mm.

- `design/`: top-panel artwork.
  - `top-panel-template.svg`: 1:1 drawing template in mm (open it in Illustrator and draw in the ARTWORK group).
  - `top-panel-template.png`: a 300 dpi export for raster apps. Regenerate it inside `design/` with `magick -density 300 -background none top-panel-template.svg top-panel-template.png`.
- `parts/`: STEP of the hand-made parts, from `tools/assembly.py`: the drilled 1590XX body and base plate (drafted walls and lid thickness estimated until Hammond's drawing) and the rough panel hardware (knobs, button caps, footswitches, light pipes, supports, panel jacks, ferrules, ribbon), all in place.
- `build/` (not in git): the board GLBs and `spidola-assembly.gltf`, the whole pedal for any glTF viewer (e.g. Blender, or an online glTF viewer).
- Single source: the top-face holes come from `design/top-panel-template.svg`, the back-wall holes from the jack positions on the board's I/O part in KiCad.
