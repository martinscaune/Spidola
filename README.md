# Spīdola

An open-source, programmable multi-effect guitar pedal:
- digital effect blocks you can reorder freely,
- an FX loop you can drop anywhere in the chain,
- an SDK, so anyone can write their own effects.

> **Status: Phase 3, schematic in progress** (KiCad 10.0, `hardware/Spidola_V1/`). There is nothing to build yet. See the [roadmap](docs/roadmap.md).

## 1. Overview
- **Goal:** a pedal the owner wants to play with and program. It is shared openly, so others can build it, modify it, or order an assembled unit from the owner.
- **Three parts:** electronics (`hardware/`), mechanical (`mechanical/`) and code (`firmware/`, `tools/`). A website comes in Phase 6.
- **v1 features and targets:** [docs/requirements.md](docs/requirements.md)
- **Task lists:** [docs/roadmap.md](docs/roadmap.md)
- **Hardware architecture and chip selection:** [docs/hardware.md](docs/hardware.md)
- **Parts list for the schematic** (power and signal): [hardware/parts-list.xlsx](hardware/parts-list.xlsx)
- **License:** copyleft. See [LICENSE](LICENSE) for which license covers which folder.
- **Earlier work (2024–2025, in Latvian):** a course project (needs study, concepts, Pugh matrix, BOM), a patent draft, an overdrive PCB and C effect prototypes with PortAudio. It is kept locally in `old/` as reference only, and is not published.

## 2. Folder structure
```
Pedalboard/
├── README.md      # this file: master document and changelog
├── LICENSE        # which license covers which folder
├── LICENSES/      # full license texts
├── docs/          # requirements, roadmap, design notes; later the website
├── firmware/      # C++ pedal firmware, effects, PC simulator, tests
├── hardware/      # KiCad boards, project libraries, parts list
├── mechanical/    # enclosure CAD, STEP exports, drill templates
├── tools/         # Python measurement and analysis scripts
└── old/           # earlier work, local only (in .gitignore)
```

## 3. How to build
- Nothing to build yet. Commands are added with the first code (Phase 4).
- Tool versions: KiCad 10.0 (project `hardware/Spidola_V1/`), ARM compiler (arm-none-eabi-gcc, version set with the first firmware build), Python (`.venv/`, created with the first script).

