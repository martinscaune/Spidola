# Firmware architecture

How the code is organised, how to add an effect, and how to run effects on the PC before the pedal exists. Build commands are in the [README](../README.md#3-how-to-build).

## 1. Layers and folders
| Folder | What it holds | May use hardware? |
|---|---|---|
| `firmware/core/` | effect API, parameters, chain engine, FX loop block | no |
| `firmware/effects/<name>/` | one folder per effect, plus `CMakeLists.txt`, the one place effects are registered | no |
| `firmware/platform/host/` | PC helpers (denormal flushing) | PC only |
| `firmware/platform/plugin/` | DPF wrapper: every effect as a VST3, CLAP and LV2 plugin | PC only |
| `firmware/platform/<board>/` | later: the dev board and the pedal (audio driver, controls, display, USB) | yes |
| `firmware/sim/` | `spidola-sim`, the WAV simulator, and the shared chain parser | PC only |
| `firmware/sim/lab/` | `spidola-lab`, the graphical test bench with live audio | PC only |
| `firmware/tests/` | host tests: the core, and every registered effect | PC only |

`core/` and `effects/` build with `-fno-exceptions -fno-rtti`, as on the pedal, so code that would not run there fails on the PC already.

## 2. Audio format
| Setting | Value | Where |
|---|---|---|
| Sample rate | 48 kHz on every target | `core/config.h` |
| Block size | 32 samples (0.67 ms) | `core/config.h` |
| Format | mono, 32-bit float, processed in place | `core/effect.h` |
| Blocks per chain | 8 | `core/config.h` |
| Effect object size | ≤ 4 KB; long buffers come from the slot's arena | `core/config.h` |
| Slot memory | 2 MB of SDRAM per slot (≈ 10.9 s of mono audio) | `core/config.h` |

## 3. The effect API
An effect is one class, `fx::<name>::Effect`, derived from `spidola::Effect`, in `firmware/effects/<name>/<name>.h`. The reference is `effects/gain/gain.h`.

| Member | When it runs | Rules |
|---|---|---|
| `static constexpr ParamSpec PARAMS[]` | — | at most 10; id, name, unit, range, default, log scale |
| `static constexpr EffectInfo INFO` | — | `id` must equal the folder name (checked at compile time) |
| `bool prepare(Arena& mem)` | once, before audio | take delay lines with `mem.floats(n)`; return false if they do not fit |
| `void process(float* buf)` | every block, audio thread | 32 samples in place; no heap, locks, I/O or `printf` |
| `void reset()` | on load and `snap()` | clear delay lines and filters; recompute values cached from parameters |

**Parameters.** `param(i).set(v)` may come from any thread (screen, footswitch, plugin host). It stores an atomic target. The engine latches the targets before each block, and the effect reads smoothed values:
- `param(i).next()` once per sample, or
- `param(i).next_block()` once per block, with a linear ramp across the block (as `gain` does). This is cheaper when the mapping is expensive, like dB to gain.

Smoothing takes 20 ms, so knob moves never cause zipper noise.

### Adding an effect
1. Copy `firmware/effects/gain/` to `firmware/effects/<name>/` and rename the file, the namespace (`fx::<name>`) and `INFO.id`.
2. Add `<name>` to `SPIDOLA_EFFECTS` in `firmware/effects/CMakeLists.txt`. That list generates the C++ registry and the plugins, so there is no second list.
3. Build and run the tests. The new effect also appears in the test bench and as its own plugin. `effects_test` checks every registered effect automatically:
   - finite output for silence, an impulse, a sine, noise and a square wave, at default, all-minimum and all-maximum settings;
   - output below +36 dBFS;
   - bypass passes the signal unchanged;
   - CPU time per block (on the PC; the pedal's number comes from the dev board).
4. Listen: run a WAV file through it with `spidola-sim`, or load `spidola-<name>` in a DAW.

## 4. The engine
- **Chain:** up to 8 slots, processed in order.
- **Bypass:** each slot fades in and out over 5 ms. A fully bypassed slot costs no CPU and passes the signal bit for bit.
- **FX loop:** a block like any other (`fx_loop`). It copies the signal to SEND and continues with RETURN; one per chain. Without hardware (simulator, plugin) it passes the signal through.
- **Master volume:** −60 to +6 dB, smoothed; the bottom of the range mutes.
- **Loading blocks:** `set_slot()` and `clear_slot()` run while audio is stopped. Presets with a gap-free switch while playing are the next step (roadmap, Phase 4).

## 5. The first effects
Simple on purpose: each shows one technique an effect needs.

| Effect | Parameters | Shows |
|---|---|---|
| `gain` | Level −24…+24 dB | the minimal effect: the template to copy |
| `drive` | Drive 0…36 dB, Tone 500 Hz…12 kHz, Level −24…+6 dB | a soft clipper (tanh) and a one-pole low-pass |
| `tremolo` | Rate 0.5…15 Hz, Depth 0…100 % | an LFO |
| `delay` | Time 20…1000 ms, Feedback 0…90 %, Mix 0…100 % | a delay line in the slot's SDRAM, smoothed time (tape-like glide) |
| `filter` | Cut-off 100 Hz…10 kHz, Resonance 0.5…8 | a resonant state-variable low-pass that stays stable while it moves |

`Ramp` (in `core/dsp.h`) moves a per-block value smoothly across the block's 32 samples; most effects use it for their gains and coefficients.

## 6. Running effects on the PC
**The test bench: `build/sim/lab/spidola-lab`.**
- A window with the chain as cards: a slider for each parameter, a bypass switch, arrows to reorder, Remove, and an "Add a block" card. It also has input and output meters, the CPU load per block and the audio latency.
- It starts with drive → delay. Give a chain on the command line to start with that instead:
  ```
  spidola-lab drive drive=18 filter tremolo delay time=420
  ```
- **Audio** goes through PipeWire's JACK support, which Fedora installs by default. The lab connects its output to the first two physical outputs and its input to the first physical input. Pick another input in the **Input** menu; on a Scarlett Solo the instrument jack is the second input.
- **Without a guitar:** drop a 48 kHz WAV file on the window. It loops as the input.
- **Latency:** PipeWire's default cycle is 1024 frames (21 ms), too slow for playing. While testing, use a shorter cycle; the second command undoes it:
  ```
  pw-metadata -n settings 0 clock.force-quantum 64
  pw-metadata -n settings 0 clock.force-quantum 0
  ```
- **Same delay as the pedal:** when the cycle is a multiple of 32 frames (PipeWire's always are), the lab adds no delay of its own. The latency shown is the interface's and PipeWire's.
- **Sliders:** right-click resets a value; Ctrl+click lets you type one.

**Offline, sample-exact:**
```
build/sim/spidola-sim guitar.wav out.wav gain level=6 fx_loop
```
- The input must be 48 kHz (convert with `sox in.wav -r 48000 out.wav`); the output is mono 32-bit float.
- The simulator prints the peak level and the CPU time per block on this PC.

**Live through the Focusrite:**
1. Load `build/bin/spidola-<name>.vst3` (or `.clap`, or `.lv2`) in a DAW or in Carla, with the interface at 48 kHz.
2. Each plugin shows the effect's own parameters, plus bypass and volume.
3. Linux hosts find plugins in `~/.vst3`, `~/.clap` and `~/.lv2`. Link or copy the bundles there.

**What is the same, and what is not:**
- **The sound is identical to the pedal's.** The wrapper cuts the host's buffers into 32-sample blocks.
- **The plugin adds those 32 samples (0.67 ms) as latency** and reports it to the host.
- **Total latency on the PC is the interface's** (Focusrite: a few ms; see [versions.md](versions.md) §4) plus those 0.67 ms.
- **PC CPU numbers are not the pedal's.** Measure on the dev board.
- **Keep the DAW at 48 kHz.** At other rates the effect runs, but time-based settings are off by the rate ratio.

## 7. Still to come
In roadmap order:
- presets and the gap-free preset switch;
- the UI simulator (LVGL);
- the dev-board build, the first `platform/<board>/`;
- a neural amp block (RTNeural).
