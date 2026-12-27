# v1 requirements (draft)

- Drafted on 2026-11-28 from the owner's notes and the old needs study in `old/`.
- **Next step:** the owner reviews the priorities and targets, then we freeze the v1 scope (roadmap, Phase 1).
- Open questions are numbered Q1, Q2, … and listed in [open-questions.md](open-questions.md).

**Priorities:**
- **Must:** v1 is not done without it.
- **Should:** in v1 if it fits.
- **Could:** later, but the v1 hardware should not block it.
- **Won't (v1):** out of scope for v1.

## 1. Vision
A digital multi-effect pedal that is also a playground:
- Effects are blocks you can reorder freely, and the analogue FX loop is just another block.
- Anyone can write a new block in C++ and flash it over USB.
- Hardware and firmware are open.
- It boots instantly and feels like an analogue pedal: no audible latency.

## 2. Who it is for
1. The owner: a toy for writing effects.
2. DIY builders and programmers: they build it from the files and write their own effects.
3. Musicians: they buy an assembled unit, use the stock effects, and maybe start programming later.

## 3. Features

### Audio
| ID | Feature | Priority | Notes |
|---|---|---|---|
| A1 | Mono instrument input, mono output | Must | 1 MΩ input impedance |
| A2 | FX loop (send + return jacks), usable as a block anywhere in the chain | Must | Owner's feature 1. Needs 2 inputs + 2 outputs, which is a standard stereo codec |
| A3 | Low latency | Must | Target < 2 ms (§4, §5.2) |
| A4 | 24-bit / 48 kHz converters, 32-bit float processing | Must | §5.1 |
| A5 | Signal still passes when the pedal is off or crashes (relay bypass) | Should | Stage reliability |
| A6 | Stereo output | Won't (v1) | Owner, 2026-11-28: the pedal goes straight into an amp. Maybe v2 |
| A7 | USB audio interface (record to a computer) | Won't (v1) | |
| A8 | Several instrument inputs (the old "channels" concept) | Won't (v1) | |

### Effect chain and presets
| ID | Feature | Priority | Notes |
|---|---|---|---|
| C1 | Effects are blocks: add, remove, reorder, bypass each one, edit its parameters | Must | Owner's feature 2 |
| C2 | Presets: save and recall the whole chain with all parameters | Must | |
| C3 | Preset switch with no audible gap (< 10 ms) | Must | Target from the old patent draft |
| C4 | Delay and reverb tails ring out after a preset switch (spillover) | Could | |
| C5 | Starter effects: boost, overdrive, distortion, fuzz, EQ, compressor, noise gate, delay, reverb, chorus, tremolo | Must: 6–8 of them; Should: the rest | Old needs study: ≥ 5 effects is the limit, > 8 is ideal |
| C6 | Tuner | Should | Old concept; cheap in software |
| C7 | Looper | Could | Needs external SDRAM |
| C8 | Amp/cab simulation (IR loader, neural amp models) | Could | Small neural models only (GRU size 8–10 or NAM nano-class, ≈ 40 % CPU); full-size models are v2 (owner, 2026-12-02; [versions.md](versions.md) §3) |

### Programming and updates
| ID | Feature | Priority | Notes |
|---|---|---|---|
| P1 | Effect SDK: write a new effect as one C++ folder, rebuild, flash over USB | Must | Owner's feature 3 |
| P2 | Firmware update over USB, no debugger needed | Must | E.g. from the browser (WebUSB DFU) |
| P3 | PC simulator: the same effect code runs on a laptop, on WAV files and live audio | Must | Write and hear effects without the pedal. Continues `old/live_testing` |
| P4 | Example effects with tests and a "write your first effect" tutorial | Must | The "learn on the way" part |
| P5 | Visual or DSL authoring (plugdata/Pure Data, FAUST) | Could | Both can already generate code for STM32 boards |
| P6 | Load new effects without reflashing (plugins) | Won't (v1) | In v1, rebuild + flash takes about a minute |
| P7 | The effects also build as a VST3/CLAP plugin, from the same code | Should | Owner, 2026-12-02: write and test effects in a DAW before the hardware exists. Owner, 2026-12-04: one Spidola plugin with the lab's screen and presets. Same sound; the PC's latency is set by its audio interface ([versions.md](versions.md) §4) |

