# Third-party code, fonts and parts

What the project uses that others made, and under which licence. All are compatible with the project's licences ([LICENSE](../LICENSE)). Code fetched at configure time is pinned to a version and not stored in the repo.

- `hardware/lib/`: no downloaded part files in git. Footprints and 3D models come from KiCad's own libraries (CC-BY-SA-4.0, with an exception that leaves designs using them under their own licence). Until 2026-12-09 the repo held three footprints and five STEP models downloaded from SnapEDA (CC BY-SA 4.0 with SnapEDA's Design Exception 1.0; models after AOS, Cliff, TI and others); they remain in the git history before that date.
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
- **RtMidi** 6.0.0 (MIT-style licence with a non-binding request to send changes upstream, Gary P. Scavone): MIDI input in the lab, `firmware/sim/lab/midi_port.cpp`. Fetched at configure time; not stored in the repo.
- **numpy, scipy, matplotlib** (BSD-3-Clause; matplotlib's own BSD-style licence): `tools/fit_amp.py`.
- **Amp capture "Dumble Steel String Singer — Full Rig"** (TONE3000): the modelled amp's numbers in `core/tube_amp.h` are fitted to how this capture sounds. The capture itself is not stored or shipped. "Dumble" is a trademark of its owner; the lab calls the voicing "Steel Clean".
- Firmware candidates: libDaisy and DaisySP (MIT), STM32CubeH7 (BSD-3), LVGL (MIT), RTNeural (BSD-3) and NeuralAmpModelerCore (MIT) for neural models. All are compatible with our licenses.
