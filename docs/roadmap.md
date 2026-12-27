# Roadmap and task lists

The owner's six goals, as phases. Open tasks only; finished ones are in [roadmap-done.md](roadmap-done.md).
- `[owner]` marks tasks that need the owner: a decision, money or hands.
- Phases 3 and 4 run in parallel. The firmware starts on the PC and a dev board, long before the PCB arrives.
- Open questions (Qn) are listed in [open-questions.md](open-questions.md).
- Area tags: `fw` software, `hw` hardware, `mech` enclosure, `open` open-source sharing. Tasks without one count only in the overall bar.

## Progress
<!-- progress -->
```text
                                          v1         v2
Overall      ███████████████████▉░░░░░░░░░░┃░░░░░░░░░░┃  66 % of v1 (112/169 tasks)
Software     ████████████████████▉░░░░░░░░░┃░░░░░░░░░░┃  69 % of v1 (41/59 tasks)
Hardware     █████████████████████░░░░░░░░░┃░░░░░░░░░░┃  70 % of v1 (44/63 tasks)
Enclosure    ████████████████████▌░░░░░░░░░┃░░░░░░░░░░┃  68 % of v1 (13/19 tasks)
Open source  ████████████████▌░░░░░░░░░░░░░┃░░░░░░░░░░┃  55 % of v1 (11/20 tasks)
```
*Counted from the tasks below and in [roadmap-done.md](roadmap-done.md) by `tools/roadmap_progress.py`; each task counts the same. The v2 stretch fills once its tasks are listed ([versions.md](versions.md)).*
<!-- /progress -->

```
0 setup → 1 features → 2 architecture + parts → 3 PCB rev A → 5 assemble + test → 6 website + release
                              └→ 4 firmware: PC simulator → dev board → own PCB ┘
```

