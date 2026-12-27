# firmware

Pedal firmware, the PC simulator and the plugins, in C++17. Architecture, the effect API and how to add an effect: [docs/firmware.md](../docs/firmware.md).

- `core/`: effect API, parameters, chain engine, FX loop block. No hardware code.
- `effects/<name>/`: one folder per effect. `effects/CMakeLists.txt` is the one place they are registered.
- `platform/host/`: PC helpers. `platform/plugin/`: the Spidola plugin (VST3 and CLAP, on macOS also AU; DPF); `-DSPIDOLA_EFFECT_PLUGINS=ON` adds one plugin per effect. `platform/<board>/`: later, the dev board and the pedal.
- `sim/`: `spidola-sim` runs a WAV file through a chain, block by block as the pedal does. `sim/lab/`: `spidola-lab`, the graphical test bench with live audio through PipeWire/JACK.
- `tests/`: host tests for the core and for every registered effect.

Build and test from the repo root:
```
cmake -S firmware -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```
