# hardware

KiCad projects, one folder per board:
- `Spidola_V1/`: the main board (KiCad 10.0). A root block-diagram page plus 8 pages: Power, MCU, Memory, USB_Debug, Audio, Display, Controls and IO (the break-off part with the back connectors). `pinmap.csv` is the MCU pin assignment that the firmware mirrors.
- `datasheets/`: local copies of the part datasheets. Not in git (manufacturer copyright); every part's link is in `parts-list.xlsx`.
- `parts-list.xlsx`: the parts for the schematic, on a Power sheet and a Signal sheet, with part numbers, makers, approximate prices and LCSC numbers. The yellow column holds each part's KiCad footprint.
- `lib/`: the project's own libraries, shared by all boards: `Spidola.kicad_sym` (symbols), `Spidola.pretty/` (footprints) and `Spidola.3dshapes/` (STEP models). Each board links them as `${KIPRJMOD}/../lib/…`, so the project opens on any machine. They are generated from the datasheets by `.venv/bin/python tools/kicad_parts.py`; the status of every part is in [docs/hardware-library.md](../docs/hardware-library.md). Everything else comes from KiCad's own libraries; downloaded part files are not shared ([third-party](../docs/third-party.md)).
- Fab outputs are attached to GitHub Releases, not committed.
