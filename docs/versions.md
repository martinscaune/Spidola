# Hardware versions: v1 and v2

- What each hardware version is, what it can do, and which features wait for v2.
- **v1** is the first PCB (rev A onward), designed now. **v2** is a later redesign; its list grows as features move there.
- Feature priorities are in [requirements.md](requirements.md); the reasons behind each chip are in [hardware.md](hardware.md).

## 1. v1 at a glance
| Block | v1 |
|---|---|
| Processor | STM32H743ZIT6: Arm Cortex-M7 at 480 MHz (promised for silicon revision V, [hardware.md §3.1](hardware.md#31-mcu-and-memory)), 2 MB flash, 1 MB RAM, single- and double-precision FPU, no vector (SIMD) unit |
| External memory | 64 MB SDRAM (IS42S16320F, 16-bit bus) for delay lines, reverb and looper; 16 MB QSPI NOR flash for presets and data |
| Audio converter | TI TAC5242: 2 in, 2 out, 24-bit at 48 kHz; its low-latency filters add 0.29 ms (ADC + DAC) |
| Analogue I/O | IN and FX RETURN (1 MΩ inputs), OUT and FX SEND; clipping at +8.2 dBu; op-amps on a 9 V rail; relay bypass when the pedal is off |
| Display | 3.5″ IPS, 480 × 320, 800 cd/m² (ST7796S); full redraw ≈ 160 ms over SPI or ≈ 20 ms in 8-bit parallel mode (both wired) |
| Controls | 3 identical endless knobs with push (SELECT, VALUE, VOLUME), BACK, SAVE, 2 footswitches with LEDs, expression pedal input |
| Connectivity | USB-C 2.0 device: firmware update, editor, later USB-MIDI. No radio |
| Power | 9 V DC, centre-negative; ≈ 190 mA typical, ≈ 280 mA worst case |
| Enclosure | Hammond 1590XX, 145 × 121 × 39 mm (owner, 2026-12-22) |

## 2. How much v1 can do
These are budgets. The real cost of each effect is measured on the first board and logged in the [changelog](changelog.md).

| Quantity | v1 |
|---|---|
| CPU cycles per sample | 480 MHz / 48 kHz = 10,000 |
| CPU cycles per 32-sample block (0.67 ms) | 320,000 |
| Audio share (requirements §4: ≤ 70 % load) | ≈ 7,000 cycles per sample for the whole chain |
| Latency, analogue in → out | target < 2 ms; expected ≈ 1.6 ms (0.29 ms converter filters + 2 × 32 samples of buffering, 1.33 ms) |
| Latency with the FX loop block | target < 4 ms (one more round trip) |
| Delay memory | 64 MB SDRAM ≈ 5.8 min of mono 32-bit float audio, enough for two loaded chains (gap-free preset switch) and the looper; a 2 s delay line uses ≈ 0.4 MB |

## 3. Neural amp models
A neural amp model learns an amp or pedal from recordings, and the trained network then runs as the effect. That is far more arithmetic per sample than a classic effect.

| Project | What it is | License | On a Cortex-M7 at 480 MHz |
|---|---|---|---|
| [Neural Amp Modeler (NAM)](https://github.com/sdatkinson/NeuralAmpModelerCore) | WaveNet models; sizes A1 nano, feather, lite, standard; A2 since June 2026 | MIT | **Nano only:** ≈ 70 % CPU at first, ≈ 40 % after optimising, on a Daisy Seed (same core and clock) ([Electrosmith forum](https://forum.electro-smith.com/t/running-nam-on-embedded-hardware/9053)). Larger sizes do not fit |
| [RTNeural](https://github.com/jatinchowdhury18/RTNeural) | Inference library for small LSTM/GRU networks | BSD-3 | [NeuralSeed](https://github.com/GuitarML/NeuralSeed) runs a GRU of size 10 on a Daisy Seed; that is about the maximum |

- Even Linux-class pedals struggle with the big models. On a MOD Dwarf, users report NAM nano at ≈ 36 % and feather at ≈ 66 % CPU, while lite and standard would not load ([MOD forum](https://forum.mod.audio/t/neural-amp-modeler/10112)).
- **v1:** a small model fits as one block in the chain: a GRU of size 8–10, or a NAM nano-class model. It takes roughly 40 % of the CPU or more, so the rest of the chain has to be light. It stays a **Could** (requirement C8).
- **v2:** full-size models (NAM A1 lite and standard, A2) need several times v1's processing power. Processor options are open question Q16:
  - a faster Cortex-M7, such as NXP's i.MX RT1170 at 1 GHz;
  - a Cortex-M55 with vector instructions, such as ST's STM32N6;
  - an application processor running Linux. This is the most power, but it boots in seconds, which conflicts with requirement H6 (sound within 2 s).

## 4. One code base: pedal, PC and plugin
The effects and the UI are platform-independent C++ (`firmware/core/`, `firmware/effects/`). Only `firmware/platform/<target>/` changes between targets.

| Target | What it is | Audio through |
|---|---|---|
| Pedal | the v1 PCB | TAC5242 |
| Dev board | none: the first assembled pedal board ([hardware.md §4](hardware.md#4-firmware-consequences)) | its own codec |
| PC simulator | WAV files in and out, or live playing | the Focusrite interface |
| Plugin | VST3 and CLAP, in any DAW | the DAW's audio interface |
| UI simulator | the pedal screen in a desktop window, knobs on mouse and keys (LVGL) | none |

- **Same sound everywhere.** The effects always run at 48 kHz in 32-sample blocks; the wrapper cuts whatever buffer the host delivers into 32-sample pieces. Delay times, modulation and parameter smoothing come out sample for sample the same. So does an effect's own latency (oversampling filters, look-ahead).
- **Different total latency.** The audio interface and the operating system add their own buffering:
  - pedal: ≈ 1.6 ms;
  - Focusrite Scarlett 4th gen: ≈ 3.9 ms round trip at 48 kHz with a 16-sample buffer, as shown by Focusrite's own driver (user report, Windows). On Linux with PipeWire or JACK it is usually higher.
  - A PC cannot be made faster than its interface. The latency tool (roadmap, Phase 4) measures the real number with a loopback cable, so tests know the difference.
- **CPU cost is measured on the first board, not on the PC.** A PC is much faster than the pedal, so its numbers say nothing about the 70 % budget. The first board has the same Cortex-M7 core at the same clock.
- **Plugin framework:** [DPF](https://github.com/DISTRHO/DPF) (ISC license) builds VST3, CLAP, LV2 and a standalone JACK app from one small wrapper. The VST3 SDK itself is MIT-licensed since version 3.8 (October 2025), and CLAP is MIT.

## 5. Feature list: v1 and v2
| Feature | v1 | v2 | Decided |
|---|---|---|---|
| Effect blocks in any order, presets, FX loop block | yes | yes | requirements A2, C1–C3 |
| Mono in, mono out | yes | yes | owner, 2026-11-28 |
| Stereo output | no | candidate | owner, 2026-11-28 (A6) |
| Wireless phone control (BLE or WiFi) | no | candidate | owner, 2026-11-28 (U5) |
| MIDI preset changes | no | candidate, after testing the real pedal | owner, 2026-12-04 (U7) |
| 64 MB SDRAM | yes (was 32 MB until 2026-12-04) | yes | owner, 2026-12-04 |
| Neural amp models | small (GRU size 8–10, NAM nano-class), Could | full-size; needs a faster processor (Q16) | owner, 2026-12-02 |
| Effects as a VST3/CLAP plugin: one Spidola plugin with the lab's screen | yes, development tool | yes | owner, 2026-12-02 (P7); one plugin, 2026-12-04 |
| Cabinet impulse responses | Could; cost depends on IR length, to be measured | | requirement C8 |
| MIDI in | Could; a pin is reserved | | requirement U7 |
| microSD card | Could; pins are reserved | | hardware.md §3.5 |
| Computer editor over USB | Should | | requirement U4 |
| USB audio interface (record to a computer) | no | candidate | requirement A7 |
| Several instrument inputs | no | candidate | requirement A8 |
| Load new effects without reflashing | no | candidate | requirement P6 |
