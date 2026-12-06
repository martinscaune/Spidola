# Spīdola

An open-source, programmable multi-effect guitar pedal:
- digital effect blocks you can reorder freely,
- an FX loop you can drop anywhere in the chain,
- an SDK, so anyone can write their own effects.

> **Status: Phase 3, schematic in progress** (KiCad 10.0, `hardware/Spidola_V1/`), and Phase 4, the firmware infrastructure runs on the PC. See the [roadmap](docs/roadmap.md).

## 1. Overview
- **Goal:** a pedal the owner wants to play with and program. It is shared openly, so others can build it, modify it, or order an assembled unit from the owner.
- **Three parts:** electronics (`hardware/`), mechanical (`mechanical/`) and code (`firmware/`, `tools/`). A website comes in Phase 6.
- **v1 features and targets:** [docs/requirements.md](docs/requirements.md)
- **Task lists:** [docs/roadmap.md](docs/roadmap.md)
- **Hardware architecture and chip selection:** [docs/hardware.md](docs/hardware.md)
- **Hardware versions:** what v1 can do and what waits for v2, in [docs/versions.md](docs/versions.md)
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
- **Firmware on the PC** (core, effects, tests, WAV simulator, test bench and the Spidola plugin), from the repo root:
  ```
  cmake -S firmware -B build -G Ninja
  cmake --build build
  ctest --test-dir build --output-on-failure
  ```
  - Outputs:
    - `build/sim/lab/spidola-lab`: the graphical test bench, live through the audio interface;
    - `build/sim/spidola-sim`: the WAV simulator;
    - `build/bin/`: the Spidola plugin, `spidola.vst3` and `spidola.clap`: the lab's screen and chain inside a DAW. `-DSPIDOLA_EFFECT_PLUGINS=ON` also builds one plugin per effect.
  - Configuring downloads DPF, Dear ImGui and the SDL3 headers, all at pinned versions. `-DSPIDOLA_PLUGIN=OFF` and `-DSPIDOLA_LAB=OFF` leave them out.
  - The lab's fonts are in the repo; to remake them: `python3 -m venv .venv && .venv/bin/pip install -r tools/requirements.txt && .venv/bin/python tools/lab_fonts.py`.
  - At run time the lab needs SDL3 and PipeWire's JACK library. Fedora installs both by default, and no development packages are needed.
  - The plugin's window needs the OpenGL and X11 development files: `sudo dnf install mesa-libGL-devel libX11-devel` on Fedora. Without them, configuring skips the plugin with a warning.
  - **DAW on Linux:** use the DAW's own download, not a Flatpak (Flathub's Reaper, for example). A Flatpak DAW runs on an older C library (glibc 2.42 in the 25.08 runtime) than Fedora 45 builds for (the plugin needs 2.43), so it skips the plugin without a message. Start Reaper with short audio cycles, as the lab asks for itself: `PIPEWIRE_QUANTUM=64/48000 /opt/REAPER/reaper` (otherwise PipeWire's 1024-frame default adds about 40–60 ms). In Reaper: **Options → Settings → Plug-ins → VST**, add the full path of `build/bin`, **Re-scan**, then search the FX list for "Spidola". More in [docs/firmware.md](docs/firmware.md) §6.
  - Windows and macOS: the lab's audio goes through miniaudio (fetched at a pinned version); on Windows the lab tries the interface's ASIO driver first (Steinberg's ASIO SDK, fetched at configure time). Build with `-DSPIDOLA_FETCH_SDL=ON` to compile SDL3 into the program; on Windows use MSYS2 UCRT64 (GCC, CMake, Ninja). `-DSPIDOLA_LAB_MINIAUDIO=ON` uses miniaudio on Linux too.
  - **CI:** `.github/workflows/build.yml` builds and tests Linux, Windows and macOS on every push and packages the lab for each, with the Spidola plugin on Linux and Windows (the run's "Artifacts", `spidola-prealpha-<system>`). The tester guide inside each package is [docs/lab-quickstart.md](docs/lab-quickstart.md).
  - How to add an effect and how to play through it: [docs/firmware.md](docs/firmware.md).
- The pedal and dev-board firmware build comes with the dev board.
- Tool versions: KiCad 10.0 (project `hardware/Spidola_V1/`); GCC 16.2 and CMake 4.3 (host build, tested on Fedora); ARM compiler (arm-none-eabi-gcc, version set with the first firmware build); Python 3.14 (`.venv/`, packages in `tools/requirements.txt`).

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
| 2026-12-02 | **Neural amp models:** v1 runs only small models (GRU size 8–10 or NAM nano-class, ≈ 40 % CPU) and keeps them a Could (C8); full-size models move to v2. | owner ("if it's not in scope, add it to v2") |
| 2026-12-02 | **Plugin build (P7):** the effects also build as a VST3/CLAP plugin from the same code, for testing before the hardware exists. **Version file:** [docs/versions.md](docs/versions.md) tracks what v1 can do and what waits for v2. | owner |
| 2026-12-03 | **Effect library:** model two well-known pedals per kind of effect (not functions such as the gate or tuner). The placeholder effects `drive`, `tremolo`, `delay` and `filter` are deleted; `gain` stays as the hidden template. | owner |
| 2026-12-03 | **Test bench presets and autosave:** the lab restores the last session on start. | owner |
| 2026-12-03 | **Test bench interface:** the concept art's colours, one colour per effect category; pedals selected by click and moved by drag; one or two balanced rows joined by a cable; a preset loop (keys 1–9, Space for the last two); a live spectrum; Add menu by category. Effect names include the kind of effect (e.g. "Screamer Drive", like "GoldenDrive"). Replaces the card layout. | owner |
| 2026-12-03 | **12 blocks per chain**, 2 MB of SDRAM each (24 MB of 32 MB). Replaces 8. | owner |
| 2026-12-03 | **Test-bench fonts:** Roboto for text, Climate Crisis (YEAR 2015, as in the concept art) for the name. | owner |
| 2026-12-03 | **Tuner (C6):** always on, on the dry input, outside the chain; detection runs in the main loop below audio priority, so it adds no latency. Reference A4 = 440 Hz by default, adjustable 415–466 Hz. In the test bench beside the spectrum. | owner |
| 2026-12-04 | **Tempo per preset**, with tap tempo; time and rate knobs can sync to note values, and any knob can have an LFO (rate in Hz or note values). | owner |
| 2026-12-04 | **Gap-free preset switch with spillover** (C3, C4): presets load into a spare chain and crossfade in 8 ms; delay and reverb tails ring on. | proposal accepted by the owner |
| 2026-12-04 | **Output safety limiter** at −1 dBFS after the looper, so nothing clips by accident. | proposal accepted by the owner |
| 2026-12-04 | **Bug reports in the lab:** one text file with the user's description, the whole app state and the version; no audio or screenshot. | owner |
| 2026-12-04 | **Lab versions:** `SL-<platform><major>.<features>.<fixes>`, platform L Linux, W Windows, M macOS; fixes raise the last number, new features the middle one, the first follows the pedal. Starts at 1.0.0. | owner |
| 2026-12-04 | **SDRAM 64 MB in v1** (IS42S16320F-7TL, same footprint as the 32 MB W9825G6KH-6I), so the pedal keeps a spare chain for the gap-free preset switch: 2 × 24 MB slots + 5.5 MB looper = 53.5 MB. Answers Q19; replaces "32 MB for v1, 64 MB for v2" (2026-11-29). +$12 per unit. | owner |
| 2026-12-04 | **The lab offers only audio interfaces:** the computer's own sound chip, webcams and Bluetooth are hidden (toggle `ONLY_INTERFACES`). | owner |
| 2026-12-04 | **Not in the software for now:** expression pedal (U6; the EXP jack stays on the PCB), Python measurement tools, looper extras (need footswitches). **MIDI preset changes (U7) move to v2**, after the real pedal is tested. | owner |
| 2026-12-04 | **Preset storage:** littlefs over the whole 16 MB QSPI flash on the pedal, a folder in the lab; one text format for both. The EXP jack stays on the PCB; its software waits. | owner ("Yes the file system do that!") |
| 2026-12-04 | **Neural Amp in the lab:** Neural Amp Modeler's `.nam` files (WaveNet), run by our own code so the pedal can use it later; on the pedal only if the dev board shows it fits. Replaces "a small GRU model through RTNeural". | owner ("for the lab … definitely a yes") |
| 2026-12-04 | **The amp sits after the chain, outside the presets** (answers Q21): one model, never reloaded or doubled by a preset switch. Replaces "Neural Amp as a block in the chain" (same day). | proposal accepted by the owner ("what would you recommend? just do that") |
| 2026-12-04 | **Computer editor, first step:** a Send to pedal button in the lab, over a text protocol on a USB serial port (docs/usb-protocol.md). | owner ("just something like a button that sends a configuration to pedal") |
| 2026-12-04 | **The lab runs on Windows, macOS and Linux:** miniaudio on Windows and macOS, JACK on Linux; GitHub Actions builds all three. | owner |
| 2026-12-03 | **Level pedal:** `gain` is shown in the menus as "Level" (±24 dB) and stays the template for new effects. Replaces "`gain` stays as the hidden template" (same day). | owner |
| 2026-12-03 | **Volume leveler:** an automatic level block for the end of the chain. Loudest peaks at 70 % of full scale (−3 dBFS), no unintended clipping (owner); loudness matched to −23 dBFS RMS so clean and driven sounds are equally loud (proposal), measured over 3 s while playing. | owner, with a proposal accepted |
| 2026-12-03 | **Hiss reducer:** a utility effect against the hiss that compressors and drives raise: a dynamic low-pass opened by the treble of the playing plus a gentle expander (Hush-style), no added latency. A spectral (FFT) denoiser was not chosen: it would add 10–20 ms. | owner |
| 2026-12-03 | **Looper (C7):** global, outside the chain and the presets, after the chain by default (as Kemper's "post"), so a backing loop keeps its tone when presets change; one button for record/play/overdub, plus stop and clear; 60 s at 16 bits in SDRAM. "Before the chain" stays as a toggle. | proposal accepted by the owner ("do what is a good practice") |
| 2026-12-02 | **Firmware libraries:** DPF for the plugin build, LVGL for the UI, RTNeural for small neural models. | proposal accepted by the owner |
| 2026-12-04 | **ASIO is the Windows lab's default:** the interface's own ASIO driver first, WASAPI only when no driver starts (toggle `USE_ASIO`). Replaces WASAPI as the Windows audio (same day). | owner ("it should be the default actually for windows") |
| 2026-12-04 | **Factory presets:** the lab and the plugin start with the owner's chain, presets and preset loop on a computer that has none yet; users build from there. | owner |
| 2026-12-06 | **Stereo only at the end, in the lab and the plugin:** the chain stays mono like the pedal; delays, reverbs, chorus and the rotary speaker get a stereo output. The v1 pedal stays mono. | owner |
| 2026-12-06 | **Stereo with two amps** (answers Q23): stereo effects add a side signal at the end of the chain; on the computer each side then runs through its own copy of the amp model, its own looper and limiter. The effects stay as they are; the pedal stays mono. | owner ("couldnt we just technically simulate 2 amps one for each stereo side") |
| 2026-12-06 | **The computer's own outputs on Windows and macOS** (answers Q22): offered in the output menu (on Windows, picking one leaves ASIO for WASAPI); Linux keeps interface outputs only; inputs stay interface-only everywhere. Changes the interface-only rule (2026-12-04) for outputs. | owner |
| 2026-12-06 | **Sharing presets:** a preset is its `.txt` file; the lab and the plugin get Import (file browser or drop) and Open the presets folder. Importing never overwrites a different preset. | owner |
| 2026-12-06 | **Work order for the practice wish list:** mute, `.nam` file button, preset import, drag between pedals and the preset loop, output choice, count-in and click, rotary speaker, then stereo. | owner |
| 2026-12-04 | **One Spidola plugin:** the plugin is the whole chain with the lab's screen, the lab's presets and preset loop, and its chain saved in the DAW project. No amp or looper in it: in a DAW the owner uses NAM's own plugin and the DAW's looping. Replaces one plugin per effect (2026-12-02, P7) as what the build makes; per-effect plugins stay behind `-DSPIDOLA_EFFECT_PLUGINS=ON`. | owner |

## 5. Issues found
Errors in the old files, datasheets and libraries. They are lessons for the new design, not things to fix.
- `old/…/BOM.xlsx`:
  - The ADC is an ADS127L01, a single-channel precision measurement ADC (about €13 each). The FX loop needs 2 inputs, so this means 2 ADCs plus a separate DAC (TAD5112). One 2-in / 2-out audio codec does the same job for less.
  - The BOM pairs an STM32H743 with a Teensy 4.1 just for the UI, which is two powerful MCUs. To be re-evaluated in Phase 2.
- `old/live_testing/main.c`:
  - The effect order is hard-coded in the audio callback. The new chain engine makes the order data instead (C1).
  - The settings are a `volatile` struct read by the callback. `volatile` does not make multi-field updates safe: the callback can see half-updated settings. The new rule is atomics or a lock-free queue.
  - If PortAudio delivers more than 256 frames, the callback processes only 256 and leaves the rest of the output buffer unwritten, which gives clicks or garbage.
- PipeWire with Intel SOF laptop audio (`hw:sofsoundwire`, Fedora, 2026-12-04): with the lab's 64-frame cycles on the laptop's own speakers, the ALSA device falls into an endless "snd_pcm_avail after recover: Broken pipe" loop and stays there after the lab quits; new audio clients then wait forever. Only restarting PipeWire clears it. A USB interface (Focusrite) at 64 frames is fine.
- LMR51430 datasheet (SLUSEF4A): page 1 and Figure 6-1 name the package DBV (SOT-23, 1.45 mm high), but every orderable part and the package drawing are DDC (SOT-23-THIN, 1.1 mm max). Use the DDC drawing (pages 30–32) for the footprint.

## 6. Open questions
- **Q2 Name check.** Before the website or any print, search TMview for SPIDOLA in classes 9 (electronics) and 15 (musical instruments).
  - Known clash: Demedash Effects sold a "Spidola" fuzz pedal (2020, now sold out). It is a small maker's model name, not a brand.
  - Names rejected earlier: "Holy Grail" (Electro-Harmonix reverb line) and "Pedalboard" (Spotify's Python library).
- **Q7 Mechanical CAD tool.** The old `Pedalis.STL` looks like a SolidWorks export. Native files are fine, but every part is also published as STEP. FreeCAD would let others edit the native files too.
- **Q15 Enclosure.** Recommended: Hammond **1590XX**, 145 × 121 × 39 mm with lid (Tayda sells the same size, with custom drilling and UV printing). Inside the top face it leaves about 135 × 111 mm. That fits the 3.5" display (85 × 56 mm), a two-column knob block beside it, and the two footswitches below. Too small: 1590J (145 × 95 mm), because the display plus the footswitch row needs about 110 mm of depth. Bigger fallback: 1590DD, 188 × 120 mm but only about 33–37 mm tall. Confirm the height with the measured footswitch.
- **Q8 Selling assembled units in the EU.** It needs CE marking (EMC and RoHS), WEEE registration and invoicing/VAT. With no radio in v1, the Radio Equipment Directive does not apply. This affects Phase 2: an EMC-friendly layout.
- **Q17 Effect display names.** Several names are close to product trademarks (Phase 90, Octavia, Centaur, CE Chorus, Mistress; less so Screamer, Muff, Dyno Comp, Face Fuzz, Dist One). Fine while the repo is private; before it goes public or units are sold, pick generic names (e.g. "Script Phaser", "Octave Fuzz") or confirm the current ones. Ids can stay.
- **Q18 Looper on the pedal.** The two footswitches already scroll and select presets. Options for the looper: hold a footswitch to enter a looper mode (FS1 record/play/overdub, FS2 stop, hold to clear), an external footswitch on the EXP jack, or MIDI. Decide before the UI design (Phase 4).
- **Q20 USB IDs.** Every USB device reports a vendor ID (VID) and product ID (PID); computers use them to pick a driver and to find a device. Vendor IDs are sold by the USB-IF (about $6000), so a made-up number may belong to someone else's product. Proposal: on the dev board, keep the STM32 USB library's default serial-port IDs (ST's VID 0x0483, PID 0x5740), which every system already knows. Before units are sold or the repo goes public, ask pid.codes for a free PID under its open-source VID 0x1209 (needs the public repo; an outward action for the owner). Until then the lab finds the pedal by its product name and its answer to `hello` ([docs/usb-protocol.md](docs/usb-protocol.md)).
- **Q16 Processor for v2.** Needed if full-size neural amp models are a v2 goal: a faster Cortex-M7 (NXP i.MX RT1170, 1 GHz), a Cortex-M55 with vector instructions (ST STM32N6), or a Linux application processor (slow boot, conflicts with H6). See [docs/versions.md](docs/versions.md) §3.

## 7. Third-party
- `hardware/lib/`: footprints AO3407A, SMAJ20A and LMR51430YFDDCR, and STEP models for FC68148, AO3407A (the maker's AO3400A model, same SOT-23 body), SMAJ20A, LMR51430 (TI DDC6) and TAC5242 (TI RGE24). Downloaded by the owner from part libraries and maker sites. **Source and license to be confirmed before the repo goes public** (SnapEDA/SnapMagic parts are CC BY-SA 4.0 with their Design Exception 1.0; maker STEP files follow each maker's terms).
- **DPF** (DISTRHO Plugin Framework, ISC): builds the plugins in `firmware/platform/plugin/`; its pugl submodule (ISC) opens the plugin's window. Fetched at configure time from github.com/DISTRHO/DPF, pinned to commit 4238e1c; not stored in the repo.
- **Dear ImGui** (MIT): the interface of the test bench and the plugin, `firmware/sim/lab/`. Fetched at configure time, tag v1.92.9b; not stored in the repo.
- **Roboto** (Google, SIL OFL 1.1) and **Climate Crisis** (The Climate Crisis Project Authors, SIL OFL 1.1): the test bench's fonts in `firmware/sim/lab/fonts/`, with their licence texts. Made from a pinned Google Fonts commit by `tools/lab_fonts.py` (Climate Crisis fixed at YEAR 2015, both cut to Latin).
- **fontTools** (MIT): used by `tools/lab_fonts.py`.
- **SDL3** (zlib): window and drawing for the test bench. The installed library is used; if its development package is missing, the 3.4.20 release headers are fetched at configure time (or the whole library, built in, with `SPIDOLA_FETCH_SDL`). Not stored in the repo.
- **littlefs** v2.11.3 (BSD-3-Clause, Arm and the littlefs authors): the preset file system in flash, `firmware/core/preset_store.cpp`. Fetched at configure time; not stored in the repo.
- **nlohmann/json** v3.12.0 (MIT): reads `.nam` model files in the lab (`firmware/sim/nam_file.cpp`). Fetched at configure time; not stored in the repo.
- **Neural Amp Modeler** (NeuralAmpModelerCore, MIT, Steven Atkinson): the `.nam` file format, the reference our WaveNet code was written and checked against, and its fast-tanh formula (off by default) in `firmware/core/wavenet.cpp`. No NAM code is copied otherwise. `.nam` model files are the users' own; each has its author's licence.
- **ASIO SDK** 2.3.4 (Steinberg; dual licence, Steinberg's ASIO licence or GPL-3.0, we use GPL-3.0; the host helper files are BSD-3-Clause): the Windows lab's ASIO driver access. Fetched at configure time from download.steinberg.net with a SHA-256 check; not stored in the repo. "ASIO" is a Steinberg trademark.
- **miniaudio** 0.11.26 (public domain or MIT-0, our choice): the test bench's audio on Windows and macOS. Fetched at configure time; not stored in the repo.
- Firmware candidates: libDaisy and DaisySP (MIT), STM32CubeH7 (BSD-3), LVGL (MIT), RTNeural (BSD-3) and NeuralAmpModelerCore (MIT) for neural models. All are compatible with our licenses.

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
- **2026-12-01**
  - Added `mechanical/design/top-panel-template.svg`: a 1:1 template for the top-panel artwork on the 1590XX (screen window, knobs, buttons, footswitches, LEDs, safe area), plus its 300 dpi PNG export.
- **2026-12-02**
  - Added `docs/versions.md`: v1 at a glance, its CPU, latency and memory budgets, neural amp models (what fits on v1, what needs v2), one code base for pedal, PC and plugin, and the v1/v2 feature list.
  - Owner decisions: full-size neural amp models are v2, small ones stay a Could in v1 (C8); new requirement P7, a VST3/CLAP plugin build of the effects. New Q16 (v2 processor).
  - Firmware infrastructure (Phase 4), see [docs/firmware.md](docs/firmware.md):
    - CMake host build, `.clang-format`.
    - Core: effect API, parameters (atomic targets, 20 ms smoothing), slot arena, chain engine (8 slots, 5 ms bypass crossfade, master volume), FX loop block.
    - Registry generated from one CMake list; `gain` as the reference effect.
    - Tests: `core_test` and `effects_test` (every registered effect: finite, bounded, bypass = identity, CPU).
    - WAV simulator `spidola-sim`, and DPF plugins: every effect as VST3, CLAP and LV2.
  - Measured on the development PC, not the pedal: `gain` takes 0.044 µs per 32-sample block (0.007 % of the 667 µs block). The plugins add 32 samples (0.67 ms) of latency and report it to the host; the simulator adds none. A test host confirmed it: the CLAP plugin's output is its input delayed by exactly 32 samples, with 100-sample host buffers. Pedal CPU and latency numbers come with the dev board.
  - Four first effects: `drive` (tanh soft clipper and tone), `tremolo`, `delay` (1 s line in the slot's SDRAM) and `filter` (resonant state-variable low-pass). Checked with test signals: the delay echo lands at exactly 100.0 ms; the filter cuts a 5 kHz tone by 40.6 dB at a 500 Hz cut-off; tremolo at full depth swings 0 to full; drive peaks at 1.0. Each also became its own VST3/CLAP/LV2 plugin.
  - CPU on the development PC per 32-sample block (667 µs): drive 0.20 µs, tremolo 0.15 µs, delay 0.15 µs, filter 0.23 µs, all under 0.04 %. Pedal numbers come with the dev board.
  - Added `spidola-lab`, the graphical test bench (Dear ImGui on SDL3, audio through PipeWire's JACK): chain cards with sliders, bypass, reordering and an add card; meters, CPU, latency; live input or a looped WAV file.
    - It adds no delay of its own when the audio cycle is a multiple of 32 frames.
    - Tested on the owner's Fedora: it builds without development packages, connects to PipeWire at 48 kHz, and renders. PipeWire's default cycle is 1024 frames (21 ms); `docs/firmware.md` §6 shows how to shorten it while playing.
  - The chain-from-arguments code is now shared by `spidola-sim` and `spidola-lab` (`firmware/sim/chain_args.cpp`).
- **2026-12-03**
  - New effects: `golden_drive` (model of the owner's two-op-amp MOSFET overdrive, from the owner's schematic), `centaur` (light model of the Klon Centaur circuit after ElectroSmash's analysis), `eq` (7-band graphic, ±12 dB, plus level). Shared circuit-model parts added to `core/dsp.h`.
  - Measured with a 220 Hz tone at −20 dBFS: GoldenDrive THD 1.4 % → 25 % from gain 0 to 100 %, Centaur 4.8 % → 39 %; EQ +12 dB at 800 Hz measures +12.0 dB, ±2.5 dB one octave away. CPU on the development PC: 0.81, 0.73 and 0.25 µs per 32-sample block (≤ 0.12 % of 667 µs). Pedal numbers come with the dev board.
  - Owner found ≈ 64 ms of delay in `spidola-lab`: PipeWire's default 1024-frame cycle (3 × 21.3 ms). The lab now asks PipeWire for 64-frame cycles while it runs.
  - New effects: `reverb` (Freeverb structure, public domain: decay 0.7 s to over 6 s, tone, mix, pre-delay) and `gate` (default threshold −72 dBFS, 40 dB range). Checked: a −60 dBFS note passes the gate unchanged, hiss after a note drops by ≈ 37 dB. CPU on the development PC: 0.36 and 0.13 µs per block.
  - Owner request: EQ bands narrowed to ±6 dB for finer steps; the test bench has a box beside every slider for typing exact values.
  - Owner request: a library of effects that imitate well-known pedals, two per kind, 27 in all (table in [docs/firmware.md](docs/firmware.md) §5): compressors (Dyna Comp, LA-2A style), overdrives (TS808 plus GoldenDrive and Centaur), distortions (RAT, DS-1), fuzzes (Fuzz Face, Big Muff), octaves (Octavia, OC-2), filters (Cry Baby, Mu-Tron III), choruses (CE-2, Small Clone), flangers (A/DA, Electric Mistress), phasers (Phase 90, Uni-Vibe), tremolos (opto, harmonic), delays (BBD, tape), reverbs (room, spring, Dattorro plate). Shared parts added to `core/dsp.h`: delay line, all-pass, state-variable filter, envelope follower, LFO phase.
  - Placeholders `drive`, `tremolo`, `delay`, `filter` deleted; `gain` hidden from menus as the template (`EffectInfo::hidden`). The Freeverb effect is now shown as "Room".
  - Default levels set so that each effect matches the input level within ±0.5 dB on plucked notes; THD, octaves, echo times, RT60, compression and the wah sweep measured (firmware.md §5). CPU on the development PC: at most 2.3 µs per block (0.35 %, Vibe).
  - Test bench: presets (save, load, clear) as text files in `~/.config/spidola/`, and an autosave that restores the last session. The chain parser takes `bypass=1`, and `Engine::snap()` now also jumps bypass fades.
  - New Q17: effect display names and trademarks.
  - Owner request: new test-bench interface (firmware.md §6): concept-art colours, category colours, click-to-select and drag-to-move pedals with on/off lights, a settings panel for the selected pedal, one or two balanced rows with a return cable, an Add menu by category, a preset loop (1–9 and Space) and a live spectrum (4096-point FFT of input and output).
  - Effect names now say what kind of effect they are ("Screamer Drive", "Muff Fuzz", "Plate Reverb" …), and every effect has a category (`EffectInfo::category`, checked by `core_test`).
  - Owner request: the test bench uses Roboto for text and the concept art's Climate Crisis lettering (YEAR 2015) for the name; `tools/lab_fonts.py` makes both from a pinned Google Fonts commit.
  - Owner decision: 12 blocks per chain (was 8). In the lab 12 pedals make two rows of 6; pedals shrink when the window is too narrow.
  - Owner question: where is the looper, and how do the big units keep a backing loop when presets change? Researched Kemper (global looper, Post keeps the loop) and Line 6 Helix (looper block per preset, loops break across presets). Added a global looper (`core/looper.h`) after the chain, outside the presets: record, play, overdub, stop, clear, loop level, 60 s at 16 bits (5.5 MB of SDRAM). Test in `core_test`. In the lab: a looper panel and keys L/K; the loop keeps playing while presets load.
  - New Q18: looper controls on the pedal's two footswitches.
  - Fixed (owner report): Space switched 1 → 2 → 1 and then stayed on 1. The preset loader took the "previous preset" name by reference and overwrote it while loading; it now takes a copy.
  - Owner request: progress bars at the top of `docs/roadmap.md`: overall, software, hardware, enclosure and open source, each up to v1 with a v2 stretch after it. Every task now carries an area tag; `tools/roadmap_progress.py` counts the ticked tasks and redraws the bars. Added two enclosure tasks (concept art and template, done; enclosure drawing with STEP and drill template) and split "assemble and drill" into a hardware and an enclosure task.
  - Owner request: an always-on tuner beside the spectrum (`core/tuner.h`, YIN with a full-rate refinement; firmware.md §4). It reads the dry input outside the audio callback, so the audio path is unchanged. Tested from 41 Hz to 988 Hz within 1 cent; 0.77 ms per estimate on the development PC. Reference pitch window (A4 = 440 Hz by default, 415–466 Hz), saved in `~/.config/spidola/tuner.txt`. Lab window now 1500 px wide.
  - Owner question: soft notes through a compressor bring up a lot of hiss. Measured: −70 dBFS hiss leaves Dyno Comp → Screamer Drive at −45.3 dBFS. New effect `hiss` (Hiss Reducer, Utility): treble-driven dynamic low-pass plus a 1:2 expander. With Smooth Comp → Screamer before it: hiss alone −9.6 dB, hiss above 6 kHz under a soft note −21.3 dB, the note unchanged (firmware.md §5). 0.70 µs per block on the development PC. Answered also: the Graphic EQ is in the Add menu under Filter.
  - Owner request: Level and volume-equalizer pedals, because one preset was loud and another could not be brought up with the volume. `gain` is now visible as "Level" (±24 dB). New `leveler` (Volume Leveler, Utility): RMS towards −23 dBFS over 3 s while playing, peaks capped at −3 dBFS with a soft knee. Measured: four different chains at input levels from −18 to 0 dB all end at −23.0 to −24.0 dBFS RMS, highest peak −4.0 dBFS (firmware.md §5). 0.22 µs per block on the development PC.
- **2026-12-04**
  - Owner request: do all the software that does not need the hardware, plus a bug-report button for testers, tempo and ms on one knob, and time-driven modulation (the wah was unusable without a foot).
  - Tempo per preset (`tempo=` in presets), tap tempo (key T). SYNC on every knob in ms or Hz: note values 1/1 to 1/32, dotted and triplet. LFO on every knob: sine, triangle, ramp, square, 0.05–20 Hz or one cycle per note value, between two values (`core/automation.h`, firmware.md §4). Tested in `core_test`.
  - Gap-free preset switch with spillover (`core/chain_switch.h`): no sample changes when switching between identical chains; a delay's echo rings on after a switch. CPU while a tail rings: 7.1 µs per block for a five-block chain (4.0 alone) on the development PC; no added latency. New Q19: the spare chain's memory on the pedal.
  - Output safety limiter at −1 dBFS after the looper: 0.07 µs per block, transparent below the ceiling. The leveler's soft knee is now the shared `soft_ceiling()`.
  - Lab: Report a bug (one text file in `Documents/Spidola reports/`), version `SL-L1.0.0` with the git commit, tempo and Tap above the chain, SYNC and LFO beside each knob.
  - Lab on Windows and macOS: the audio layer split into `audio.h` with JACK (Linux) and miniaudio (Windows WASAPI, exclusive first; macOS Core Audio) behind it; settings folders per system; UTF-8 paths. Checked on Linux with both layers (miniaudio through PulseAudio at 48 kHz); Windows and macOS are built only by CI so far.
  - GitHub Actions: build, test and package for Linux, Windows and macOS. Tester guide: `docs/lab-quickstart.md`.
  - Owner decision: platform letter M for macOS (was I): versions read `SL-M1.0.0`.
  - Owner decision: 64 MB SDRAM in v1; Q19 closed. Parts list: S4 (IS42S16320F-7TL) qty 1, S3 (W9825G6KH-6I) qty 0 as the fallback; signal-sheet total $90.68.
  - Fixed (owner report): the lab froze after switching to the laptop's own input and then would not open. Cause: the laptop's sound chip fails at 64-frame cycles and stalls PipeWire, and the lab waited for it forever (seen in a backtrace: `jack_client_open`). Every JACK call that waits for PipeWire now has a 3 s limit; if PipeWire does not answer, the window opens anyway and shows the restart command.
  - Owner request: the lab offers only audio interfaces. Linux: cards that udev puts on a bus other than USB are hidden, and the lab starts its audio only when an interface with an input and an output is plugged in; checked on the development laptop without an interface (the lab opens, says "no audio interface found", PipeWire stays clean). Windows and macOS: hidden by name, and an input needs an output on the same hardware.
  - Owner decisions: no expression pedal, measurement tools or looper extras for now; MIDI preset changes in v2 (versions.md).
  - Preset storage (`core/preset_store.h`): one interface; littlefs v2.11.3 for the pedal's flash, no heap; the lab now saves and loads through a folder store. Tested on a simulated 16 MB NOR flash: save, replace, list, delete, remount; a power cut at each of the 14 program steps of a 3 KB save always left the old preset intact. 100 saves of an 83-byte preset: 88 KB of flash in use, 29 block erases.
  - Owner check: the Scarlett shows up in the lab and works with the interface-only filter.
  - Neural Amp (`effects/neural_amp/`, Amp category): plays Neural Amp Modeler `.nam` captures (WaveNet A1) with our own inference code. Matches an independent numpy implementation to −112 dB on NAM's example models. NAM's standard model: 60 µs per block (9 %) on the development PC, 0.8 MB of memory. In the lab: drop a `.nam` file on the window. New Q21.
  - USB control protocol (`core/control.h`, docs/usb-protocol.md): hello, list, get, save, load, delete over a USB serial port; tested in `core_test`, byte by byte. The lab's Send to pedal button (`sim/lab/pedal_link.cpp`, Linux, macOS, Windows) saved and played a preset on a simulated pedal (the real control code on a pseudo-terminal). New Q20.
  - Tutorial: `docs/tutorial-first-effect.md`, a Bit Crusher from an empty folder to the lab; every step built and run (tests pass; 5 levels at 3 bits, 8-sample hold; 0.17 µs per block).
  - Owner report: their amp capture ("VX TB30 … CAB FREE", NAM 0.7) was refused. It is the newer A2 layout in a two-size container. Added A2 (per-layer kernels, LeakyReLU, head convolution) and multi-size files; refused options are named in the message. The owner's capture matches the numpy reference to −121 dB; 26 µs per block full size, 7.3 µs small size (1871 weights, the size that may fit the pedal).
  - The Neural Amp effect became the amp stage (`core/amp.h`): after the chain, before the looper, outside the presets, with on/off, Input and Level, click-free model changes; its own panel in the lab. Test in `core_test` against a plain whole-signal WaveNet. Q21 answered; Q20 explained with a proposal.
  - Owner report: Reaper found no Spidola plugins. Two causes: Reaper from the app menu was the Flatpak, whose C library (glibc 2.42) is older than the one the plugins need (2.43), so it skipped them silently; and the build made one plugin per effect, while the owner wanted one plugin like the lab. Use Reaper's own download (`/opt/REAPER`).
  - Owner decision: one Spidola plugin with the lab's window (VST3 and CLAP). The lab's screen moved into `sim/lab/lab_ui.*`, shared by the lab and the plugin (`platform/plugin/spidola/`); the lab looks and works as before. The plugin keeps its chain in the DAW project, shares presets, the preset loop and the tuner pitch with the lab, warns when the project is not at 48 kHz, and has no amp or looper.
  - Checked with a test host: 32 samples (0.67 ms) of latency, reported to the DAW; an empty chain gives the input back bit-exact, one block later, with 100-sample host buffers; a chain set through the project state is saved back with all its knobs. Screamer Drive → Analog Delay → Plate Reverb: 3.3 µs per block (0.5 %) on the development PC. The window itself is untested here (no X display in the build sandbox).
  - Fixed on the way: pausing the audio for an edit no longer gives up after 500 ms; it now waits only while the audio thread is inside a cycle, so an edit can never overlap a cycle.
  - Owner report: the plugin in Reaper worked but had a large delay. Measured: PipeWire ran Reaper at its default 1024-frame cycle (21.3 ms); the lab asks for 64 frames, Reaper does not. Fix: start Reaper with `PIPEWIRE_QUANTUM=64/48000`. The plugin itself adds 0.67 ms.
  - Owner request: a pre-alpha package for friends, for the lab and for DAWs. CI now builds the plugin on Windows too (linked statically, as the lab) and puts `plugin/spidola.vst3` and `plugin/spidola.clap` beside the lab in the Linux and Windows packages, named `spidola-prealpha-<system>`. macOS gets the lab only (the plugin is not built there yet). The testers' guide has a new "In a DAW" section: install folder, ASIO with 64–128-sample buffers on Windows, short PipeWire cycles on Linux, 48 kHz, arming and monitoring a track. The Windows plugin is built by CI only, not yet tried on a Windows PC.
  - First CI runs failed. Linux: SDL 3.4, built from source, also needs the XTest development package (`libxtst-dev`), which the workflow did not install; added. Windows: DPF already defines `NOMINMAX`, so the plugin's own definition clashed; now guarded. macOS: Clang refuses an array sized by `REGISTRY_SIZE` (known only at link time; GCC allowed it silently), in the Add effect menu since the first lab; now a vector. Checked locally with `-Wvla -Wpedantic`: no other warnings in our code. Then macOS only: Clang flagged `QUANTUM` (PipeWire, used only on Linux) as unused; it is now defined on Linux only. Linux and Windows, plugin included, built and passed.
  - Owner report: the Windows lab sounded much slower than its 16 ms. WASAPI adds Windows' own buffering, which the lab cannot see, while the Scarlett's ASIO driver gives 7.8 ms round trip at 64 frames; the plugin in Ableton over ASIO had no audible delay. Owner decision: the Windows lab now uses the interface's ASIO driver first (Steinberg's ASIO SDK 2.3.4): 48 kHz, the buffer set in the interface's control panel, every input listed, the output on the first two outputs; the round trip shown is the driver's own figure. Interfaces' drivers are tried before ASIO4ALL or FlexASIO, built-in chips are skipped, and if none starts the lab falls back to WASAPI and says why in the status line. Built for Windows only by CI; to be tried on the owner's PC.
  - Owner request: factory presets. The owner's Linux presets (Default_1, default, Fuzz, mayer), preset loop and last chain (Noise Gate → GoldenDrive → Plate Reverb) are built into the lab and the plugin (`sim/lab/factory/`, embedded by `sim/embed.cmake`, which now also embeds the plugin's fonts). On a computer with no presets folder the first start installs them and shows that chain; existing presets are never touched. New test `factory_test`: every factory file loads and the loop names only existing presets. Checked with an empty settings folder: presets and loop match the owner's, and the plugin's state starts with the same chain.
  - CI on Windows: `factory_test` failed, because Git on Windows checked the factory files out with CRLF line endings and the loop names kept a `\r`. The lab would have shown the same broken preset loop. `.gitattributes` now keeps the factory files LF on every system, and the lab drops a trailing `\r` when it reads `loop.txt` (also for a loop edited in Notepad).
- 2026-12-06
  - Owner's wish list after band practice, in the owner's order (roadmap):
  - Mute button and key M in the lab and the plugin: a 5 ms fade, then silence; the tuner still listens. Measured: 240 samples of fade, largest step 0.002, back to full level on unmute.
  - The amp's **Load model...** button (a file browser). Dropping a `.nam` on the Windows lab did nothing for the owner; likely cause: dragging the file straight out of a zip in Explorer gives no real file. The browser works either way.
  - Preset sharing: Load → Import a preset file... and Open the presets folder, in the lab and the plugin; a dropped `.txt` imports too. Checked: an import is byte-identical, importing it again adds nothing, a different preset of the same name becomes "Name 2", a broken file is refused and not saved.
  - Chain: a dragged pedal drops into the gap nearest the mouse, shown by an orange bar. Checked by simulated mouse drags on the screen: first pedal to the end, last pedal between the first two, and a small nudge that changes nothing.
  - Preset loop: drag an entry onto another to reorder; two columns when the list does not fit the panel; long names end in "..." with the whole name on hover.
  - Output choice in the Input menu: an interface's output pairs (JACK, ASIO) or output devices (WASAPI, Core Audio); in bug reports too. Output devices follow the interface-only filter (2026-12-04), so the computer's own headphone jack is not offered (Q22). Not tried with live audio yet: no interface in the build sandbox.
  - Looper count-in (none, 1 or 2 bars) and a metronome click (key C) at the preset's tempo, `core/metronome.h`, added after the looper so it is never recorded. Tested in `core_test`; in the lab, recording starts 1.3 ms after the downbeat.
  - New effect: Rotary Speaker (`rotary`, Leslie 122 type) in a new Rotary category: 0.98 µs per block (0.15 %), worst 3.3 µs on the development PC; spin-up and swing figures in firmware.md §5. `Biquad` gained low-pass and high-pass designs for its crossover.
  - The volume slider in the top band is narrower, to make room for Mute.
  - Correction: of the ten wish-list items, nine were done in the first pass; only stereo was left.
  - Owner decisions: stereo with two amps (Q23), built-in outputs on Windows and macOS (Q22).
  - Stereo: `Effect::set_side()` gives an effect a side buffer ((left − right) / 2); `Engine` and `ChainSwitch` fade it with bypass, volume and preset switches; on the pedal it is null and the effects skip it. Stereo effects: both choruses, Rotary Speaker (a second microphone on the far side of the cabinet), both delays, Room and Spring Reverb (the wet signal against an 11 ms later copy, `Widener` in `core/dsp.h`), Plate Reverb (Dattorro's own right output). Effects after a stereo effect process only its middle, so stereo effects belong at the end of the chain. Measured in `effects_test`, which now also checks the side signal: stereo adds 0.01–0.22 µs per block; through the lab, a mono chain and a bypassed plate give left = right exactly, Plate mix 40 % gives a side signal 9.8 dB below the middle, Analog Delay 10.6 dB, Rotary fast 3.1 dB.
  - Lab: left and right each go through their own amp (the right one follows the left one's settings and model), looper (commands go to both) and limiter; the click and mute act on both. Two amps with the owner's AC30 capture: 49.1 µs per block (7.4 %), one amp 24.8 µs.
  - Audio: two output channels on JACK (`out_l`, `out_r`, to a pair), WASAPI/Core Audio and ASIO. The output menu lists the computer's own outputs on Windows and macOS; on Windows in ASIO mode choosing one stops ASIO and opens the interface's input through WASAPI with that output. Not tried with live audio yet.
  - Plugin: stereo output (CLAP feature "stereo"). A DAW project saved with the mono version may need the plugin added again.
  - Lab and plugin version raised to `SL-x1.1.0` (`LAB_VERSION` in `sim/lab/CMakeLists.txt`): today's new features (owner). It had stayed at 1.0.0 since the version rule was set on 2026-12-04. The plugin now reports the same number to the DAW (was 0.1.0); one version for the lab and the plugin (owner).
