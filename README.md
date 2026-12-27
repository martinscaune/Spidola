# Spīdola

An open-source multi-effect pedal for guitar that you can reprogram. Up to 12 effects in any order, an FX loop that can sit anywhere in the chain, and effects that anyone can write in C++.

![Spīdola Lab: a chain of six effects from noise gate to plate reverb, with the spectrum, tuner, preset loop, amp and looper](docs/images/lab.png)

**Status:** the pedal is being designed. The schematic is in progress, and the firmware already runs on a computer. You can play through the effects today with **Spīdola Lab**, a desktop app, or the **Spīdola plugin** in your DAW. Progress is in the [roadmap](docs/roadmap.md).

## Download
- **Latest version:** [Releases](https://github.com/martinscaune/Spidola/releases). There is one file per system: Windows (`.zip`), Linux (`.tar.gz`) and macOS (`.tar.gz`). The plugin comes as VST3 and CLAP, and as AU on macOS.
- Unpack it and start `spidola-lab`. You need a USB audio interface; the lab runs at 48 kHz.
- First steps, the plugin in a DAW, and the security prompts on Windows and macOS are in the [quick start](docs/lab-quickstart.md).
- The lab and the plugin check GitHub for a newer version at most once a day and show a link in the footer. Untick it in **Settings → General** to stop it.

## What it does
- **33 effects** modelled on classic pedals: compressors, drives, fuzzes, a bit crusher, octaves, filters, chorus, flangers, phasers, tremolos, a rotary speaker, delays and reverbs ([list](docs/firmware.md#5-the-effects)).
- **Presets are text files.** Share one by sending the file; **Import** adds it to your list.
- **Gap-free preset switching:** delay and reverb tails ring on.
- **Tempo per preset** with tap tempo; any knob can follow the tempo or an LFO.
- **Tuner, looper and noise control:** an always-on tuner, a 60 s looper with count-in and click, a noise gate and a hiss reducer.
- **On the computer:** stereo output; an amp section with neural captures (`.nam`), a light modelled amp fitted to a capture, and a cabinet (built in or an impulse response); MIDI (program change, learned knobs, clock); **Send to pedal** over USB.
- **One code base:** the pedal, the lab and the plugin run the same effects at 48 kHz in 32-sample blocks (0.67 ms).

## The pedal (v1, in design)
| | |
|---|---|
| Processor | STM32H743, Arm Cortex-M7 at 480 MHz |
| Memory | 64 MB SDRAM for delays, reverbs and the looper; 16 MB flash for presets |
| Audio | TI TAC5242, 24-bit at 48 kHz; about 1.6 ms from input to output (expected) |
| Jacks | In, Out, FX Send and Return, expression pedal, 9 V DC (centre-negative), USB-C |
| Controls | 3.5″ screen, three endless knobs, two buttons, two footswitches |
| Enclosure | Hammond 1590XX, 145 × 121 × 39 mm |

More: [hardware design](docs/hardware.md), [KiCad library status](docs/hardware-library.md), [what v1 can do and what waits for v2](docs/versions.md), [requirements](docs/requirements.md). The KiCad project is in [hardware/](hardware/): one board, `Spidola_V1`. A 3D model of the whole pedal is drawn by `tools/assembly.py`:

![Spīdola 3D model, from the KiCad boards](docs/figures/mechanical/assembly-closed.png)

## Write your own effect
An effect is one C++ class in its own folder: a list of knobs and a `process()` function that works on 32 samples at a time. Register it, and it appears on the pedal, in the lab and in the plugin.
- **Step by step:** [your first effect](docs/tutorial-first-effect.md), a bit crusher, from an empty folder to playing it in the lab.
- **The details:** how the code is organised, the rules for the audio thread, and the tests every effect must pass are in [docs/firmware.md](docs/firmware.md).

## Build from source
From the repository root, with CMake, Ninja and a C++17 compiler:
```
cmake -S firmware -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```
- **What it builds:**
  - `build/sim/lab/spidola-lab`: the lab;
  - `build/bin/spidola.vst3` and `spidola.clap` (on macOS also `spidola.component`, the AU): the plugin;
  - `build/sim/spidola-sim`: a WAV-file simulator;
  - the tests.
- **Downloads:** configuring fetches DPF, Dear ImGui, SDL3 headers, littlefs, nlohmann/json, miniaudio and RtMidi, all at pinned versions.
- **Leaving parts out:** `-DSPIDOLA_PLUGIN=OFF` skips the plugin, and `-DSPIDOLA_LAB=OFF` skips the lab.
- **Linux:**
  - At run time the lab needs SDL3 and PipeWire's JACK library (Fedora has both).
  - The plugin's window needs the OpenGL and X11 development files (`sudo dnf install mesa-libGL-devel libX11-devel`).
  - MIDI in the lab needs the ALSA development files (`sudo dnf install alsa-lib-devel`); without them the lab builds without MIDI.
  - In a DAW, use the DAW's own download rather than a Flatpak, and start it with short audio cycles: `PIPEWIRE_QUANTUM=64/48000 /opt/REAPER/reaper`. Details are in [docs/firmware.md](docs/firmware.md) §6.
- **Windows and macOS:**
  - Add `-DSPIDOLA_FETCH_SDL=ON` to build SDL3 into the program.
  - On Windows, use MSYS2 UCRT64 (GCC, CMake, Ninja). There the lab uses the interface's ASIO driver (Steinberg's ASIO SDK, fetched at configure time).
- **The pedal's firmware** has its own build, not tested on hardware yet: [docs/firmware.md](docs/firmware.md) §7.
- **CI:** [.github/workflows/build.yml](.github/workflows/build.yml) builds and tests all three systems on every push. A tag `fw-vX.Y.Z` also makes a draft release.
- **Tool versions:** GCC 16.2, CMake 4.3, KiCad 10.0, Python 3.14 (scripts in `tools/`, packages in `tools/requirements.txt`). The pedal's firmware also needs the Arm GNU Toolchain 14.3.

## Folder structure
```
docs/        requirements, roadmap, design notes, tutorial, decisions, changelog
firmware/    C++: core/ and effects/ (run anywhere), platform/ (plugin, pedal), sim/ (lab, simulator), tests/
hardware/    KiCad project (one board), project libraries, parts list
mechanical/  enclosure parts (STEP), top-panel template; hole positions follow the KiCad boards
tools/       Python scripts
LICENSES/    full licence texts
```

## Project documents
- [Roadmap](docs/roadmap.md): progress bars and task lists
- [Release notes](docs/release-notes.md): what is new in each release
- [Changelog](docs/changelog.md): what changed, by date
- [Decisions](docs/decisions.md): who decided what, and when
- [Open questions](docs/open-questions.md)
- [Issues](docs/issues.md): known problems, open and fixed
- [Third-party](docs/third-party.md): libraries, fonts and parts, with their licences
- [USB protocol](docs/usb-protocol.md): how the lab talks to the pedal

## Taking part
- **Bugs and suggestions:** open a GitHub issue. The lab's **Report a bug** button writes a file with your settings for you to attach.
- **Effects and fixes:** pull requests are welcome.
- **Who decides:** the project's owner decides what goes in, and accepted changes are logged in [decisions](docs/decisions.md).

## License
Copyleft, with one licence per area (details in [LICENSE](LICENSE)):
- code: GPL-3.0-or-later;
- hardware and mechanical design: CERN-OHL-S-2.0;
- documentation and images: CC-BY-SA-4.0.

You may build, change, share and even sell it, as long as you publish your changes under the same licence and credit this project.
