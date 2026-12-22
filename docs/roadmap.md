# Roadmap and task lists

The owner's six goals, as phases. Tick tasks when they are done.
- `[owner]` marks tasks that need the owner: a decision, money or hands.
- Phases 3 and 4 run in parallel. The firmware starts on the PC and a dev board, long before the PCB arrives.
- Open questions (Qn) are listed in [open-questions.md](open-questions.md).
- Area tags: `fw` software, `hw` hardware, `mech` enclosure, `open` open-source sharing. Tasks without one count only in the overall bar.

## Progress
<!-- progress -->
```text
                                          v1         v2
Overall      █████████████████▏░░░░░░░░░░░░┃░░░░░░░░░░┃  57 % of v1 (90/158 tasks)
Software     ███████████████████░░░░░░░░░░░┃░░░░░░░░░░┃  63 % of v1 (36/57 tasks)
Hardware     █████████████████▎░░░░░░░░░░░░┃░░░░░░░░░░┃  57 % of v1 (35/61 tasks)
Enclosure    ███████████████░░░░░░░░░░░░░░░┃░░░░░░░░░░┃  50 % of v1 (8/16 tasks)
Open source  ███████████████░░░░░░░░░░░░░░░┃░░░░░░░░░░┃  50 % of v1 (8/16 tasks)
```
*Counted from the ticked tasks below by `tools/roadmap_progress.py`; each task counts the same. The v2 stretch fills once its tasks are listed ([versions.md](versions.md)).*
<!-- /progress -->

```
0 setup → 1 features → 2 architecture + parts → 3 PCB rev A → 5 assemble + test → 6 website + release
                              └→ 4 firmware: PC simulator → dev board → own PCB ┘
```

