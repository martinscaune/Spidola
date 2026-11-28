# firmware

Pedal firmware and the PC simulator, in C++17. Starts in Phase 4.

Planned layout:
- `core/`: chain engine, effect API, presets. No hardware code.
- `effects/<name>/`: one folder per effect.
- `platform/<board>/`: everything hardware-specific (audio, controls, display, USB).
- `sim/`: PC host that runs the same effects on WAV files or live audio.
- `tests/`: host tests for every effect.
