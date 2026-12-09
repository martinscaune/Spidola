# hardware

KiCad projects, one folder per board:
- `Spidola_V1/`: the main board (KiCad 10.0). A root block-diagram page plus 7 pages: Power, MCU, Memory, USB_Debug, Audio, Display, Controls. `pinmap.csv` is the MCU pin assignment that the firmware mirrors.
- `datasheets/`: local copies of the part datasheets. Not in git (manufacturer copyright); every part's link is in `parts-list.xlsx`.
- `parts-list.xlsx`: the parts for the schematic, on a Power sheet and a Signal sheet, with part numbers, makers, approximate prices and LCSC numbers. The yellow column is for the KiCad footprints.
- `lib/`: the project's own libraries, shared by all boards: `Spidola.kicad_sym` (symbols) and `Spidola.pretty/` (footprints). Each board links them in its `sym-lib-table` and `fp-lib-table` as `${KIPRJMOD}/../lib/…`, so the project opens on any machine. Everything else comes from KiCad's own libraries; downloaded part files are not shared ([third-party](../docs/third-party.md)).
- Fab outputs are attached to GitHub Releases, not committed.
