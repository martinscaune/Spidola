# tools

Python helpers: measurement scripts (latency, frequency response, noise, CPU load) and their data.
- Run them with `.venv/bin/python tools/<name>.py`. Set up once: `python3 -m venv .venv && .venv/bin/pip install -r tools/requirements.txt`.
- `lab_fonts.py`: makes the test bench's fonts (Roboto, Climate Crisis at YEAR 2015) in `firmware/sim/lab/fonts/`.
- Raw data go in `data/raw/` (read-only); processed CSVs go in `data/processed/`.
- `roadmap_progress.py`: redraws the progress bars at the top of `docs/roadmap.md` from its ticked tasks; run it after ticking tasks.
- `fit_amp.py`: fits the modelled amp and cabinet (`firmware/core/tube_amp.h`) to a `.nam` capture, plays both through `spidola-sim` and draws the comparison in `docs/figures/amp/`. About 2–15 minutes; `--check` compares the built C++ instead.
- `kicad_parts.py`: generates the project's KiCad symbol, footprints and STEP models in `hardware/lib/` (about 2 s).
- `passives.py`: matches every resistor, capacitor, ferrite and D2 of the schematic to a JLCPCB part, checks value, package and stock live, and writes the Passives sheet of `hardware/parts-list.xlsx` (about 50 s). Run it again before an order.
- `part_fields.py`: copies the part numbers and LCSC numbers from `hardware/parts-list.xlsx` into the schematic and the board (about 1 s, KiCad closed). Run it after changing a part in the list.
- `neon_theme.py`: makes the font and pictures of the Neon theme in `firmware/sim/lab/themes/Neon/` (about 10 s).
- `marble_theme.py`: makes the fonts and pictures of the Marble theme in `firmware/sim/lab/themes/Marble/` (about 6 s).
- `lab_shot.py`: draws the lab's window without a screen, with a chosen theme if wanted, and compares it with an earlier picture (about 1 s, after `check.py fw --full`).
- `check.py`: builds and tests the firmware in `build/check/` and runs KiCad's ERC and DRC, with a short result ending in `OK` or `FAILED`; `fw` or `hw` runs one part, `--full` adds the plugins and the lab (under 10 s without `--full`).
- `assembly.py`: 3D model of the whole pedal: exports the board with `kicad-cli`, builds the enclosure and panel hardware, writes `mechanical/parts/*.step`, renders `docs/figures/mechanical/assembly-*.png` and `mechanical/viewer/spidola.glb` (for the 3D viewer) (about 13 s; needs KiCad's 3D library, `kicad-packages3d`).
- `pinmap.py`: `header` makes the pedal's pin header from `hardware/Spidola_V1/pinmap.csv` (the pedal build runs it); `check` compares the pin map with the schematic's netlist and ST's pin data (about 1 s, needs `kicad-cli`). Run the check after any change to the MCU's pins.
