# Write your first effect

In this tutorial you write a **Bit Crusher**: a lo-fi effect that rounds the sound to fewer bits and holds each sample for a while. It takes about 40 lines of C++. You build it, test it, hear it, and it shows up in the lab and in the Spidola plugin, with no other code to touch. The same code runs on the pedal. The project already ships a fuller one (`bit_crusher`, shown as Bit Crusher), so yours is named My Crusher; compare the two when you are done.

You need:
- a C++17 compiler, CMake and Ninja (on Windows: MSYS2 UCRT64);
- the repository, built once as in the README's "Build from source";
- some C++. No DSP background is needed.

## 1. How an effect works
- An effect is one class in its own folder, `firmware/effects/<name>/<name>.h`.
- The pedal hands it **blocks of 32 samples** (0.67 ms at 48 kHz). The samples are mono floats, about −1 to +1.
- The effect changes them **in place**.
- Its knobs are **parameters**: each has a range and a default, and is smoothed so turning it never clicks.
- The engine does the rest: chain order, bypass, presets, the gap-free preset switch and the lab's sliders.

The whole interface is in `firmware/core/effect.h`, and the reference effect is `firmware/effects/gain/gain.h`. [firmware.md §3](firmware.md#3-the-effect-api) lists every member.

## 2. Make the folder
Copy the reference effect and rename it:

```
cp -r firmware/effects/gain firmware/effects/crusher
mv firmware/effects/crusher/gain.h firmware/effects/crusher/crusher.h
```

The folder name (`crusher`) is the effect's id. It is used in presets (`crusher bits=4`), and on the command line. Use lower case and underscores.

## 3. Write the effect
Replace the contents of `firmware/effects/crusher/crusher.h` with:

```cpp
// SPDX-License-Identifier: GPL-3.0-or-later
// Bit Crusher: fewer bits and a lower sample rate, for lo-fi grit.
#pragma once
#include "core/effect.h"
#include <cmath>
#include <iterator>

namespace fx::crusher {

/// Rounds each sample to fewer levels and holds it for a few samples.
class Effect final : public spidola::Effect {
public:
    static constexpr spidola::ParamSpec PARAMS[] = {
        {"bits", "Bits", "", 2.0f, 16.0f, 8.0f, false},
        {"hold", "Hold", "samples", 1.0f, 32.0f, 4.0f, false},
        {"mix", "Mix", "%", 0.0f, 100.0f, 100.0f, false},
    };
    static constexpr spidola::EffectInfo INFO = {"crusher", "My Crusher", PARAMS, std::size(PARAMS), "Distortion"};

    Effect() noexcept : spidola::Effect(INFO) {}

    /// Every `hold` samples takes a new sample, rounded to 2^(bits-1) steps; mixes it with the dry sound.
    void process(float* buf) noexcept override {
        for (std::size_t i = 0; i < spidola::BLOCK; ++i) {
            const float bits = param(0).next(), hold = param(1).next(), mix = param(2).next() * 0.01f;
            if (++count_ >= hold) {
                count_ = 0.0f;
                const float steps = std::exp2(bits - 1.0f);
                held_ = std::round(buf[i] * steps) / steps;
            }
            buf[i] += mix * (held_ - buf[i]);
        }
    }
    /// Forgets the held sample.
    void reset() noexcept override {
        held_ = 0.0f;
        count_ = 0.0f;
    }

private:
    float held_ = 0.0f;  // the sample being held
    float count_ = 0.0f; // samples since it was taken
};

} // namespace fx::crusher
```

What each part does:
- **`PARAMS`:** one line per knob. The fields are id (used in presets), name (shown on screen), unit, minimum, maximum, default, and whether the knob is logarithmic. At most 10 knobs.
- **`INFO`:** the id, which must equal the folder name (the build checks it), and the name shown on the pedal. The name should say what kind of effect it is. Then the parameters and the category, which sets the menu group and the colour: Utility, Dynamics, Overdrive, Distortion, Fuzz, Octave, Filter, Chorus, Flanger, Phaser, Tremolo, Delay or Reverb.
- **`process`:** runs for every block, on the audio thread. `param(i).next()` gives the knob's smoothed value for this sample.
  - For costly maths, `param(i).next_block()` gives one value per block instead; `gain.h` shows how.
- **`reset`:** clears what the effect remembers. It runs when the effect is loaded, and when a preset jumps the knobs.

## 4. Register it
Add the name to the list in `firmware/effects/CMakeLists.txt`:

```cmake
set(SPIDOLA_EFFECTS
    gain
    ...
    reverb spring plate
    crusher
)
```

That list is the only one there is. It generates the effect registry for the engine and the menus of the lab and the plugin.

## 5. Build and test
From the repository root:

```
cmake -S firmware -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

`effects_test` finds the new effect by itself and checks it:
- it gives finite output (no NaN or Inf) for silence, an impulse, a sine, noise and a square wave, at the default, minimum and maximum knob settings;
- its output stays below +36 dBFS;
- bypass passes the sound unchanged;
- it reports the CPU time per block.

The line for the Bit Crusher looks like this (the time is from the development PC):

```
crusher      finite, bounded, bypass ok   0.168 µs/block avg (0.025 % of 667 µs), worst 2.23 µs
```

## 6. Hear it
- **WAV file:** run a 48 kHz WAV through it, with the knobs set on the command line:
  ```
  build/sim/spidola-sim in.wav out.wav crusher bits=3 hold=8
  ```
  With a sine of peak 0.5, `bits=3` gives exactly five levels (−0.5, −0.25, 0, 0.25, 0.5), and every new value lasts 8 samples.
- **Live:** start `build/sim/spidola-lab`. **+ Add effect → Distortion → My Crusher**, then play.
- **In a DAW:** load the Spidola plugin from `build/bin/` (VST3 or CLAP), then **+ Add effect → Distortion → My Crusher**.

## 7. The rules of the audio thread
`process()` must finish in time for every block, or the sound drops out. So inside it:
- no `new`, `malloc`, `std::vector` growth or `std::string`;
- no locks, files, `printf` or anything else that can wait;
- nothing that can throw (the pedal's firmware is built without exceptions).

What you need, you take before audio starts:
- **Small state** (a few numbers, a filter) goes in the class, like `held_` above. An effect object may be at most 4 KB.
- **Long buffers** (delay lines, reverb tails) come from the slot's memory in `prepare()`. On the pedal that is the external SDRAM, 2 MB per slot. A delay, from `effects/analog_delay/analog_delay.h`:
  ```cpp
  bool prepare(Arena& mem) noexcept override { return line_.init(mem, 31200); } // 650 ms at 48 kHz
  ```
  `core/dsp.h` has the delay line and other shared parts: filters, LFO phase, envelope follower, soft clippers. Reuse them rather than writing your own.

## 8. Next steps
- Read a few effects in `firmware/effects/`: `opto_trem` (an LFO), `analog_delay` (a delay line), `screamer` (a circuit model).
- Check the level: an effect at its default settings should be about as loud as its input. [firmware.md §5](firmware.md#5-the-effects) shows how the library was measured.
- Share it: open a pull request with the folder and the one line in `CMakeLists.txt`.