### Controls and UI
| ID | Feature | Priority | Notes |
|---|---|---|---|
| U1 | 2 footswitches: FS1 cycles through the presets, FS2 switches to the selected one | Must | Owner, 2026-11-28 |
| U2 | Three identical endless knobs beside the screen: SELECT (scroll and select), VALUE (change the parameter), VOLUME (master) | Must | Owner, 2026-11-28, plus BACK and SAVE buttons |
| U3 | Large colour screen as the main control surface: chain view, parameters, tuner | Must | Owner, 2026-11-28: 3.5" IPS, 320 × 480 |
| U4 | Computer editor (chain, parameters, presets) over USB | Should | |
| U5 | Wireless phone control | Won't (v1) | Owner, 2026-11-28: no radio in v1, USB-C only (§5.3) |
| U6 | Expression pedal input (TRS jack) | Should | The jack is on the v1 board; its software comes later (owner, 2026-12-04) |
| U7 | MIDI in (TRS or USB) for preset changes | Won't (v1) | Moved to v2 (owner, 2026-12-04). The lab on the computer has MIDI |

### Physical and power
| ID | Feature | Priority | Notes |
|---|---|---|---|
| H1 | Standard 9 V DC: 5.5 × 2.1 mm barrel, centre-negative (Boss style), reverse-polarity protected | Must | Owner, 2026-11-28: any pedal power supply must fit |
| H2 | Current draw ≤ 500 mA at 9 V | Should | Runs from the 9 V / 500 mA outputs that pedal supplies usually have one or two of; their 100 mA outputs are not enough (owner, 2026-12-27) |
| H3 | Metal enclosure that survives being stomped on | Must | Old needs study |
| H4 | Footprint ≤ 20 × 15 cm | Should | Old needs study: ideal 15 × 10 × 8 cm, limit 20 × 15 × 12 cm |
| H5 | Top-mounted jacks | Could | Saves pedalboard space |
| H6 | Sound within ≤ 2 s of power-on | Should | MCU-based pedals boot in under 1 s; Linux-based ones take tens of seconds |

### Open source and sharing
| ID | Feature | Priority | Notes |
|---|---|---|---|
| O1 | All design files public: firmware, KiCad, enclosure STEP, BOM | Must | Copyleft, see [LICENSE](../LICENSE) |
| O2 | Website with build guide and effect tutorial | Must (for release) | Phase 6 |
| O3 | Assembled units can be ordered from the owner | Should (for release) | Legal requirements: Q8 |

## 4. Proposed numeric targets
These are proposals: confirm them in Phase 2 and verify them by measurement in Phase 5.

| Quantity | Target |
|---|---|
| Latency, analogue in → out, full chain | < 2 ms |
| Latency with the FX loop block in the chain | < 4 ms (§5.2) |
| Converters | 24-bit, 48 kHz; float32 inside |
| Audio block size | 16–32 samples |
| Dynamic range, in → out, dry | ≥ 100 dB(A) |
| THD+N, 1 kHz, nominal level, dry | ≤ 0.01 % |
| Frequency response, dry | 20 Hz – 20 kHz, ± 0.5 dB |
| Input impedance | 1 MΩ |
| Max input before clipping | ≥ +8 dBu (≈ 5.5 V peak-to-peak), enough for hot passive pickups |
| CPU load with a full chain | ≤ 70 % (headroom) |
| Preset switch | < 10 ms, no click |
| Boot to sound | ≤ 2 s |
| Power | 9 V, ≤ 500 mA |

## 5. Notes on the owner's questions

