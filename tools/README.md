# tools

Python helpers: measurement scripts (latency, frequency response, noise, CPU load) and their data.
- Run them with `.venv/bin/python tools/<name>.py`. Set up once: `python3 -m venv .venv && .venv/bin/pip install -r tools/requirements.txt`.
- `lab_fonts.py`: makes the test bench's fonts (Roboto, Climate Crisis at YEAR 2015) in `firmware/sim/lab/fonts/`.
- Raw data go in `data/raw/` (read-only); processed CSVs go in `data/processed/`.
- `roadmap_progress.py`: redraws the progress bars at the top of `docs/roadmap.md` from its ticked tasks; run it after ticking tasks.
- `fit_amp.py`: fits the modelled amp and cabinet (`firmware/core/tube_amp.h`) to a `.nam` capture, plays both through `spidola-sim` and draws the comparison in `docs/figures/amp/`. About 2–15 minutes; `--check` compares the built C++ instead.