## Now
In order; the first three block the PCB.
1. `[owner]` Review the wired schematic (8 pages) in KiCad, including the fixes from the datasheet review (2026-12-27, [decisions.md](decisions.md)), and settle its open points ([issues.md](issues.md#board-from-the-schematic-review-of-2026-12-27)).
2. Exact part numbers, footprints and LCSC numbers in every symbol (from `parts-list.xlsx`, confirmed by the owner).
3. `[owner]` Get the parts that set the geometry: 2–3 footswitch samples, 2 IN/OUT jacks (REAN NYS229) and a 1590XX. They confirm the stack-up and the light pipe ([hardware-library.md](hardware-library.md#still-missing-needs-the-owner)).
4. `[owner]` Review the routed board in KiCad ([hardware.md](hardware.md) §3.7).
5. `[owner]` Buy a dev board: a Daisy Seed3 (same CPU family and codec) or a NUCLEO-H743ZI2 (same MCU, no codec). Six firmware tasks wait for it.
6. `[owner]` Remove the left-over tag and any draft release `fw-v1.4.0`: the released version is 1.3.0, so the next feature release needs that number.
7. `[owner]` Before the website: TMview check for "SPIDOLA" (Q2).

## Phase 1: features (v1 scope)
- [ ] `[owner]` Review the requirements: priorities and numeric targets
- [ ] Freeze the v1 scope and record it in [decisions.md](decisions.md)

## Phase 2: hardware architecture and parts
- [ ] `mech` `[owner]` Top-panel artwork, drawn on `mechanical/design/top-panel-template.svg`; final hole sizes and print area come with the enclosure drawing and the front-panel drawing (Q7)
- [ ] `mech` `[owner]` Buy 2–3 footswitch samples (PBS24B4 has no datasheet) and measure them: the body length below the panel sets the panel-to-board distance, together with the knob shafts, the display and the jack axis height (8.14 mm from the board, Neutrik STEP model)
- [ ] `fw` `[owner]` Buy a dev board for early firmware work: a Daisy Seed3 (same CPU family and codec) or a NUCLEO-H743ZI2 (hardware.md §4)

## Phase 3: PCB rev A
- [ ] `hw` `[owner]` Schematic in KiCad, plus the pin map. All 8 pages wired (2026-12-22); owner review open
  - [x] Power page wired: input protection, 3V3_D buck, 3V3_A_CODEC, 9V_A, VIN_BL; ERC 0 errors on the page (2026-12-22)
  - [x] MCU, Memory, USB_Debug, Audio, Display and Controls wired; whole-schematic ERC 1 error (VCAP, see issues), netlist matches the intent (2026-12-22)
  - [ ] `[owner]` Review all 8 pages
  - [x] LCSC numbers for the passives (capacitors, resistors, ferrites, gate Zener D2): Passives sheet of `parts-list.xlsx`, confirmed by the owner (2026-12-27)
- [ ] `hw` `[owner]` Symbol values set to exact part numbers
- [ ] `hw` `[owner]` Footprint allocation: confirm the proposals and assign them in the schematic; check the remaining stock footprints against their datasheets
- [ ] `hw` `[owner]` Install KiCad's 3D models (`sudo dnf install kicad-packages3d`), so stock parts show in the 3D view
- [ ] `hw` Footswitch footprint and 3D model, once PBS24B4 samples are measured (wires to pads, connector, or board-mounted)
- [ ] `hw` Light pipe: pick the Bivar PLP2 length (or another) once the panel-to-board distance is known; then LED footprint position and model
- [ ] `mech` `[owner]` Confirm the stack-up with the footswitch samples and a real 1590XX (is the logo inside the lid raised, do the usual DC plugs reach)
- [ ] `hw` Fab-output script (gerbers, drill, BOM, CPL) with `kicad-cli`, for JLCPCB and the GitHub Release
- [ ] `hw` `[owner]` Use KiCad's own footprints for the parts that had SnapEDA ones: AO3407A → `Package_TO_SOT_SMD:SOT-23` and the TVS (now SMAJ18A) → `Diode_SMD:D_SMA` are in the schematic; LMR51430 (DDC) → `Package_TO_SOT_SMD:TSOT-23-6` (checked against TI's DDC land 2026-12-22; the schematic still has SOT-23-6)
- [ ] `hw` Schematic review: ERC clean, footprints checked against datasheets, pin map matches the firmware, power budget written down. Pages checked against the datasheets, fixes applied, ERC clean, budget updated (2026-12-27); open: the stock footprints, and the pin map once the pedal firmware exists
- [ ] `hw` `[owner]` Review the routed board (2026-12-27)
- [ ] `mech` `[owner]` Print the support frame and the port seal (`mechanical/parts/support-frame.step`, `port-seal.step`) once the panel-to-board distance is confirmed; buy M3 × 5.7 mm heat-set inserts and M3 × 6 screws
- [ ] `hw` DRC (0 unexpected errors and 0 unrouted since 2026-12-27; repeat before the order), and a 3D check against the enclosure STEP (`tools/assembly.py` gives the rough one now)
- [ ] `mech` Enclosure drawing: hole positions from the front-panel layout, STEP export, 1:1 drill template (PDF and DXF)
- [ ] `hw` `[owner]` Fab outputs made and checked in JLCPCB's preview, step by step with the owner, and an assembly quote
- [ ] `hw` `[owner]` Order 5 PCBs with one-sided surface-mount assembly at JLC. Through-hole parts, display, knobs and enclosure are added per unit by each builder
- [ ] `open` Build guide for the other builders: through-hole soldering, display, enclosure, flashing over USB
- [ ] `hw` Bring-up plan: what to measure first, and in which order

## Phase 4: firmware (can start now)
- [ ] `fw` `[owner]` Listen to GoldenDrive and Transparent Drive against the real pedals and give feedback (tone, clipping, levels)
- [ ] `fw` `[owner]` Try the hiss reducer on the "glassy clean" chain and set its defaults by ear
- [ ] `fw` Looper extras: undo the last overdub, half speed, reverse; a second buffer for undo would take another 5.5 MB. On hold until there are footswitches (owner, 2026-12-04)
- [ ] `fw` `[owner]` Decide the looper's footswitch control on the pedal (Q18)
- [ ] `fw` `[owner]` Play through the new effects and note which ones need work (tone, levels, knob ranges)
- [ ] `fw` Port the old effects to the API, with tests: boost, overdrive, distortion, fuzz, hiss roll-off, reverb. Port only code the owner wrote, since `old/` was a group project.
- [ ] `fw` `[owner]` Try the Windows lab with ASIO on the owner's PC: round trip shown, by ear against the plugin in Ableton
- [ ] `fw` Spidola plugin on macOS: VST3, CLAP and AU turned on in CI (2026-12-09); tick when a Mac user has run it
- [ ] `fw` Themes for the lab and plugin: the whole look (colours, shapes, fonts, pictures, glow) from a theme folder that anyone can make and share, without a rebuild; today's look is the first theme
- [ ] `fw` Second theme in the style of old Japanese neon signs: glow, halation, neon colours
- [ ] `fw` Dev board: audio pass-through; measure latency against block size
- [ ] `fw` Controls and display UI
- [ ] `fw` UI simulator on the PC: the same UI code (LVGL) in a desktop window, knobs on mouse and keys. The controls settle once the real buttons, footswitches and knobs are in hand (owner, 2026-12-04)
- [ ] `fw` Amp on the pedal: CPU on the dev board, model size that fits, models from flash
- [ ] `fw` Preset storage on the dev board: the QSPI flash driver under littlefs
- [ ] `fw` USB serial port on the dev board, so Send to pedal reaches a real pedal
- [ ] `fw` Firmware update over USB from the browser (P2)

## Phase 5: assemble, test, improve
- [ ] `hw` `[owner]` Assemble rev A
- [ ] `mech` `[owner]` Drill and finish the enclosure; fit the panel print, knobs and footswitches
- [ ] `hw` Bring-up: power rails, clocks, codec, pass-through, then each input and output
- [ ] `hw` Measure against the targets in requirements §4, and log the numbers in the changelog
- [ ] `hw` Noise hunt: ground loops, switching converters, display/SPI noise
- [ ] `[owner]` Play it at a rehearsal and a gig, and take notes
- [ ] `hw` List the rev B changes, and go back to Phase 3 if needed

## Phase 6: website and v1 release
- [ ] `open` Docs site built from `docs/` (e.g. MkDocs on GitHub Pages, which is free)
- [ ] `open` Website: photorealistic render of the final board in the "Inside" section
- [ ] `open` `[owner]` Record clean guitar takes for the demo sounds
- [ ] `open` Demo presets, and the clean takes rendered through them with the real effects
- [ ] `open` Website section "Hear it": play the clean sound, pick a preset, hear the processed one
- [ ] `open` Downloads on GitHub Releases: firmware binaries, gerbers/BOM/CPL, STEP files, drill templates
- [ ] `open` Build guide with photos; effect SDK tutorial
- [ ] Q8: find out what selling assembled units in the EU requires, before taking orders
- [ ] Order page (a form or an email address)
- [ ] `open` `[owner]` Demo video, then announce in DIY pedal and DSP communities