## Now: the next five actions
1. `[owner]` Answer the library questions in [hardware-library.md](hardware-library.md#still-missing-needs-the-owner): footswitch samples, light-pipe length.
2. `[owner]` Review the wired schematic (all 7 pages, 2026-12-22): the proposals listed in [decisions.md](decisions.md), the relay coil polarity (G6K-2F-Y: A1 = +), the plug-detect polarity of the expression jack (meter), and the LCSC numbers.
3. `[owner]` Set every symbol's value to the exact part number (LMR51430YFDDCR, IS42S16320F-7TL, AO3407A, …).
4. `[owner]` Confirm the proposed footprints in the parts list's yellow column and assign them in the schematic (Phase 3).
5. Review the schematic against the datasheets.
6. `[owner]` Decide on a dev board for early firmware: a Daisy Seed3 (same CPU family and codec) or a NUCLEO-H743ZI2 (same MCU, no codec).
7. `[owner]` Before the website: TMview check for "SPIDOLA" (Q2).

## Phase 0: project setup
- [x] `open` Folder structure, working rules, README, .gitignore (2026-11-28)
- [x] v1 requirements draft: [requirements.md](requirements.md)
- [x] Roadmap with task lists (this file)
- [x] `open` License: copyleft; `LICENSE` and `LICENSES/` added (2026-11-28)
- [x] Patent: none; it was a course exercise (2026-11-28)
- [x] `open` Name: Spīdola (2026-11-28). The TMview check (Q2) is still due before the website.
- [x] `open` Git identity set by the owner ([steps below](#connecting-to-github))
- [x] `open` First commit (2026-11-28)
- [x] `open` Published to the private GitHub repo `martinscaune/Spidola` (2026-11-28)
- [ ] `open` Make the repo public once there is something worth publishing (owner: "later this year")

### Connecting to GitHub
1. On github.com, open Settings → Emails. Tick **Keep my email addresses private** and copy your `…@users.noreply.github.com` address, so your real email never appears in commits.
2. Run in the VS Code terminal:
   ```
   git config --global user.name "Your Name"
   git config --global user.email "<the noreply address>"
   ```
3. Make the first commit.
4. In VS Code, open Source Control and click **Publish Branch**. Sign in through the browser and choose **private**. VS Code creates the repo and pushes it over HTTPS, using its own GitHub sign-in.
5. To go public later: on GitHub, open the repo's Settings → General → Danger Zone → Change visibility.

**SSH instead of HTTPS:** the existing `~/.ssh/id_ed25519` key is a *deploy key* for one other repo, so it cannot push here. Either:
- make a new key and add it under GitHub Settings → SSH and GPG keys, or
- remove the key from that repo's Deploy keys and add it to your account keys.

## Phase 1: features (v1 scope)
- [ ] `[owner]` Review the requirements: priorities and numeric targets
- [x] `hw` Q4 wireless: no radio in v1, USB-C only (owner, 2026-11-28)
- [x] `mech` Controls: screen with buttons and knobs beside it; 2 footswitches (FS1 cycles presets, FS2 activates the selected one) (owner, 2026-11-28)
- [x] `hw` Q6 stereo: no, v1 is mono into an amp (owner, 2026-11-28)
- [x] `mech` Front-panel layout: screen top left, three identical knobs (SELECT, VALUE, VOLUME) top right, footswitches bottom left and right (owner, 2026-11-28)
- [x] `mech` Q5: BACK and SAVE buttons kept (owner, 2026-11-28)
- [ ] `mech` Sketch the front panel (footswitches, knobs, buttons, screen, jacks); this fixes the enclosure size
- [ ] Freeze the v1 scope and record it in [decisions.md](decisions.md)

## Phase 2: hardware architecture and parts
- [ ] `hw` Block diagram: signal path (in, send, return, out, bypass relay), power, control
- [x] `hw` Q3 platform: one chip-down PCB (owner, 2026-11-28)
- [x] `hw` Daisy Seed reference teardown and chip proposals per block: [hardware.md](hardware.md) (2026-11-28)
- [x] `hw` Q11 MCU + memory: STM32H743ZIT6 + SDRAM + QSPI flash (owner, 2026-11-28)
- [x] `hw` TAC5242 datasheet: filter delays, full scale, clocking, pin configuration (2026-11-28)
- [x] `hw` Power architecture and budget: [hardware.md §3.4](hardware.md#34-power-9-v-in) (2026-11-28)
- [x] `hw` Display and controls: what drives and powers the display, [hardware.md §3.5](hardware.md#35-display-controls-and-connectivity) (2026-11-28)
- [x] `hw` Parts list v0 (power and signal): [parts-list.xlsx](../hardware/parts-list.xlsx) (2026-11-28)
- [x] `hw` Q13 display: 3.5" IPS E35RM-I-XS800-N (owner, 2026-11-28)
- [x] `hw` DC jack: pedal standard 5.5 × 2.1 mm, centre-negative (owner, 2026-11-28)
- [x] `hw` Q12 op-amp rail: 9 V (owner, 2026-11-28)
- [x] `hw` ST7796S: rated SPI clock 15 MHz, full redraw ≈ 160 ms; both modes wired (Q14, owner) (2026-11-28)
- [x] `hw` Datasheets: links in `parts-list.xlsx`, local copies in `hardware/datasheets/` (2026-11-28)
- [x] `hw` Analogue front end: 1 MΩ input buffer, input protection, gain staging to the codec, send/return levels, output buffer, headroom: [hardware.md §3.3](hardware.md#33-analogue-front-end-and-outputs) (2026-11-28)
- [ ] `hw` Bypass relay circuit (A5)
- [x] `hw` Pin map draft: [pinmap.csv](../hardware/Spidola_V1/pinmap.csv), checked against ST pin data (2026-11-28)
- [x] `hw` KiCad 10.0 project created: `hardware/Spidola_V1/` (owner, 2026-11-28)
- [x] `hw` Project libraries `hardware/lib/` (symbols, footprints, 3D models), linked with relative paths (2026-11-29)
- [x] `hw` KiCad stock-library check: 27 of 38 parts complete; missing footprints FC68148, TAC5242, FH28-50S, PEC11R (2026-11-29)
- [x] `hw` SDRAM: 32 MB for v1, 64 MB for v2 (owner, 2026-11-29); replaced: 64 MB for v1 (owner, 2026-12-04)
- [x] `mech` `[owner]` Choose the enclosure: Hammond 1590XX (owner, 2026-12-22)
- [ ] `mech` `[owner]` Get the 1590XX drawing and STEP model from hammfg.com (the site blocks scripts); check the board outline (135 × 86 mm) against the inside wall and the lid screw bosses
- [ ] `mech` `[owner]` Top-panel artwork, drawn on `mechanical/design/top-panel-template.svg`; final hole sizes and print area come with the enclosure drawing and the front-panel drawing (Q7)
- [ ] `mech` `[owner]` Buy 2–3 footswitch samples (PBS24B4 has no datasheet) and measure them: the body length below the panel sets the panel-to-board distance, together with the knob shafts, the display and the jack axis height (8.14 mm from the board, Neutrik STEP model)
- [x] `mech` Concept art of the pedal (Hammond 1590XX, to scale) and the top-panel template `mechanical/design/top-panel-template.svg` (2026-12-02)
- [ ] `fw` `[owner]` Buy a dev board for early firmware work: a Daisy Seed3 (same CPU family and codec) or a NUCLEO-H743ZI2 (hardware.md §4)

## Phase 3: PCB rev A
- [x] `hw` Schematic pages: root block diagram + 7 pages (Power, MCU, Memory, USB_Debug, Audio, Display, Controls) (owner, 2026-11-29)
- [ ] `hw` `[owner]` Schematic in KiCad, plus the pin map. All 7 pages wired (2026-12-22); owner review open
  - [x] Power page wired: input protection, 3V3_D buck, 3V3_A_CODEC, 9V_A, VIN_BL; ERC 0 errors on the page (2026-12-22)
  - [x] MCU, Memory, USB_Debug, Audio, Display and Controls wired; whole-schematic ERC 1 error (VCAP, see issues), netlist matches the intent (2026-12-22)
  - [ ] `[owner]` Review all 7 pages
  - [ ] LCSC numbers for the passives (capacitors, resistors, ferrites, gate Zener D2)
- [x] `hw` TAC5242 symbol and footprint (RGE0024R: 24 pins, 2.1 mm exposed pad, 4 corner ground pads; datasheet p. 58–59), generated by `tools/kicad_parts.py` (2026-12-22)
- [ ] `hw` `[owner]` Symbol values set to exact part numbers
- [x] `hw` Draw the missing footprints and 3D models (FC68148, FH28D-50S, PEC11R) from the datasheets; DRC-clean on a test board: [hardware-library.md](hardware-library.md) (2026-12-22)
- [x] `hw` Proposed footprints for every chosen part in the parts list's yellow column (2026-12-22)
- [ ] `hw` `[owner]` Footprint allocation: confirm the proposals and assign them in the schematic; check the remaining stock footprints against their datasheets
- [ ] `hw` `[owner]` Install KiCad's 3D models (`sudo dnf install kicad-packages3d`), so stock parts show in the 3D view
- [x] `hw` DC jack FC68148: pins 2 and 3 tied together, so their order does not matter (owner, 2026-12-22)
- [ ] `hw` Footswitch footprint and 3D model, once PBS24B4 samples are measured (wires to pads, connector, or board-mounted)
- [x] `hw` Footswitch status LEDs: SMD LED under a light pipe (owner, 2026-12-22)
- [ ] `hw` Light pipe: pick the Bivar PLP2 length (or another) once the panel-to-board distance is known; then LED footprint position and model
- [x] `mech` Display E35RM outline footprint and 3D model with the folded FPC, from the drawing (2026-12-22)
- [x] `hw` Display FPC: FH28 pin n wired to display pin 51 − n in the schematic (2026-12-22)
- [x] `mech` Stack-up proposal: board top 8.5 mm under the lid, I/O board in the same plane, jack heights from the models ([hardware.md](hardware.md) §3.7, 2026-12-22)
- [ ] `mech` `[owner]` Confirm the stack-up with the footswitch samples and the 1590XX drawing (lid thickness, wall draft: Q25)
- [ ] `hw` Check script: ERC, DRC and the 3D render with `kicad-cli`, one command
- [ ] `hw` Fab-output script (gerbers, drill, BOM, CPL) with `kicad-cli`, for the GitHub Release
- [x] `open` `[owner]` Downloaded footprints and 3D models in `hardware/lib/`: from SnapEDA; taken out of git, KiCad's own libraries instead (2026-12-09)
- [ ] `hw` `[owner]` Use KiCad's own footprints for the parts that had SnapEDA ones: AO3407A → `Package_TO_SOT_SMD:SOT-23` and SMAJ20A → `Diode_SMD:D_SMA` are in the schematic; LMR51430 (DDC) → `Package_TO_SOT_SMD:TSOT-23-6` (checked against TI's DDC land 2026-12-22; the schematic still has SOT-23-6)
- [ ] `hw` Schematic review: ERC clean, footprints checked against datasheets, pin map matches the firmware, power budget written down
- [x] `hw` Board outline (135 × 86 mm, 4 layers) and rough placement from the concept art; DRC 0 overlaps (2026-12-22)
- [ ] `hw` `[owner]` Review the rough placement: break-off I/O part, IN/OUT wire pads, input stage at the right, buck at the back right
- [x] `hw` I/O board `hardware/Spidola_V1_IO/` (RETURN, SEND, EXP, USB-C, DC) with a 16-way 1.27 mm ribbon to the main board; IN and OUT as wired panel jacks; DRC parity clean on both boards (owner chose this, 2026-12-22)
- [x] `hw` I/O board merged into `Spidola_V1` as a break-off part: one file, one panel, four mouse-bite tabs; ribbon on 2.54 mm headers (J10 box header, J11 pin header); DRC parity clean (owner, 2026-12-22)
- [ ] `hw` `[owner]` Ask JLCPCB support whether the two-part mouse-bite panel is accepted as one design for PCB and assembly, and what it costs extra
- [x] `hw` Mounting holes moved to the corners: front-left, front-right, back-right (owner, 2026-12-22)
- [ ] `hw` `[owner]` Choose the IN/OUT panel jacks (open-frame 6.35 mm mono, e.g. Cliff or Switchcraft) and a 16-way 2.54 mm IDC ribbon cable (two sockets, about 60 mm); check pin 1 of both sockets on the same cable edge
- [x] `hw` 3D model on every footprint: rough models for the 5 stock parts KiCad's 3D library lacks (2026-12-22)
- [x] `mech` Whole-pedal 3D model and renders: `tools/assembly.py` (2026-12-22)
- [x] `hw` Footswitch wiring: 2.54 mm through-hole pads SW8/SW9 at the front edge (owner, 2026-12-22)
- [x] `hw` Mounting: three 3.2 mm holes for adhesive PCB supports (owner, 2026-12-22)
- [x] `hw` JLCPCB design rules, net classes, track and via presets (2026-12-22)
- [ ] `hw` Layer stackup from JLC's 4-layer page (JLC04161H-7628), if impedance or the 3D thickness matter
- [ ] `mech` `[owner]` Buy adhesive nylon PCB supports once the panel-to-board distance is known
- [ ] `hw` Layout:
  - keep the analogue and digital sections apart,
  - plan the ground,
  - take the jack and switch positions from the mechanical CAD.
- [ ] `hw` DRC, and a 3D check against the enclosure STEP (`tools/assembly.py` gives the rough one now)
- [ ] `mech` Enclosure drawing: hole positions from the front-panel layout, STEP export, 1:1 drill template (PDF and DXF)
- [ ] `hw` Fab outputs and a JLCPCB assembly quote
- [ ] `hw` `[owner]` Order 5 PCBs with one-sided surface-mount assembly at JLC. Through-hole parts, display, knobs and enclosure are added per unit by each builder
- [ ] `open` Build guide for the other builders: through-hole soldering, display, enclosure, flashing over USB
- [ ] `hw` Bring-up plan: what to measure first, and in which order

## Phase 4: firmware (can start now)
- [x] `fw` CMake skeleton: the host build (core + effects + simulator + tests). The firmware build is added with the dev board (2026-12-02)
- [x] `fw` Effect API and registry, plus the parameter system (ranges, units, smoothing): [firmware.md](firmware.md) (2026-12-02)
- [x] `fw` PC simulator:
  - WAV in → WAV out (`spidola-sim`),
  - live audio through the Focusrite: the plugins in a DAW or Carla (2026-12-02; `[owner]` try it with the interface)
- [x] `fw` First four simple effects with tests: drive, tremolo, delay, filter (2026-12-02)
- [x] `fw` Graphical test bench `spidola-lab`: chain cards, sliders, bypass, reorder, meters, CPU, live audio or a looped WAV (2026-12-02)
- [x] `fw` `[owner]` Try `spidola-lab` with the Focusrite: latency and UI good enough for testing (2026-12-03)
- [x] `fw` GoldenDrive (owner's overdrive), Transparent Drive (Klon-style) and a 7-band EQ (2026-12-03)
- [ ] `fw` `[owner]` Listen to GoldenDrive and Transparent Drive against the real pedals and give feedback (tone, clipping, levels)
- [x] `fw` Reverb and noise gate; EQ narrowed to ±6 dB; typed values in the test bench (2026-12-03)
- [x] `fw` Effect library: two models of well-known pedals per kind (compressor, overdrive, distortion, fuzz, octave, filter, chorus, flanger, phaser, tremolo, delay, reverb), 27 effects in all; placeholders deleted, `gain` hidden as the template (2026-12-03)
- [x] `fw` Test bench: presets (save, load, clear) and an autosave that restores the last session (2026-12-03)
- [x] `fw` Test bench interface: concept colours, category colours, drag-and-drop chain in balanced rows, preset loop, live spectrum, Add menu by category (2026-12-03)
- [x] `fw` Looper (C7): global, after the chain, kept across presets; record/play/overdub/stop/clear, 60 s; in the test bench with keys L/K (2026-12-03)
- [x] `fw` Hiss reducer (`hiss`): treble-driven dynamic low-pass plus expander, after compressor and drives; measured on test tones and a guitar recording (2026-12-03)
- [x] `fw` Level pedal (`gain` shown as "Level") and Volume Leveler (`leveler`): equal loudness at the end of the chain, peaks at −3 dBFS (2026-12-03)
- [ ] `fw` `[owner]` Try the hiss reducer on the "glassy clean" chain and set its defaults by ear
- [x] `fw` Tuner (C6): always on, on the dry input, outside the audio callback; adjustable A4 (default 440 Hz); in the test bench beside the spectrum (2026-12-03)
- [ ] `fw` Looper extras: undo the last overdub, half speed, reverse; a second buffer for undo would take another 5.5 MB. On hold until there are footswitches (owner, 2026-12-04)
- [ ] `fw` `[owner]` Decide the looper's footswitch control on the pedal (Q18)
- [ ] `fw` `[owner]` Play through the new effects and note which ones need work (tone, levels, knob ranges)
- [ ] `open` `[owner]` Decide on display names before going public (Q17)
- [ ] `fw` Port the old effects to the API, with tests: boost, overdrive, distortion, fuzz, hiss roll-off, reverb. Port only code the owner wrote, since `old/` was a group project.
- [x] `fw` Chain engine: ordered blocks, per-block bypass with crossfade, the FX loop block, master volume (2026-12-02)
- [x] `fw` Gap-free preset switch with spillover (C3, C4): a spare chain and an 8 ms crossfade; tested (2026-12-04)
- [x] `fw` `[owner]` Decide the spare chain's memory on the pedal (Q19): 64 MB SDRAM (owner, 2026-12-04)
- [x] `fw` Tempo per preset with tap tempo; SYNC (note values) and LFO on every knob (2026-12-04)
- [x] `fw` Output safety limiter at −1 dBFS (2026-12-04)
- [x] `fw` Lab: Report a bug (text file with the whole state and version), version names `SL-…` (2026-12-04)
- [x] `fw` Lab on Windows and macOS (miniaudio) beside Linux (JACK) (2026-12-04)
- [ ] `fw` `[owner]` Check the lab's live audio on Linux after the audio-layer change, before the band practice
- [ ] `fw` `[owner]` Push, then check the first CI run on all three systems; fix what fails
- [x] `fw` Windows lab: the interface's ASIO driver first, WASAPI as the fallback (2026-12-04)
- [x] `fw` Factory presets: the owner's chain, presets and preset loop on the first start of the lab and the plugin (2026-12-04)
- [ ] `fw` `[owner]` Try the Windows lab with ASIO on the owner's PC: round trip shown, by ear against the plugin in Ableton
- [x] `fw` `[owner]` Try the Windows package (lab and plugin) on the owner's Windows PC before sending it (2026-12-04: all works; the plugin in Ableton over ASIO)
- [ ] `fw` `[owner]` Send the pre-alpha packages (`spidola-prealpha-<system>`: the lab, plus the plugin on Windows and Linux) to friends with the quick-start guide
- [ ] `fw` Spidola plugin on macOS: VST3, CLAP and AU turned on in CI (2026-12-09); tick when a Mac user has run it
- [x] `fw` Owner's wish list after band practice (2026-12-06):
  - [x] Share presets: import a preset file from anywhere, open the presets folder from the lab and the plugin (2026-12-06)
  - [x] Mute button (and key) in the lab and the plugin, for talking between songs (2026-12-06)
  - [x] Load a `.nam` file with a file browser; find why dropping one did nothing on Windows (2026-12-06)
  - [x] Leslie (rotary speaker) effect: horn and drum rotors, slow/fast with spin-up, Doppler and level modulation (2026-12-06)
  - [x] Looper count-in (1 or 2 bars) and a built-in metronome (2026-12-06)
  - [x] Output device choice in the lab (2026-12-06)
  - [x] Reorder the preset loop by dragging (2026-12-06)
  - [x] Drop a dragged pedal between two pedals, not only onto one (2026-12-06)
  - [x] Stereo at the end of the chain in the lab and the plugin, one amp per side (2026-12-06)
  - [x] Owner's list of 2026-12-15: modelled amp fitted to a capture, cabinet (built-in or impulse response), Bit Crusher, MIDI in the lab, Settings window with the key list, interface re-check (2026-12-15)
  - [ ] `[owner]` Try the modelled amp against the neural capture by ear; try an impulse response; try MIDI with the friend's drum machine
  - [ ] `fw` Fit more voicings (e.g. the Drive capture of the same rig), and let the user pick among them
  - [ ] `[owner]` Try the new things by ear: Rotary Speaker (speeds, ramp, horn depth), stereo, click and count-in, output choice (also the computer's own on Windows), mute
  - [x] Preset loop in two columns when it fills the height; long names shortened (2026-12-06)
- [x] `fw` `[owner]` The Linux build from source failed on the owner's PC (the CI package worked): it built on a second try (2026-12-06)
- [ ] `fw` Dev board: audio pass-through; measure latency against block size
- [ ] `fw` Controls and display UI
- [ ] `fw` UI simulator on the PC: the same UI code (LVGL) in a desktop window, knobs on mouse and keys. The controls settle once the real buttons, footswitches and knobs are in hand (owner, 2026-12-04)
- [x] `fw` Plugin build (P7): every effect as VST3/CLAP/LV2 through DPF, processing at 48 kHz in 32-sample blocks like the pedal (2026-12-02)
- [x] `fw` One Spidola plugin (VST3, CLAP): the lab's screen, chain and presets in a DAW; the chain saved in the project (2026-12-04)
- [x] `fw` `[owner]` Try the Spidola plugin in Reaper (own download, project at 48 kHz): window, mouse, typing in the preset box, keys (2026-12-04)
- [x] `fw` Neural amp block (C8) in the lab: NAM WaveNet models, own inference code, checked against an independent implementation
- [x] `fw` Amp after the chain, outside the presets (Q21); NAM A2 and multi-size files
- [ ] `fw` Amp on the pedal: CPU on the dev board, model size that fits, models from flash
- [x] `fw` Preset storage: one interface, littlefs for the pedal's flash (tested on the PC, power cuts included), a folder for the lab
- [ ] `fw` Preset storage on the dev board: the QSPI flash driver under littlefs
- [x] `fw` Control protocol over USB and the lab's Send to pedal button (U4), tested against a simulated pedal
- [ ] `fw` USB serial port on the dev board, so Send to pedal reaches a real pedal
- [ ] `fw` Firmware update over USB from the browser (P2)
- [x] `open` Tutorial: "write your first effect" (P4), `docs/tutorial-first-effect.md`
- [x] `fw` CI: GitHub Actions builds and tests every push on Linux, Windows and macOS, and packages the lab (2026-12-04; first run pending)
- [ ] `fw` Release workflow: pushing a version tag builds the lab and the plugin on Linux, Windows and macOS and attaches them to a draft GitHub Release
- [ ] `open` `[owner]` Make the repository public (GitHub → Settings → General → Danger Zone → Change visibility); README rewritten for visitors, docs split (2026-12-09)
- [ ] `fw` `[owner]` First lab and plugin release (1.2.0): a walk-through of tags and releases first; the owner publishes
- [x] `fw` Update notice: at most once a day the lab and the plugin ask GitHub for the latest release and show "x.y.z is available" with a link; an off switch; needs the repo to be public (2026-12-09)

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
- [ ] `open` Downloads on GitHub Releases: firmware binaries, gerbers/BOM/CPL, STEP files, drill templates
- [ ] `open` Build guide with photos; effect SDK tutorial
- [ ] Q8: find out what selling assembled units in the EU requires, before taking orders
- [ ] Order page (a form or an email address)
- [ ] `open` `[owner]` Demo video, then announce in DIY pedal and DSP communities
