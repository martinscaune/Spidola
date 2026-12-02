# tools

Python helpers: measurement scripts (latency, frequency response, noise, CPU load) and their data.
- Run them with `.venv/bin/python tools/<name>.py`. Set up once: `python3 -m venv .venv && .venv/bin/pip install -r tools/requirements.txt`.
- `lab_fonts.py`: makes the test bench's fonts (Roboto, Climate Crisis at YEAR 2015) in `firmware/sim/lab/fonts/`.
- Raw data go in `data/raw/` (read-only); processed CSVs go in `data/processed/`.
