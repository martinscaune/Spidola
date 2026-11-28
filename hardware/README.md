# hardware

KiCad projects, one folder per board:
- `Spidola_V1/`: the main board (KiCad 10.0), with `pinmap.csv`, the MCU pin assignment that the firmware mirrors.
- `datasheets/`: local copies of the part datasheets. Not in git (manufacturer copyright); every part's link is in `parts-list.xlsx`.
- `parts-list.xlsx`: the parts for the schematic, on a Power sheet and a Signal sheet, with part numbers, makers, approximate prices and LCSC numbers. The yellow column is for the KiCad footprints.
- Project symbols, footprints and 3D models go in `lib/`.
- Fab outputs are attached to GitHub Releases, not committed.
