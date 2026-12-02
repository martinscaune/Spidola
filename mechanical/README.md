# mechanical

Enclosure CAD: native files, a STEP export of every part, and 1:1 drill templates (PDF and DXF). Units are mm.

- `design/`: top-panel artwork.
  - `top-panel-template.svg`: 1:1 drawing template in mm (open it in Illustrator and draw in the ARTWORK group).
  - `top-panel-template.png`: a 300 dpi export for raster apps. Regenerate it inside `design/` with `magick -density 300 -background none top-panel-template.svg top-panel-template.png`.
