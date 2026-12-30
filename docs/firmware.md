# Firmware architecture

How the code is organised, how to add an effect, and how to run effects on the PC before the pedal exists. Build commands are in the [README](../README.md#build-from-source).

## 1. Layers and folders
| Folder | What it holds | May use hardware? |
|---|---|---|
| `firmware/core/` | effect API, parameters, chain engine, FX loop block | no |
| `firmware/effects/<name>/` | one folder per effect, plus `CMakeLists.txt`, the one place effects are registered | no |
| `firmware/platform/host/` | PC helpers (denormal flushing) | PC only |
| `firmware/platform/plugin/` | DPF wrapper: the Spidola plugin (the lab's screen and chain in a DAW); optionally every effect as its own plugin | PC only |
| `firmware/platform/pedal/` | the pedal: clocks, memory, flash and audio driver (§7); later the controls, display and USB | yes |
| `firmware/sim/` | `spidola-sim`, the WAV simulator, and the shared chain parser | PC only |
| `firmware/sim/lab/` | `spidola-lab`, the graphical test bench with live audio; its screen (`lab_ui.*`) is shared with the plugin | PC only |
| `firmware/tests/` | host tests: the core, and every registered effect | PC only |

`core/` and `effects/` build with `-fno-exceptions -fno-rtti`, as on the pedal, so code that would not run there fails on the PC already.

## 2. Audio format
| Setting | Value | Where |
|---|---|---|
| Sample rate | 48 kHz on every target | `core/config.h` |
| Block size | 32 samples (0.67 ms) | `core/config.h` |
| Format | mono, 32-bit float, processed in place | `core/effect.h` |
| Blocks per chain | 12 (owner, 2026-12-03): 12 × 2 MB = 24 MB of the 64 MB SDRAM (twice: playing and spare chain), and 12 × 4 KB of internal RAM for the effect objects | `core/config.h` |
| Effect object size | ≤ 4 KB; long buffers come from the slot's arena | `core/config.h` |
| Slot memory | 2 MB of SDRAM per slot (≈ 10.9 s of mono audio) | `core/config.h` |
| Looper | 60 s, 16-bit: 5.5 MB of SDRAM | `core/config.h` |
| Amp | one NAM capture after the chain, outside the presets; 1.5 MB of SDRAM (with both chains' slots and the looper, 55 MB of 64 MB) | `core/amp.h` |
| Preset switch | two chains (the playing one and a spare); each with its own 24 MB of slot memory on the pedal | `core/chain_switch.h` |
| Output ceiling | −1 dBFS, safety limiter after the looper | `core/config.h` |
| Presets | text files in littlefs on the 16 MB QSPI flash (pedal) or in a folder (PC) | `core/preset_store.h` |

## 3. The effect API
An effect is one class, `fx::<name>::Effect`, derived from `spidola::Effect`, in `firmware/effects/<name>/<name>.h`. The reference is `effects/gain/gain.h`.

| Member | When it runs | Rules |
|---|---|---|
| `static constexpr ParamSpec PARAMS[]` | — | at most 10; id, name, unit, range, default, log scale |
| `static constexpr EffectInfo INFO` | — | id (must equal the folder name, checked at compile time), display name with the kind of effect in it (e.g. "Green Drive"), parameters, category (e.g. "Delay": the menu group and the colour) |
| `bool prepare(Arena& mem)` | once, before audio | take delay lines with `mem.floats(n)`; return false if they do not fit |
| `void process(float* buf)` | every block, audio thread | 32 samples in place; no heap, locks, I/O or `printf` |
| `void reset()` | on load and `snap()` | clear delay lines and filters; recompute values cached from parameters |

**Parameters.** `param(i).set(v)` may come from any thread (screen, footswitch, plugin host). It stores an atomic target. The engine latches the targets before each block, and the effect reads smoothed values:
- `param(i).next()` once per sample, or
- `param(i).next_block()` once per block, with a linear ramp across the block (as `gain` does). This is cheaper when the mapping is expensive, like dB to gain.

Smoothing takes 20 ms, so knob moves never cause zipper noise.

### Adding an effect
A step-by-step walk-through with a worked example: [tutorial-first-effect.md](tutorial-first-effect.md).

1. Copy `firmware/effects/gain/` to `firmware/effects/<name>/` and rename the file, the namespace (`fx::<name>`), `INFO.id`, `INFO.name` and the category. (`gain` is also the Level pedal in the menus.)
2. Add `<name>` to `SPIDOLA_EFFECTS` in `firmware/effects/CMakeLists.txt`. That list generates the C++ registry and the plugins, so there is no second list.
3. Build and run the tests. The new effect also appears in the test bench and in the Spidola plugin. `effects_test` checks every registered effect automatically:
   - finite output for silence, an impulse, a sine, noise and a square wave, at default, all-minimum and all-maximum settings;
   - output below +36 dBFS;
   - bypass passes the signal unchanged;
   - CPU time per block (on the PC; the pedal's number comes from the first board).
4. Listen: run a WAV file through it with `spidola-sim`, or load `spidola-<name>` in a DAW.

## 4. The engine
- **Chain:** up to 12 slots, processed in order.
- **Bypass:** each slot fades in and out over 5 ms. A fully bypassed slot costs no CPU and passes the signal bit for bit.
- **FX loop:** a block like any other (`fx_loop`). It copies the signal to SEND and continues with RETURN; one per chain. Without hardware (simulator, plugin) it passes the signal through.
- **Master volume:** −60 to +6 dB, smoothed; the bottom of the range mutes.
- **Loading blocks:** `set_slot()` and `clear_slot()` run while audio is stopped (editing the chain); presets load into a spare chain while playing (below).
- **Tempo:** each chain has a tempo (40–300 BPM, 120 by default), stored in its preset (owner), and a beat clock.

### Tempo sync and LFOs
`core/automation.h`. Any knob can be driven by more than a hand:
- **SYNC** (knobs in ms or Hz): the knob is a note value, 1/1 to 1/32, dotted (`d`, ×1.5) or triplet (`t`, ×2/3), at the chain's tempo. A delay of 1/8d at 96 BPM is 469 ms; a tremolo of 1/8t at 96 BPM is 4.8 Hz. Out-of-range values are held at the knob's limit.
- **LFO** (every knob): sine, triangle, ramp or square between two values, at 0.05–20 Hz or one cycle per note value. Synced LFOs follow the beat clock, so they stay in time with each other. Log knobs (frequencies) sweep on a log scale.
- The engine sets the knobs' targets once per block before the blocks read them, so automated knobs are smoothed like hand-turned ones. Each setting is its own atomic, the mode written last (`apply()`).
- In presets: `delay=1/8d`, `pedal=lfo:sine:1/4:20:80`, `speed=lfo:triangle:2Hz:3:8`, plus `tempo=96` at the start.
- Tested in `core_test`: 1/8 at 120 BPM is 250 ms and follows a tempo change; a 10 Hz LFO and a 1/4-note LFO at 120 BPM make 10 and 2 cycles per second over their exact range.

### The preset switch
`core/chain_switch.h`. The next preset loads into a spare chain while the current one plays; then they crossfade over 8 ms (C3 asks for no gap over 10 ms; there is none).
- **Spillover (C4, `SPILLOVER`, on):** the old chain's input fades out but its output rings on, so delay and reverb tails continue. It stops when the tail has been below −90 dBFS for 2 s (longer than any echo spacing in the library) or after 10 s. Switching again cuts a ringing tail with a 5 ms fade.
- **Cost:** while a tail rings both chains run: a five-block chain took 4.0 µs per block alone and 7.1 µs (1.1 %) during a switch on the development PC. No added latency.
- **On the pedal:** the spare chain has its own 24 MB of slot memory; that is why v1 has a 64 MB SDRAM (owner, 2026-12-04).
- Tested in `core_test`: switching between identical chains changes no sample (error < 10⁻⁵); a delay's echo rings on after switching to an empty chain; a cut frees the spare within 5 ms.

### Stereo (lab and plugin)
The chain is mono, as on the pedal. A stereo effect also writes a **side signal**, (left − right) / 2, into a buffer the platform passes with `Effect::set_side()`; on the pedal there is none and the effect skips that work. The engine fades each effect's side signal with its bypass, scales it with the master volume, and `ChainSwitch` crossfades it with the preset switch. At the end, left = middle + side and right = middle − side.
- **Stereo effects:** CE and Clone Chorus, the two delays, Room and Spring Reverb (`Widener`: the wet signal against a copy 11 ms later, the Haas effect), Plate Reverb (the paper's right output; the middle becomes the mean of both outputs), Rotary Speaker (a second microphone on the far side of the cabinet).
- **Order:** effects after a stereo effect process only the middle, so put stereo effects at the end of the chain.
- **After the chain** (lab): each side has its own amp (the right one copies the left one's model and knobs every block), looper (every command goes to both) and limiter; click and mute act on both. Owner's choice (2026-12-06): two amps instead of a stereo section after a single amp.
- **Cost:** 0.01–0.22 µs per block per stereo effect (`effects_test`); the second amp doubles the amp's cost (owner's AC30 capture: 24.8 → 49.1 µs per block, 7.4 %).

### The output limiter
`Limiter` in `core/dsp.h`, the last stage after the looper: it turns down at once when a peak passes −1 dBFS and recovers over 50 ms; a soft knee catches the first sample. Below the ceiling it changes nothing (bit for bit, tested); a signal 12 dB too hot stays under 0 dBFS. 0.07 µs per block.

### Presets
`core/preset_store.h`. One interface, `PresetStore` (read, write, remove, names), with two homes:
- **On the pedal:** `LfsPresets`, files in a [littlefs](https://github.com/littlefs-project/littlefs) file system over the whole 16 MB QSPI flash (W25Q128JV: 4 KB erase blocks, 256 B pages), presets in `/presets/<name>.txt`. Cab IRs and fonts can later be files in the same file system. It uses no heap (1 KB of buffers); the platform gives only read, program and erase.
  - **Power cuts:** littlefs replaces a file in one step when it is closed. Tested in `core_test` on a simulated flash: a 3 KB save was cut at each of its 14 program steps; every time the old preset was intact, and no other preset changed.
  - **Wear:** littlefs spreads writes over the chip (`CYCLES` = 500 erases before it moves busy data). 100 saves of an 83-byte preset took 29 block erases; at 100 000 erases per block that is far beyond a lifetime of saves.
  - A blank flash is formatted on the first mount.
- **On the PC:** `sim::FolderPresets`, one `.txt` per preset in the lab's `presets` folder; a save writes a temporary file and renames it, so a crash never leaves half a preset.
- **Format:** the same text on both, the lab's preset words (first line `volume=… tempo=…`, then one line per block), so presets copy between the lab and the pedal unchanged. Names: 1–63 characters, no `/`, `\` or leading `.`.

### The amp
`core/amp.h`, `core/wavenet.h`. One capture of a real amp (or pedal) made with [Neural Amp Modeler](https://github.com/sdatkinson/neural-amp-modeler) (NAM), the free tool most amp captures are shared in. It sits **after the chain and outside the presets**, like the looper (owner, 2026-12-04): a preset switch never reloads it, never leaves a gap while a new model fills its history, and never runs two amps at once. This matches the owner's rig: pedals in front of an amp.
- **Order:** chain → amp → looper → output limiter.
- **Models:** `.nam` files with the WaveNet architecture in both layouts NAM uses:
  - A1 (classic: standard, lite, feather, nano);
  - A2 (NAM 0.7 and later: per-layer kernel sizes, LeakyReLU, a convolution as the head);
  - multi-size ("slimmable") files: `SLIM` in `sim/nam_file.h` picks the size, 1 = largest.

  Options we do not run yet (bottleneck, grouped convolutions, FiLM, gating, LSTM) are refused with a message. The model must be for 48 kHz.
- **Our own inference code** (`core/wavenet.cpp`, about 280 lines, no heap, no exceptions), so the pedal runs the same code. Per layer array: a 1×1 "rechannel"; per layer a dilated causal convolution with bias, the guitar signal mixed in, the activation, a 1×1 back into the residual, the activations summed into a "head"; then the head convolution. The last head times the head scale is the output. Every convolution reads a mirrored ring buffer, so each tap is one contiguous run.
- **Checked:**
  - against an independent numpy implementation written from NAM's source, on NAM's example models and on the owner's A2 capture: the largest difference is −112 to −124 dB below the peak (float rounding);
  - in `core_test`, against a plain whole-signal version, on a random two-array model with both layouts' features.
- **Exact tanh** (`FAST_TANH` = false): NAM's fast approximation saved only about 10 % here and differed by up to −39 dB.
- **CPU and memory on the development PC** (plain x86-64, no AVX), per 32-sample block:

  | Model | Weights | Time | Share of the block | Memory |
  |---|---|---|---|---|
  | NAM A1 standard (16 + 8 channels) | 13 802 | 56 µs | 8.4 % | 0.8 MB |
  | Owner's capture, A2 full (8 channels, 23 layers) | 12 146 | 26 µs | 3.9 % | 0.7 MB |
  | Owner's capture, A2 small (3 channels) | 1 871 | 7.3 µs | 1.1 % | 0.3 MB |

- **Pedal estimate (not measured):** about one multiply-add per weight per sample. At 0.5–1 multiply-add per cycle on the 480 MHz Cortex-M7:
  - A1 standard: 140–275 % of the block, does not fit;
  - A2 full: 120–240 %, does not fit;
  - A2 small: about 20–40 %, should fit.

  To be measured on the first board (versions.md, Q16).
- **Knobs:** Input (dB, into the model) and Level (dB), plus on/off. If the file states its loudness, the output is levelled to −18 dB, as NAM's plugin does.
- **Changes are click-free:** a new model, or switching on, keeps the dry sound until the model's history is full, then fades in over 10 ms. That is 85 ms for A1 standard and 132 ms for the owner's A2 capture. Switching off fades out and then uses no CPU. The model is handed over through an atomic pointer.
- **Memory:** 1.5 MB of SDRAM for the largest model we run (`AMP_MEM_FLOATS`).

### The modelled amp and the cabinet
`core/tube_amp.h` (lab and `spidola-sim` only so far). A cheap stand-in for a neural capture, fitted to one by `tools/fit_amp.py` (owner, 2026-12-15).
- **Modelled amp** (`TubeAmp`), a Wiener–Hammerstein chain (filters, a static curve, filters, a curve):
  - input high-pass, then two peaking filters (the preamp's voicing);
  - a first soft stage `(tanh(d(x+b)) − tanh(db)) / (d·sech²(db))`: gain 1 at small signals, so the filters alone set the quiet tone; the bias b makes it asymmetric (even harmonics);
  - two more peaking filters (the tone stack), a second soft stage (the power amp), the output level.
- **Cabinet** (`Cabinet`): a resonant high-pass (the speaker's low end), four peaking filters, a 4-pole low-pass, or a loaded **impulse response** (a recorded cabinet, a 48 kHz WAV, up to `CAB_IR_MAX` = 2048 taps, 43 ms) played by direct convolution. A new impulse response is swapped in only while the cabinet is faded out, with its history cleared, so it never clicks. Loading scales it so its loudest frequency (40 Hz–12 kHz) passes at 0 dB.
- **The fit** (`tools/fit_amp.py`): test signals (a −40 dBFS sweep, then plucked-string phrases at −36 to 0 dBFS) go through the capture with `spidola-sim`; scipy's least squares then fits the 35 numbers, first the filters to the sweep's response, then everything to that response plus log spectra (2048- and 256-sample frames) of the phrases. A second set of phrases checks the result. The script prints the C++ initialisers for `tube_amp.h`, and `--check` compares the built C++ with the capture.
- **Results** for the owner's capture (Dumble Steel String Singer, clean, full rig, from TONE3000): small-signal response within 0.85 dB RMS of the capture (40 Hz–7 kHz); loudness within 0.5 dB from soft picking to −24 dBFS RMS and 1 dB louder at the hottest phrase; mean log-spectrum distance 1.09 dB on phrases not used in the fit; below 80 Hz the loudest phrase has less rumble than the capture. ESR (sample by sample) is +2.8 dB: the filters are minimum-phase and the capture's are not, so the waveforms differ while the spectra match. **CPU on the development PC: 1.45 µs per block (0.22 %) for amp and cabinet, against 28 µs (4.2 %) for the neural capture, about 19× less.** The C++ matches the script's model to −78 dB. Figures: [response](figures/amp/dumble_steel_response.png), [loudness and spectrum](figures/amp/dumble_steel_levels.png).
- **Limits:** a fitted model follows one capture at its settings; it has no knobs of the real amp (gain, bass, treble) and does not follow how the amp's tone changes with how hard it is driven beyond the two curves. The full-rig capture includes the cabinet and microphone, so the built-in cabinet is fitted with it; with a modelled amp and an impulse response, switch the built-in voicing for the IR.

### The looper
`core/looper.h`. It is **not a block of the chain**, and presets do not contain it, so switching presets (say from a clean rhythm sound to a distorted lead) changes only the live sound. The recorded loop keeps the tone it was played with and keeps playing through the switch.
- **Why:** this is how Kemper does it (a global looper with a Pre/Post setting; on Post, changing rigs does not change the loop). Line 6 Helix puts the looper inside each preset as a block, and loops stop when the next preset lacks the same looper block, a common complaint on its forums.
- **Where:** the platform runs it after the chain and after the master volume (`LOOPER_AFTER_CHAIN` in the lab, default on), so the loop records exactly what you heard. Set it to false and it runs before the chain: the loop then records the dry guitar and plays back through the current preset (Kemper's Pre).
- **One button:** Record → Play (closes the loop) → Overdub → Play → …; Stop (a stopped loop starts again from the top); Clear fades out and forgets it. Loop level −40…+6 dB.
- **Clean edges:** 5 ms fades at the start and on stop; the recording runs on for 5 ms past the loop point and fades into the start, a crossfade, so the loop point does not click.
- **Memory:** 60 s at 16 bits, stored at half level, so it holds 6 dB above full scale before clipping. Overdubs add to the loop.
- **While a preset loads**, the chain is silent for one audio cycle, but the looper keeps running, so the backing track does not stutter.
- Tested in `core_test`: playback equals the recording (within 0.1 %), the length is exact, an overdub adds, Clear empties.
- **Count-in and click** (`core/metronome.h`, owner): a first recording can wait for a count-in of 1 or 2 bars (4/4) at the preset's tempo, then starts on the downbeat; pressing again during the count-in drops it. A metronome clicks every beat (1 kHz, 1.5 kHz on the bar's first beat, 15 ms decay, −40…0 dB). The clicks are added after the looper, so they are never recorded. Tested in `core_test`: a one-bar count-in at 120 BPM clicks on samples 0, 24000, 48000 and 72000 and ends at 96000; a cancelled one never ends; the metronome clicks every 24000 samples. In the lab, recording starts 1.3 ms after the downbeat (one block).

### The tuner
`core/tuner.h`. It is **not in the audio path**: the audio callback only copies the dry input into a ring buffer (the lab already keeps one for the spectrum), and pitch detection runs in the main loop at a lower priority than audio. It adds no latency and no audio-callback time, and it works whatever the chain does (even with every block off).
- **Method:** YIN (de Cheveigné and Kawahara, JASA 111(4), 2002), written from the paper. On 4096 samples (85 ms): average sample pairs down to 24 kHz; find the first dip of the normalised difference function below 0.15 (lags for 40 Hz to 1.4 kHz, a bass's low E to a guitar's 22nd fret on the high E); then refine the period at the full 48 kHz with a parabola through three difference values, because at high notes the 24 kHz period is only ~24 samples and a parabola there is off by ~2 cents.
- **Note:** the nearest equal-tempered note to A4 = 440 Hz (the standard, ISO 16), with sharps. The reference can be set from 415 to 466 Hz.
- **Gate:** below −60 dBFS RMS, or without a clear dip (noise), it shows no note.
- **Accuracy and cost:** `core_test` checks tones from 41 Hz to 988 Hz within 1 cent (all found within 0.01 Hz), and silence and noise give no note. One estimate takes 0.77 ms on the development PC, once per screen frame; pedal numbers come with the first board.

## 5. The effects
Each one models a well-known pedal or studio unit: two per kind of effect, and its name says what kind it is, from published circuit analyses where one exists. The names are our own; the pedals they model are named only to say what is modelled, and those names are trademarks of their owners. Names too close to a product's name were changed on 2026-12-09 (Dyno Comp, Centaur, Screamer, Face Fuzz, Muff, Octavia, CE Chorus, Mistress, Phase 90); the ids stayed, so presets keep working. `gain` (Level) is also the template for new effects.

| Kind | Effect (`id`) | Models | Parameters | How |
|---|---|---|---|---|
| Utility | Noise Gate (`gate`) | noise gate | Threshold, Release, Range | peak follower, 6 dB hysteresis, 20 ms hold |
| | Level (`gain`) | volume pedal | Level ±24 dB | a clean gain, ramped per block |
| | Volume Leveler (`leveler`) | automatic level matching | Window 1–10 s, Max boost 0–30 dB | slow RMS gain towards −23 dBFS, peaks capped at −3 dBFS (see below) |
| | Hiss Reducer (`hiss`) | single-ended noise reduction (Rocktron Hush, Boss NS-2 family) | Threshold, Depth, Filter, Release | a 12 dB/octave low-pass opened by the treble above Filter, plus a 1:2 expander below Threshold; no added latency (see below) |
| Compressor | Squash Comp (`dyno_comp`) | MXR Dyna Comp | Sensitivity, Output | OTA gain 1/(1 + k·envelope): 4 ms attack lets the pick through, 300 ms release |
| | Smooth Comp (`smooth_comp`) | optical studio compressor (LA-2A family) | Compression, Gain, Blend | 4:1 with a 10 dB soft knee; release slows the longer it compresses, like an opto cell; parallel blend |
| Overdrive | GoldenDrive (`golden_drive`) | the owner's two-op-amp MOSFET overdrive | Gain, Tone, Volume | each RC network a one-pole filter, op-amp rails and the clipper as smooth curves |
| | Transparent Drive (`centaur`) | Klon Centaur (ElectroSmash) | Gain, Treble, Output | clean path blended with a germanium-clipped path, 18 V summing, treble shelf |
| | Green Drive (`screamer`) | Ibanez TS808 | Drive, Tone, Level | 720 Hz high-pass into the clipping feedback loop (the mid hump), diodes added to the dry signal, tone filter |
| Distortion | Rodent Distortion (`rodent`) | ProCo RAT | Distortion, Filter, Volume | op-amp gain up to ×2000 limited by its gain-bandwidth, hard diodes to ground, RC filter |
| | Dist One Distortion (`dist_one`) | Boss DS-1 | Dist, Tone, Level | transistor booster, op-amp gain, hard clip, tone blend of a 234 Hz low-pass and a 1.6 kHz high-pass |
| | Bit Crusher (`bit_crusher`) | digital lo-fi (no one pedal) | Bits 1–16, Rate 500 Hz–48 kHz, Mix | sample-and-hold at Rate (a phase accumulator, so any rate), then rounding to 2^(Bits−1) steps; 0.13 µs per block (0.02 %) |
| Fuzz | Round Fuzz (`face_fuzz`) | Dallas Fuzz Face | Fuzz, Bias, Volume | two-transistor gain with an asymmetric, envelope-starved clip ("sputter" at low bias) |
| | Ram Fuzz (`muff`) | Electro-Harmonix Big Muff Pi | Sustain, Tone, Volume | booster, two diode-clipped stages, the mid-scoop tone stack, recovery stage |
| Octave | Haze Octave Fuzz (`octavia`) | Roger Mayer Octavia | Fuzz, Volume | clip, then a full-wave rectifier: the octave up |
| | Octave Down (`octave_down`) | Boss OC-2 | Direct, Oct 1, Oct 2 | tracking filter and flip-flops dividing by 2 and 4, shaped by the playing envelope |
| Filter | Cry Wah (`wah`) | Dunlop Cry Baby | Pedal, Resonance, Volume | resonant band-pass 350 Hz–2.2 kHz; Pedal will follow the expression input |
| | Envelope Filter (`env_filter`) | Musitronics Mu-Tron III | Sensitivity, Peak, LP/BP, Up/Down | envelope sweeps a state-variable filter 220 Hz–4 kHz |
| EQ | Graphic EQ (`eq`) | graphic EQ | 7 bands ±6 dB, Level | octave-wide peak biquads |
| Chorus | BBD Chorus (`ce_chorus`) | Boss CE-2 | Rate, Depth | bucket-brigade delay 3.5–11.5 ms, triangle LFO, BBD filters, 50/50 mix |
| | Clone Chorus (`clone_chorus`) | Electro-Harmonix Small Clone | Rate, Depth | deeper sine sweep 2–14 ms, darker |
| Flanger | Jet Flanger (`jet_flanger`) | A/DA Flanger | Manual, Width, Speed, Regen | exponential sweep, ±95 % feedback with soft saturation |
| | Shimmer Flanger (`mistress`) | Electro-Harmonix Electric Mistress | Rate, Range, Color, Filter Matrix | slow sweep; Filter Matrix stops the LFO and Range sets the notch by hand |
| Phaser | Script Phaser (`phase90`) | MXR Phase 90 | Speed, Feedback | four all-pass stages sweeping 180 Hz–2.2 kHz, the "script" feedback |
| | Vibe Phaser (`vibe`) | Shin-ei Uni-Vibe | Speed, Intensity, Chorus/Vibrato | four all-passes with unequal capacitors, a lamp lighting the photocells (slow, uneven sweep) |
| Tremolo | Opto Tremolo (`opto_trem`) | Fender opto tremolo | Speed, Intensity | lamp and photocell lag: a soft, "choppy" pulse |
| | Harmonic Tremolo (`harmonic_trem`) | Fender brownface harmonic vibrato | Speed, Intensity, Crossover | lows and highs pulse in opposite phase |
| Rotary | Rotary Speaker (`rotary`) | Leslie 122 cabinet | Slow/Fast, Drive, Drum/Horn, Ramp, Mix | tube preamp, 800 Hz crossover; horn and drum each a delay swung by the rotor's radius (Doppler, ±32 cents on the horn when fast), a level and (horn) tone that follow where it points, and a cabinet reflection half a turn out of step. Each rotor has its own inertia: 90 % of a speed change takes 0.6 s up / 1.0 s down for the horn, 3.2 s / 2.2 s for the drum (Ramp scales them). Fast, at a 3 kHz tone: the level swings 16.6 dB; loudness −2 dB (lows) to −3.7 dB (highs) against dry. Speeds and times are approximate published 122 figures, to be tuned by ear |
| Delay | Analog Delay (`analog_delay`) | Electro-Harmonix Memory Man / MXR Carbon Copy | Delay 20–600 ms, Regen 0–110 %, Mix, Mod | each repeat darker (filters close as the delay grows, like a slower BBD clock), saturating; runs away past 100 % |
| | Tape Echo (`tape_echo`) | Echoplex / Roland Space Echo | Time 50–800 ms, Repeats, Mix, Wow & Flutter, Tone | tape saturation on record, wow and flutter on playback, band-limited feedback |
| Reverb | Room Reverb (`reverb`) | Freeverb (Jezar, public domain) | Decay, Tone, Mix, Pre-delay | 8 damped combs into 4 all-passes |
| | Spring Reverb (`spring`) | amp spring tank (Fender 6G15) | Dwell, Decay, Tone, Mix | two springs (37 and 41 ms), each loop through 14 all-passes: the dispersion chirp |
| | Plate Reverb (`plate`) | Dattorro's plate (J. AES 45(9), 1997) | Decay, Damping, Pre-delay, Mix | the paper's network, lengths scaled to 48 kHz |

**Checked with test signals** (simulator, defaults unless stated):
- **Level:** every default gives the same RMS level as the input within ±0.5 dB for plucked notes at −26 dBFS RMS (−6 dBFS peaks), except the tremolos (−4 dB, inherent) and the effects that only add a wet signal (+0.4…+1.7 dB).
- **THD of a 220 Hz tone at −23 dBFS RMS**, gain at 0 / default / 100 %:

  | Green | Rodent | Dist One | Round Fuzz | Ram | GoldenDrive | Transparent |
  |---|---|---|---|---|---|---|
  | 10 / 18 / 31 % | 0.8 / 34 / 35 % | 14 / 25 / 30 % | 24 / 43 / 46 % | 5 / 26 / 27 % | 1.4 / 17 / 26 % | 4.8 / 16 / 42 % |
- **Octaves:** Haze Octave Fuzz's octave is 18 dB above the fundamental with Fuzz at 0 and 5 dB above at 60 % (more fuzz, less pure, as on the pedal); Octave Down turns 196 Hz into 98 Hz.
- **Delays:** echoes land at the set time; the first is −4.7 dBFS (analog) and −2.6 dBFS (tape) for a −6 dBFS impulse.
- **Reverb tails (RT60):** Room 1.3 s, Spring 0.8 s, Plate 3.1 s (4.2 s at decay 100 %).
- **Compressors:** a 20 dB step at the input comes out as 5.5 dB (Squash Comp) and 7.4 dB (Smooth Comp).
- **Wah:** peak at 346 Hz, 907 Hz and 2140 Hz with the pedal at 0, 50 and 100 %.
- **CPU on the development PC:** 0.05–2.3 µs per 32-sample block, at most 0.35 % (Vibe). Pedal numbers come with the first board.

**Circuit models.** `core/dsp.h` has the shared parts:
- `OnePole` for RC networks, and `Biquad` (peak, high shelf);
- `rail()`, an op-amp running into its supply;
- `clip()`, a diode or MOSFET knee: one square root, cheaper than tanh;
- `audio_taper()`, a log pot.

The models convert samples to volts (full scale = 2.83 V peak, the codec's 2 Vrms) so the clipping thresholds and rails keep their real values. They are approximations: no oversampling and no exact diode equations, to stay light. Measured on the PC with a 220 Hz tone at −20 dBFS:

| Gain | GoldenDrive THD | Transparent Drive THD |
|---|---|---|
| 0 % | 1.4 % | 4.8 % |
| 50 % | 16.5 % | 26.7 % |
| 100 % | 25.2 % | 39.3 % |

The default volumes give roughly unity level at the default gain.

`Ramp` (in `core/dsp.h`) moves a per-block value smoothly across the block's 32 samples; most effects use it for their gains and coefficients.

### The volume leveler
Sounds differ in loudness by knob settings and by input level; the master volume (up to +6 dB) cannot always make up the difference. Put the leveler **last in the chain** and every preset comes out equally loud; the master volume then fine-tunes by ear.
- **Target (owner):** the loudest peaks at 70 % of full scale (−3.1 dBFS), with no unintended clipping. Matching peaks alone would leave a clean sound ≈ 10 dB quieter than a driven one, because a clean guitar's peaks sit ≈ 20 dB above its RMS and a driven one's only 5–10 dB. So it matches the **loudness** (RMS) to −23 dBFS, where a clean guitar's peaks land at about −3 dBFS, and never lets the recent peaks above −3 dBFS.
- **How:** it measures loudness and peaks over Window (3 s) only while you play: blocks more than 20 dB below the playing's loudness, or below −70 dBFS, are pauses (gating as in EBU R128). Pauses and hiss do not pull the gain up. It turns down within a block and lifts at most 6 dB/s, so it does not pump. Max boost (24 dB) limits how far it lifts a quiet input.
- **Safety:** above −3.1 dBFS a soft knee bends towards −0.9 dBFS, so a sudden harder pick never clips hard.
- **Master volume:** with peaks at −3 dBFS, more than +3 dB of master volume can clip the output.
- **Cost:** a very soft passage held longer than the window comes up slowly (that is what the leveler is for).
- **Measured** with a guitar recording (5 s, played three times, measured on the last pass), input at −18, −6 and 0 dB:

  | Chain | RMS without | RMS with the leveler | Highest peak with it |
  |---|---|---|---|
  | Noise Gate → Plate Reverb | −43.7 … −25.7 dBFS | −24.0 dBFS | −4.0 dBFS |
  | Smooth Comp → Transparent Drive → Green Drive → Spring | −26.7 … −22.9 dBFS | −23.0 dBFS | −14.0 dBFS |
  | Ram Fuzz | −28.1 … −26.8 dBFS | −23.0 dBFS | −16.7 dBFS |
  | Haze Octave Fuzz | −27.4 … −25.2 dBFS | −23.1 … −23.2 dBFS | −15.8 dBFS |

  CPU on the development PC: 0.22 µs per block (0.03 %).

### The hiss reducer
Compressors and drives raise the hiss along with soft notes: −70 dBFS of hiss comes out at −58.9 dBFS after Squash Comp and at −45.3 dBFS after Squash Comp → Green Drive (defaults). A gate cannot help while a soft note holds it open. The hiss reducer works on what the note does not cover:
- **Filter:** a high-pass at Filter feeds a "treble" envelope. When the playing has treble above Threshold, the low-pass opens fully (20 kHz, reached 20 dB above Threshold); when only hiss is up there, it closes to Filter. A soft clean note has little above 2–3 kHz, so the hiss there goes and the note stays.
- **Expander:** below Threshold the level falls 1:2 (−10 dB of input, −20 dB out), at most by Depth, so hiss between notes fades instead of being cut.
- **Where:** after the compressor and the drives, before delay and reverb (their tails then fade naturally).
- **Setting it:** raise Threshold until the hiss between notes drops, then back off if soft notes lose sparkle. Defaults: −45 dB, 20 dB, 2.5 kHz, 200 ms.
- **Measured** with sustained G3 tones (6 harmonics) and −70 dBFS white hiss at the input, on vs off:

  | Chain before it | Hiss alone | Hiss above 6 kHz under a −40 dBFS note | That note's level |
  |---|---|---|---|
  | Smooth Comp | −21.2 dB | −25.6 dB | −0.0 dB |
  | Smooth Comp → Green Drive | −9.6 dB | −21.3 dB | −0.1 dB |
  | Squash Comp → Green Drive, Threshold −35 dB | −11.0 dB | −24.0 dB | −0.1 dB |

  On a real guitar recording (no added hiss) the bands below 6 kHz change by at most 0.2 dB. CPU on the development PC: 0.70 µs per block (0.11 %).

## 6. Running effects on the PC
**The test bench: `build/sim/lab/spidola-lab`.** Text is in Roboto and the name in Climate Crisis, the concept art's lettering (`firmware/sim/lab/fonts/`, made by `tools/lab_fonts.py`). Its colours, shapes and pictures come from a theme ([themes.md](themes.md)); the first, Spidola, is the concept art's screen: a dark background, the pedal's orange as accent, and the top-face beams (deep red to yellow) in the title band and the spectrum.
- **Top:** input and volume, level meters, CPU load, presets, a live **spectrum** (output filled in the beam colours, input as a cream line; 20 Hz–20 kHz, −96…0 dBFS, 4096-point FFT), the **tuner**, and the **preset loop**.
- **Tuner** (beside the spectrum, always on, on the dry input): the note in the title lettering with its octave, a ±50-cent scale in the beam colours (deep red at the ends, the yellow core in the middle) with a cream needle, and the cents and Hz below. Within ±2 cents the note and needle turn yellow; the last note stays, dimmed, for 0.6 s after the string fades. **A4 440 Hz** at the top opens the reference pitch: a slider (415–466 Hz), quick buttons 432/440/442/444, right-click to go back to 440. Kept in `~/.config/spidola/tuner.txt`. Detection runs in the window's thread, not the audio callback (§4, The tuner).
- **Chain:** the pedals from IN to OUT, left to right, each with its category colour: a stripe on top, a light that shows on/off, and the whole pedal filled in that colour when it is selected.
  - **Click** a pedal to show its settings in the panel below; **drag** it into a gap between two pedals (an orange bar shows where it lands); click its **light** to switch it on or off; **right-click** for Switch off and Remove; **Delete** removes the selected one.
  - Up to 12 pedals. When the chain does not fit in one row it takes two rows of equal length (the upper one is longer by one if the count is odd), both centred. A cable with arrows runs from the end of the upper row back to the start of the lower one.
  - **+ Add effect** opens a menu with one submenu per category.
- **Category colours** (in the theme; built in: `sim/lab/themes/Spidola/theme.txt`): Utility teal, Dynamics yellow, Overdrive red, Distortion pink, Fuzz purple, Octave lilac, Filter green, Chorus blue, Flanger indigo, Phaser mint, Tremolo rose, Rotary teak, Delay orange, Reverb cream. The amp panel uses tolex brown. COMP, DRV, LOOP and DLY keep the concept's colours.
- **It starts where you left off.** The chain is saved every second while it changes, and when the lab closes, to `~/.config/spidola/autosave.txt`. The very first start uses the factory chain (`sim/lab/factory/start.txt`, the owner's: Noise Gate → GoldenDrive → Plate Reverb), and installs the factory presets and preset loop (`factory/presets/`, `factory/loop.txt`) when the computer has no presets folder yet; the plugin does the same. A chain given on the command line replaces it:
  ```
  spidola-lab screamer drive=70 analog_delay delay=300 bypass=1 plate
  ```
- **Presets:** type a name and press **Save**; **Load** lists the saved ones; **Clear** empties the chain. Presets are text files in `~/.config/spidola/presets/`, one line per block, in the same words as the command line, so they can be edited by hand or passed to `spidola-sim`.
- **Sharing presets** (owner): a preset is its `.txt` file. **Load → Import a preset file...** (or dropping the file on the window) plays it and saves it among the presets, byte for byte; a different preset with the same name is kept, and the new one becomes "Name 2". A file that does not load is not saved. **Load → Open the presets folder** shows the folder. The plugin has both (DPF's file browser).
- **Mute** (beside Volume, key **M**): silences the output with a 5 ms fade (no click), e.g. while talking; the tuner still listens. Lab and plugin.
- **Looper** (bottom right): one button that records, plays and overdubs, plus Stop, Clear and the loop level; keys **L** (the button) and **K** (stop/start); the click (key **C**), the count-in and the click level below. It runs after the chain and outside the presets, so you can record a clean backing part, load a lead preset and solo over it (§4, The looper).
- **Preset loop** (top right, like a set list): up to 9 saved presets. **+ Add** puts the current preset in; drag an entry onto another to take its place, or right-click it to move or remove it. More entries than fit go into two columns; long names end in "..." (hover for the whole name). Keys **1–9** load an entry; **Space** switches back and forth between the last two presets loaded. Kept in `~/.config/spidola/loop.txt`.
- **Window size:** the layout is designed for 1500 x 860; in a smaller window everything shrinks with it (`fit_scale` in `lab_ui.h`, down to half size), in the plugin too. `--size WxH` opens the lab at that size.
- **Audio** on Linux goes through PipeWire's JACK support, which Fedora installs by default. The lab tries the system's `libjack.so.0` first and then PipeWire's own copy, because on Ubuntu and Debian the first one is JACK2's, which finds no server (status 17). The lab connects its output to the first two outputs and its input to the first input of an audio interface. Pick another input in the **Input** menu; on a Scarlett Solo the instrument jack is the second input. The same menu lists the outputs: pairs of an interface's outputs, or on Windows and macOS the output devices, the computer's own included (owner); left and right go to the pair. On Windows in ASIO mode, the computer's own outputs come after the driver's pairs; picking one stops ASIO and opens the interface's input through WASAPI. Like the input, the choice is not kept across starts.
- **Only audio interfaces (owner, `ONLY_INTERFACES` in `sim/lab/audio.h`; outputs on Windows and macOS excepted since 2026-12-06):** the computer's own sound chip, webcams and Bluetooth headsets are hidden, because a laptop chip can stall PipeWire at the lab's 64-frame cycles (README "Issues found"). On Linux a card counts as built in when udev puts it on another bus than USB (`/run/udev/data/+sound:card*`); the lab only starts its audio when an interface with both an input and an output is plugged in. On Windows and macOS miniaudio gives no bus, so devices are hidden by name (Realtek, Intel, MacBook, webcam, Bluetooth, …) and an input must have an output on the same hardware.
- **Without a guitar:** drop a 48 kHz WAV file on the window. It loops as the input.
- **Amp** (bottom, between the settings and the looper), three tabs:
  - **Neural:** **Load model...** opens a file browser, or drop a `.nam` file on the window; on/off, Input and Level; the model's name and size are shown.
  - **Modelled:** the fitted amp (§4); on/off, Input and Level. Choosing the Neural or Modelled tab picks which amp plays; only one runs.
  - **Cabinet:** on/off and Level; **Load IR...** loads an impulse response, **Built-in** goes back to the fitted cabinet.
  The choice, the knobs, the model and the IR come back at the next start (`amp.txt`, `amp_model.txt`, `cab_ir.txt`).
- **Settings** (key **comma**, Ctrl+comma or Cmd+comma, or the **Settings** button in the footer): **Audio** (input and output, the backend, **Look for interfaces again**), **MIDI**, **Keys** (every key and mouse action) and **General** (the theme, see [themes.md](themes.md); update check; the settings folder).
- **Interface re-check:** without audio the lab tries again every `AUDIO_RETRY_S` (3 s), in the background (on Windows on the window's thread, because an ASIO driver belongs to the thread that loads it; the window may pause briefly), so an interface plugged in later is found without a restart; the input and output chosen before are kept if they are still there. A stuck PipeWire is not retried (it needs a restart by hand). With audio running, **Look for interfaces again** in Settings reopens the audio, for a second interface on Windows or macOS (JACK lists new ports by itself).
- **MIDI** (`core/midi.h`, `sim/lab/midi_port.*`, RtMidi; ALSA on Linux, Core MIDI on macOS, Windows MM): one input port and a channel (or Omni). Program change *n* plays preset loop entry *n* + 1; **Learn** maps a control change to the knob moved last (the first pedal of that type in the chain; the light maps to on/off); the MIDI clock sets the tempo (average over one quarter note, dropped after 0.5 s without ticks). Messages pass from the MIDI thread to the window through a lock-free queue of 64; the knobs then change as if moved by hand. Kept in `midi.txt`. On Linux the lab builds without MIDI if the ALSA headers are missing.
- **Send to pedal** (beside Clear): saves the chain on the pedal under the name in the preset box ("Lab" if empty) and plays it, over USB ([usb-protocol.md](usb-protocol.md)). Tested against a simulated pedal (the real control code on a pseudo-terminal); the pedal's USB side comes with the first board.
- **Screenshots:** `spidola-lab --screenshot out.bmp --file guitar.wav <chain>` renders the window without audio; the file runs through the chain once, so the spectrum shows it.
- **Latency:** PipeWire's default cycle is 1024 frames (21 ms); buffered about three times, that is ≈ 64 ms. While it runs, the lab asks PipeWire for 64-frame cycles (`PIPEWIRE_QUANTUM=64/48000`), and PipeWire goes back to normal when the lab closes. The top of the window shows the cycle actually in use. Start the lab with `PIPEWIRE_QUANTUM=128/48000` in front of the command for a different size.
- **Same delay as the pedal:** when the cycle is a multiple of 32 frames (PipeWire's always are), the lab adds no delay of its own. The latency shown is the interface's and PipeWire's.
- **Sliders:** the box beside each slider takes a typed value (press Enter); right-click resets a slider.
- **SYNC and LFO** beside each knob's name (§4, Tempo sync and LFOs). A time or rate knob set by hand shows its nearest note value ("≈ 1/8d at 96 BPM"); an automated one shows its live value in the pedal's colour.
- **Tempo** at the top right of the chain: drag, double-click to type, **Tap**, or key **T** (the average of the last five taps; a gap over 2 s starts again).
- **Preset switching** goes through the spare chain (§4, The preset switch): loading a preset never stops the sound.
- **Report a bug** (bottom right, beside the version): the user describes the problem; the lab saves one text file to `Documents/Spidola reports/` with the version and commit, the computer (system, processor, sound servers and cards; `sim/lab/report.cpp`), the window and displays, every audio device and what happened when it was tried, the chain as preset words, every preset and the preset loop, the tuner, the looper and the last 30 messages. The home folder's name becomes `~`. **Send through GitHub** also copies the report and opens a new issue with its title and first lines (the address is kept under 1900 characters, so the rest is pasted); GitHub emails the owner, and no server or address is in the program.
- **Version:** `SL-<platform><major>.<features>.<fixes>` (owner), e.g. `SL-L1.0.0`; platform L Linux, W Windows, M macOS. Set in `sim/lab/CMakeLists.txt` (`LAB_VERSION`): once per release, not per commit (owner, 2026-12-15): a fix release adds 1 to the last number, a feature release to the middle one. Each release has a section in [release-notes.md](release-notes.md). The plugin reports the same numbers to the DAW.
- **Other systems:** on Windows the lab first tries the interfaces' ASIO drivers (owner, `USE_ASIO`): ASIO reaches the interface's own short buffers, while WASAPI adds Windows' buffering that the lab cannot measure. It runs the driver at 48 kHz with the buffer set in the interface's control panel, and shows the driver's own round-trip figure; built-in chips are skipped and wrappers (ASIO4ALL, FlexASIO) come last. If no driver starts, the audio goes through miniaudio: WASAPI (exclusive mode first) on Windows, Core Audio on macOS (`sim/lab/audio_miniaudio.cpp`, ASIO included); every input jack of every device is listed, and the output goes to the same interface when its name matches. Settings live in `%APPDATA%\Spidola` and `~/Library/Application Support/Spidola`. GitHub Actions builds and tests all three systems on every push and packages the lab with [lab-quickstart.md](lab-quickstart.md), the guide for testers.

**Offline, sample-exact:**
```
build/sim/spidola-sim guitar.wav out.wav gain level=6 fx_loop
```
- The input must be 48 kHz (convert with `sox in.wav -r 48000 out.wav`); the output is mono 32-bit float.
- The simulator prints the peak level and the CPU time per block on this PC.

**In a DAW: the Spidola plugin** (`build/bin/spidola.vst3` or `spidola.clap`, on macOS also `spidola.component`; owner, 2026-12-04):
1. Point the DAW at `build/bin`, or link the bundle into `~/.vst3` or `~/.clap`. Use the DAW's own download, not a Flatpak (README, "Build from source").
2. Set the project to 48 kHz. At another rate the window says so in red.
   - **Short cycles:** with JACK on PipeWire the DAW gets PipeWire's default cycle of 1024 frames (21.3 ms), about 40–60 ms in and out. Start the DAW as the lab starts itself: `PIPEWIRE_QUANTUM=64/48000 /opt/REAPER/reaper` (1.3 ms cycles; use 128 if it crackles).
3. Put Spidola on a guitar track. Its window is the lab's screen: chain, + Add effect, knobs with SYNC and LFO, tempo and Tap, presets, the preset loop with keys 1–9 and Space, Send to pedal, spectrum, tuner and Report a bug (saved in `~/.config/spidola/reports/`).
4. **Saved with the project:** the chain (as preset words) is the plugin's state, so the DAW project brings it back. Presets, the preset loop and the tuner pitch are the lab's files in `~/.config/spidola/`, shared with the lab.
5. **Not in the plugin:** the amps and the cabinet (use NAM's own plugin after Spidola), the looper (the DAW records and loops) and MIDI learn (the DAW maps MIDI to the plugin's parameters). One instance per track; each has its own chain.
- How it works: DPF opens an OpenGL window; Dear ImGui draws the lab's `Screen` in it (`platform/plugin/spidola/spidola_ui.cpp`) and works on the plugin's chain directly (DPF's direct access), the same way the lab does. The fonts are built into the plugin (`embed_fonts.cmake`).
- `-DSPIDOLA_EFFECT_PLUGINS=ON` also builds one VST3/CLAP/LV2 plugin per effect, with the effect's own parameters plus bypass and volume, to test one effect alone.

**What is the same, and what is not:**
- **The sound is identical to the pedal's.** The plugin cuts the host's buffers into 32-sample blocks.
- **The plugin adds those 32 samples (0.67 ms) as latency** and reports it to the host.
- **Total latency on the PC is the interface's** (Focusrite: a few ms; see [versions.md](versions.md) §4) plus those 0.67 ms.
- **PC CPU numbers are not the pedal's.** Measure on the first board.
- **Keep the DAW at 48 kHz.** At other rates the effect runs, but time-based settings are off by the rate ratio.

## 7. The pedal's firmware
`firmware/platform/pedal/` compiles for the STM32H743ZIT6 but **has not run on hardware yet**; the first board is the test.

### Build
```
cmake -S firmware -B build/pedal -G Ninja --toolchain platform/pedal/toolchain.cmake
cmake --build build/pedal
```
- **Compiler:** Arm GNU Toolchain 14.3.Rel1 (`arm-none-eabi`), on the `PATH` or unpacked in `~/.local/share/arm-gnu-toolchain/`.
- **Output:** `spidola.elf`, `.bin` and `.hex` in `build/pedal/platform/pedal/`.
- **Linker warnings:** six lines like `_close is not implemented` are expected; the pedal has no files or console.

### Files
| File | Job |
|---|---|
| `main.cpp` | start-up, the order chain → amp → looper, fault codes |
| `clocks.cpp` | crystal, voltage, PLLs |
| `memory.cpp` | memory protection, SDRAM, caches, SDRAM test |
| `flash.cpp` | QSPI flash under littlefs, polled |
| `audio.cpp` | SAI and DMA to the codec, float conversion |
| `gpio.*`, `pins.h` | pins; `pins.h` is generated in the build from `pinmap.csv` by `tools/pinmap.py` |

### Clocks
All from the 16 MHz crystal:
| Clock | Frequency |
|---|---|
| CPU | 480 MHz (needs chip revision V) |
| Bus / peripherals | 240 / 120 MHz |
| SDRAM | 100 MHz |
| QSPI flash | 50 MHz |
| Codec BCLK / FSYNC | 3.072 MHz / 48 kHz |
| USB | 48 MHz |

### Memory
| Memory | Size | Holds |
|---|---|---|
| Flash | 2 MB | program |
| DTCM | 128 KB | stack |
| AXI SRAM | 512 KB | variables, heap |
| D2 SRAM | 32 KB used, uncached | audio DMA buffers |
| SDRAM | 64 MB, cached | effect memory of both engines, looper, amp |

### Audio
- The codec's data ride on SAI1: block A sends and makes the clocks, block B receives in step with it.
- DMA fills one half (32 frames) while the interrupt processes the other. In → out through the buffers is 64 samples (1.33 ms), plus the codec's filters.

### Fault codes
If the start fails, or the audio or the program stops later, the relay goes to bypass and the FS1 LED blinks a code, again and again:
| Blinks | Meaning |
|---|---|
| 1 | clocks: no crystal, or an old chip revision |
| 2 | SDRAM |
| 3 | QSPI flash or its file system |
| 4 | audio interface |
| 5 | crash (HardFault) |

## 8. Still to come
In roadmap order:
- the UI simulator (LVGL);
- the pedal's knobs, footswitches and display, and its USB serial port for the control protocol;
- the amp on the pedal: CPU measured on the first board, models from flash.