## 4. Decisions
| Date | Decision | Who |
|---|---|---|
| 2026-11-28 | Start from scratch. `old/` is reference only and is not published (it contains private documents: a contract, cash-flow forecasts, teammates' names). | owner |
| 2026-11-28 | Monorepo with `firmware/`, `hardware/`, `mechanical/`, `docs/`, `tools/`. | owner |
| 2026-11-28 | Firmware in C++17 (embedded); measurement tools in Python. | owner |
| 2026-11-28 | Open source, but must stop others from selling it as their own; the license is still open (Q1). | owner |
| 2026-11-28 | v1 phases: features → hardware/parts → PCB → firmware (in parallel) → assemble/test → website/release. | owner |
| 2026-11-28 | **License: copyleft.** GPL-3.0-or-later for code, CERN-OHL-S-2.0 for hardware and mechanical, CC BY-SA 4.0 for docs (see [LICENSE](LICENSE)). Replaces "the license is still open" above. | owner |
| 2026-11-28 | No patent. The patent draft in `old/` was a course exercise, so publishing is fine. | owner |
| 2026-11-28 | The aim is the product and open collaboration, not profit. Maybe a donation option later, but only if the owner likes the product. | owner |
| 2026-11-28 | The repo stays local for now. Push to GitHub once there is something worth publishing ("later this year"). | owner |
| 2026-11-28 | Deleted the empty `NEW/` folder. | owner |
| 2026-11-28 | There is no name in the old drafts. "Pedalboard" was only the folder name, and "International Klein Blue" was the group's assigned colour. | owner |
| 2026-11-28 | Connect GitHub now as a **private** repo (backup), and make it public later. Refines the "repo stays local" entry above. | owner |
| 2026-11-28 | **Name: Spīdola** (repo `martinscaune/Spidola`, private). A TMview trademark check is still due before the website or print (Q2). Replaces the working title "Pedalboard". | owner |
| 2026-11-28 | **Hardware: one PCB, chip-down, no DSP module.** The only module allowed is a pre-certified radio. The Daisy Seed is a reference design only. The aim is to get it really good the first time. Replaces the earlier proposal of a Daisy Seed3 on a carrier PCB. | owner |
| 2026-11-28 | **No radio in v1** (no BLE, no WiFi). USB-C only, for the editor and firmware updates. Replaces Q4 and the proposed ESP32 module footprint; wireless (U5) becomes Won't (v1). | owner |
| 2026-11-28 | **Controls:** a large control screen with several buttons and knobs beside it for quick control. **Two footswitches:** FS1 cycles through the presets, FS2 returns to the main configuration. | owner |
| 2026-11-28 | **MCU and memory (Q11):** the chips in [docs/hardware.md](docs/hardware.md) are the basis for the schematic: STM32H743ZIT6 + 16-bit SDRAM + QSPI flash, and the TAC5242 codec. | owner ("I like what I saw") |
| 2026-11-28 | The parts list for the schematic is a spreadsheet, split into a Power sheet and a Signal sheet: [hardware/parts-list.xlsx](hardware/parts-list.xlsx). The owner picks the footprints. Replaces the planned "BOM v0 as CSV". | owner |
| 2026-11-28 | **No stereo in v1 (Q6):** one codec. The pedal goes straight into an amp; stereo may come in v2. | owner |
| 2026-11-28 | **Display (Q13):** 3.5" IPS, 320 × 480, 800 cd/m² (Focus LCDs E35RM-I-XS800-N), driven directly by the MCU. | owner |
| 2026-11-28 | **Footswitches:** FS1 cycles through the presets, FS2 switches to the selected one. Replaces "FS2 returns to the main configuration" above. | owner |
| 2026-11-28 | **DC input:** the pedal standard, 9 V on a 5.5 × 2.1 mm barrel, centre-negative (Boss style), so any pedal power supply fits. | owner |
| 2026-11-28 | **Op-amp rail: 9 V (Q12), final.** No charge pump. The codec clips at +8.2 dBu, below what the op-amps handle on 9 V (+9.4 dBu at the inputs with a 3.75 V reference, +11.2 dBu at the outputs). | owner |
| 2026-11-28 | **Front panel:** screen top left, knobs and buttons top right, footswitches bottom left and bottom right. One SELECT knob (turn to scroll, push to select, turn to change the value) and one master volume knob, because effects have 1 to 10 parameters. Replaces the proposal of 4 parameter knobs under the screen. | owner |
| 2026-11-28 | **Knobs:** three identical endless knobs with push: SELECT (scroll and select), VALUE (change the selected parameter) and VOLUME (master volume, shown on the screen). Same look, feel and knob caps. Replaces "one SELECT knob and one master volume knob" above. | owner |
| 2026-11-28 | **Buttons (Q5):** BACK and SAVE next to the knobs. | owner |
| 2026-11-28 | **Display interface (Q14): wire both** SPI and 8-bit parallel. A resistor on the panel's IM2 pin picks the mode. Start with SPI; switch to parallel if the UI feels slow. | owner |
| 2026-11-28 | **First batch:** 5 boards with the surface-mount parts assembled by JLC. Each builder adds the through-hole parts, display, knobs and enclosure. Enclosure machining by a CNC contact. | owner |
| 2026-11-28 | Cleanup: every decision is credited to the owner. Deleted the files with no purpose: `docs/platform.md` (the rejected module comparison), the empty `.tmp.driveupload/` folder and a stale Windows `.vscode/` config. | owner |
| 2026-11-29 | **SDRAM:** 32 MB W9825G6KH-6I for v1; the 64 MB IS42S16320F-7TL (same footprint) is for v2. Replaces "choose at order time". | owner |
| 2026-11-29 | **Schematic pages:** root block diagram + 7 pages grouped by job: Power (includes the analogue rails), MCU, Memory, USB_Debug, Audio (codec, inputs, outputs, VREF, bypass, audio jacks), Display, Controls. Replaces the 11-page split. | owner |

## 5. Issues found
Errors in the old files, datasheets and libraries. They are lessons for the new design, not things to fix.
- `old/…/BOM.xlsx`:
  - The ADC is an ADS127L01, a single-channel precision measurement ADC (about €13 each). The FX loop needs 2 inputs, so this means 2 ADCs plus a separate DAC (TAD5112). One 2-in / 2-out audio codec does the same job for less.
  - The BOM pairs an STM32H743 with a Teensy 4.1 just for the UI, which is two powerful MCUs. To be re-evaluated in Phase 2.
- `old/live_testing/main.c`:
  - The effect order is hard-coded in the audio callback. The new chain engine makes the order data instead (C1).
  - The settings are a `volatile` struct read by the callback. `volatile` does not make multi-field updates safe: the callback can see half-updated settings. The new rule is atomics or a lock-free queue.
  - If PortAudio delivers more than 256 frames, the callback processes only 256 and leaves the rest of the output buffer unwritten, which gives clicks or garbage.
- LMR51430 datasheet (SLUSEF4A): page 1 and Figure 6-1 name the package DBV (SOT-23, 1.45 mm high), but every orderable part and the package drawing are DDC (SOT-23-THIN, 1.1 mm max). Use the DDC drawing (pages 30–32) for the footprint.

## 6. Open questions
- **Q2 Name check.** Before the website or any print, search TMview for SPIDOLA in classes 9 (electronics) and 15 (musical instruments).
  - Known clash: Demedash Effects sold a "Spidola" fuzz pedal (2020, now sold out). It is a small maker's model name, not a brand.
  - Names rejected earlier: "Holy Grail" (Electro-Harmonix reverb line) and "Pedalboard" (Spotify's Python library).
- **Q7 Mechanical CAD tool.** The old `Pedalis.STL` looks like a SolidWorks export. Native files are fine, but every part is also published as STEP. FreeCAD would let others edit the native files too.
- **Q15 Enclosure.** Recommended: Hammond **1590XX**, 145 × 121 × 39 mm with lid (Tayda sells the same size, with custom drilling and UV printing). Inside the top face it leaves about 135 × 111 mm. That fits the 3.5" display (85 × 56 mm), a two-column knob block beside it, and the two footswitches below. Too small: 1590J (145 × 95 mm), because the display plus the footswitch row needs about 110 mm of depth. Bigger fallback: 1590DD, 188 × 120 mm but only about 33–37 mm tall. Confirm the height with the measured footswitch.
- **Q8 Selling assembled units in the EU.** It needs CE marking (EMC and RoHS), WEEE registration and invoicing/VAT. With no radio in v1, the Radio Equipment Directive does not apply. This affects Phase 2: an EMC-friendly layout.

## 7. Third-party
- `hardware/lib/`: footprints AO3407A, SMAJ20A and LMR51430YFDDCR, and STEP models for FC68148, AO3407A (the maker's AO3400A model, same SOT-23 body), SMAJ20A, LMR51430 (TI DDC6) and TAC5242 (TI RGE24). Downloaded by the owner from part libraries and maker sites. **Source and license to be confirmed before the repo goes public** (SnapEDA/SnapMagic parts are CC BY-SA 4.0 with their Design Exception 1.0; maker STEP files follow each maker's terms).
- Firmware candidates: libDaisy and DaisySP (MIT), STM32CubeH7 (BSD-3), LVGL (MIT). All are compatible with our licenses.

## 8. Changelog
- **2026-11-28**
  - Project restructured for the real build.
  - Working rules rewritten for embedded C++, KiCad, mechanical CAD and Python measurement tools.
  - Added the README, `docs/requirements.md` (v1 feature draft), `docs/roadmap.md` (task lists for the 6 phases) and `.gitignore`.
  - Created the git repo locally. No commit yet: the git identity is not set.
  - Owner decisions: copyleft license, no patent, push later, delete `NEW/`.
  - Added `LICENSE` (folder → license mapping) and `LICENSES/`, with the official texts from the SPDX license list.
  - Closed Q1, Q9, Q10. Q2 now lists the names found in the drafts.
  - Q2 rewritten: "Holy Grail" is taken (Electro-Harmonix), three candidates added. Roadmap: GitHub steps via the VS Code sign-in, private repo first.
  - Git identity set by the owner. First commit `7ecf73a`, pushed by the owner to the private repo `martinscaune/Spidola`.
  - Name: Spīdola. Q2 reduced to the trademark check.
  - Added `docs/platform.md`: platform comparison for Q3, recommending a Daisy Seed3 on a carrier PCB.
  - Owner rejected the module: one chip-down PCB. Q3 closed; `platform.md` marked as rejected.
  - Added `docs/hardware.md`: block diagram, Daisy Seed reference teardown (from the schematics and libDaisy), chip proposals per block. New questions Q11 (MCU + memory) and Q12 (op-amp supply); Q6 updated.
  - Owner decisions: no radio in v1, the controls and footswitch roles, and the chip proposals accepted. Q4 and Q11 closed; new Q13 (display).
  - Added `hardware/parts-list.xlsx`: 15 power and 24 signal parts, with part numbers, makers, packages, approximate prices (≈ $3 power, ≈ $78 signal, of which the display is $27.72) and LCSC numbers.
  - `docs/hardware.md`:
    - Display chosen and explained: driven by the main MCU over SPI, no second MCU.
    - Separate backlight driver; power budget ≈ 190 mA typical, ≈ 310 mA worst case.
    - TAC5242 facts from its datasheet. Corrected the linear-phase DAC delay at 48 kHz from 17.6 to 17.3 samples: 17.6 is the 32 kHz figure.
  - Cleanup: reworded the decision credits in the docs. Deleted `docs/platform.md`, `.tmp.driveupload/` and `.vscode/`.
  - Owner decisions: no stereo in v1 (Q6 closed), display accepted (Q13 closed), new footswitch roles, standard pedal DC jack.
  - `parts-list.xlsx`:
    - Removed the second codec.
    - DC jack → Cliff FC68148 (true 2.1 mm pin).
    - Controls → 5 encoders + 2 buttons.
    - Totals ≈ $3 power, ≈ $79 signal.
  - `docs/hardware.md`: front-panel proposal (Q5), the 9 V vs 18 V explanation (Q12), power budget worst case now ≈ 280 mA.
  - `.gitignore`: LibreOffice lock files.
  - Owner decisions: 9 V op-amp rail (Q12 closed), and the front-panel layout with one SELECT knob and one volume knob.
  - `parts-list.xlsx`: removed the charge-pump option; 1 encoder + 1 volume pot (Alpha RV16AF) instead of 5 encoders. Totals ≈ $3 power, ≈ $72 signal.
  - `docs/hardware.md`: new front-panel sketch and the SELECT-knob editing flow; pin estimate ~75 of 114.
  - KiCad 10.0 project `hardware/Spidola_V1/` created by the owner.
  - Added `hardware/Spidola_V1/pinmap.csv`: all 144 MCU pins, checked against ST's pin data (functions exist on their pins, no pin or net used twice, one interrupt line per switch) and against the bootloader pins (AN2606).
  - ST7796S checked: rated SPI clock is 15 MHz, so a full redraw takes ≈ 160 ms. New Q14 (display interface).
  - `parts-list.xlsx`: new Datasheet column with a link for every part. Local copies of 12 datasheets in `hardware/datasheets/`, which is not in git (manufacturer copyright).
  - Owner decisions: BACK and SAVE buttons kept (Q5 closed); display wired for both SPI and 8-bit parallel (Q14 closed).
  - Backlight: enable pin on PG11 (LCD_BL_EN, pulled low) so the screen does not flash at power-on; dimming values set (160 mA at DAC 0 V, ≈ 6 mA at 3.3 V). Pin map: 101 assigned, 13 spare.
  - Gain staging done (`docs/hardware.md` §3.3): unity gain, codec clips at +8.2 dBu. Mid-rail reference set to 3.75 V, because the OPA1678's input range ends 2 V below the rail (at 4.5 V the input buffer would clip at +7.2 dBu). Op-amp count: 5 × OPA1678.
  - Owner decision: first batch of 5 boards with surface-mount assembly only; builders finish the rest.
  - Enclosure sizes checked against Hammond's catalogue and the 1590J drawing (2.2 mm walls, inside ≈ 9.4 mm smaller than outside at the closed face). New Q15: 1590XX recommended.
  - The owner downloaded the remaining datasheets (all parts except the footswitch, which has none) into `hardware/datasheets/`, now 26 files with readable names.
  - The owner downloaded the ST documents. The pin map was checked against the STM32H743 datasheet (DS12110 Rev 11), AN4938 Rev 7, AN2606 Rev 71 and errata ES0392 Rev 16. Fixed: VCAP1 and VCAP2 are now joined (AN4938 §2.2); the power-pin notes now carry AN4938's capacitor values. The datasheet promises 480 MHz only for silicon revision V; the errata also lists newer revisions (T, 4, 5, 6) whose speed the datasheet does not state.
  - Owner decision: three identical knobs (SELECT, VALUE, VOLUME). `parts-list.xlsx`: 3 × Bourns PEC11R-4220F-S0024 (6 mm flatted shaft, M7 bushing) + 3 matching knob caps, no pot. Signal total ≈ $78.
- **2026-11-29**
  - Added the project libraries in `hardware/lib/`: `Spidola.kicad_sym` (symbols), `Spidola.pretty/` (footprints) and `3dmodels/`. Linked from `hardware/Spidola_V1/` through its `sym-lib-table` and `fp-lib-table` with paths relative to the project (`${KIPRJMOD}/../lib/`).
  - `.gitignore`: KiCad 10's local history folder (`.history/`).
  - LMR51430 datasheet: package name mismatch (DBV vs DDC) logged in Issues found.
  - Owner decision: 32 MB SDRAM for v1, 64 MB for v2 (`docs/hardware.md`, `parts-list.xlsx`).
  - Owner decision: schematic regrouped into 7 pages; Analogue_Power merges into Power, and Codec, Inputs, Outputs and Bypass_Jack into Audio.
  - Owner placed most symbols on the 7 pages; the TAC5242 still needs its own symbol and footprint.
  - `Codec.kicad_sch` renamed to `Audio.kicad_sch` to match its sheet name; deleted the 4 empty sheet files left by the regrouping (Analogue_Power, Inputs, Outputs, Bypass_Jack). Checked: all 8 pages load and plot.
  - Owner's first footprints and STEP models added to `hardware/lib/`; listed under Third-party with their source still to confirm.
  - KiCad stock-library check: 27 of 38 parts have symbol, footprint and 3D model in KiCad's own libraries. Missing footprints: FC68148, TAC5242 (TI's RGE0024R has 4 corner ground pads), FH28-50S, PEC11R.