### 5.1 Is 24-bit / 44.1 kHz the standard?
- **Close, but not quite:**
  - 16-bit / 44.1 kHz is the CD standard.
  - 24-bit / 48 kHz is the pro-audio and video standard, and it is what most digital guitar gear uses.
  - "Hi-res" usually means 24-bit / 96 kHz or more.
- **Bit depth costs nothing in latency or CPU,** because processing happens in float32 anyway. Real 24-bit converters reach about 100–120 dB of dynamic range. The analogue circuit and the guitar's own noise set the floor, so 24 bits are plenty.
- **Sample rate does cost CPU:** a higher rate means more work for every effect, and 48 kHz already covers the audible band.
  - It matters for distortion, which creates aliasing. The fix is to oversample (2–8×) only inside the distortion blocks, not the whole chain.
- **Proposal:** 24-bit converters at 48 kHz, float32 processing.

### 5.2 Where latency comes from
Latency depends on the block size and the converter filters, not on the bit depth.

| Stage | Block of 32 samples | Block of 16 samples |
|---|---|---|
| ADC + DAC digital filters (depends on the codec) | 0.3–1.0 ms | 0.3–1.0 ms |
| Input block + output block (2 × block / 48 kHz) | 1.33 ms | 0.67 ms |
| **Round trip** | **≈ 1.6–2.3 ms** | **≈ 1.0–1.7 ms** |

- To reach the < 2 ms target, pick a codec with a low-latency filter option and use blocks of 16–32 samples.
- **Perspective:** sound travels about 34 cm per ms, so 2 ms is like standing 0.7 m further from your amp. Players usually stop noticing somewhere below about 5 ms.
- **The FX loop adds one more round trip:** the signal leaves through the DAC, passes the external pedal and comes back through the ADC. This is why its target is < 4 ms. It also makes small blocks more important.

### 5.3 Wireless control and the metal box
**Owner decision (2026-11-28): no radio in v1.** Control is over USB-C. This section stays as the background for a later version.

- **The metal box is a real problem.** A metal enclosure blocks 2.4 GHz. The antenna needs a non-metal window: behind the display window, under a plastic panel, or an external stub antenna on a module with a u.FL connector. This is a known, solvable problem.
- **Where the noise risk really is:**
  - The 2.4 GHz signal itself is far above audio.
  - The real risk is the radio's current bursts (one per connection interval) leaking into the analogue ground or supply, which you hear as ticking or buzz.
  - The fix: put the radio on its own module with its own regulator, far from the analogue section, with a clean ground layout. We measure the result in Phase 5.
- **The phone side:**
  - Web Bluetooth works in Chrome on Android and desktop, but not in iPhone browsers. So BLE means writing a native iOS app, which is a big job.
  - Alternative: the pedal opens a WiFi hotspot and serves a web page. Every phone browser works and no app is needed. The costs: higher current draw, and the phone leaves its normal WiFi while connected.
- **Legal:** once the pedal has a radio, the EU Radio Equipment Directive applies when selling it. A pre-certified module (e.g. an ESP32 module) makes that much easier.
- **If a later version adds it:** use a pre-certified module (e.g. ESP32) with its antenna behind a non-metal window, and reuse the USB control protocol.

### 5.4 What already exists (so we know what is unique)
- **Line 6 HX Stomp and similar:** the FX loop is a movable block, with presets and an editor. But it is closed: you cannot add your own effects.
- **MOD Dwarf:** an open plugin ecosystem and a browser editor. But it is Linux-based, costs several hundred euros, and boots slowly.
- **DIY pedals built on the Daisy Seed** (PedalPCB Terrarium, GuitarML Funbox, Cleveland Music Hothouse): open, programmable and cheap. But they run one effect at a time, with no screen, no chain editor and no FX loop.
- **Our niche is the combination:**
  - open hardware and open firmware,
  - a chain editor with an FX loop block,
  - a large screen with hands-on controls, plus a computer editor,
  - instant boot and low latency,
  - a DIY price.
