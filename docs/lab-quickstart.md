# Spīdola Lab: quick start

Spīdola Lab is the test bench of Spīdola, an open-source multi-effect guitar pedal that is still being built. It runs the pedal's effects on your computer, live through your audio interface. Please try it, play with it, and **report everything that is odd, broken or hard to use** (see the end).

The version is shown at the bottom right, e.g. `SL-W1.0.0`: SL is Spīdola Lab, the letter is the system (W Windows, M macOS, L Linux), then major version, features, fixes.

## Start it
- **Windows:** unzip, open the folder, run `spidola-lab.exe`. Windows may warn that the app is unknown: click **More info → Run anyway**.
- **macOS:** unzip, then in Terminal: `xattr -dr com.apple.quarantine spidola-lab` (inside the folder) and `./spidola-lab`. Allow microphone access when asked; that is how macOS names audio input.
- **Linux:** the lab uses PipeWire's JACK support. Fedora has it; on Ubuntu or Debian install `pipewire-jack` and start the lab with `pw-jack ./spidola-lab`. If sound stops everywhere, run `systemctl --user restart wireplumber pipewire pipewire-pulse`.
- Keep the `fonts` folder next to the program.

## Sound
- Plug the guitar into your audio interface (a USB interface such as a Focusrite works best; a laptop's own input is noisy and slow).
- The lab only works with an audio interface: the computer's own sound chip is not offered. Plug the interface in before starting the lab.
- Pick the input in the **Input** menu at the top left. On a Focusrite Solo the guitar jack is **input 2**.
- Set the interface to **48 kHz** if its software lets you.
- The top line shows the delay from input to output ("round trip"). Under about 10 ms feels instant. On Windows the lab asks for exclusive use of the interface (lowest delay); other programs may go quiet while it runs.
- No guitar at hand? Drop a 48 kHz WAV file on the window and it plays in a loop.

## Use it
- **+ Add effect** adds a pedal; click a pedal to edit it, drag it to move it, click its light to switch it on or off.
- **Knobs:** type a value in the box and press Enter; right-click a slider to reset it.
- **SYNC** (on time and speed knobs): the knob picks a note value (1/4, dotted 1/8, …) and follows the tempo.
- **LFO** (on every knob): the knob moves by itself between two values, at a rate in Hz or in time with the tempo. Try it on the wah's Pedal.
- **Tempo** (top right of the chain): drag, double-click to type, or tap it with **T**. Each preset keeps its own tempo.
- **Presets:** type a name and **Save**; **Load** brings one back. Add presets to the **preset loop** (top right): keys **1–9** load them, **Space** switches between the last two. Switching never cuts the sound, and delay and reverb tails ring on.
- **Looper** (bottom right): **L** records, plays and overdubs; **K** stops and starts. It keeps playing when you change presets, so you can play a backing part and solo over it.
- **Tuner** (top): always on. **A4 440 Hz** changes the reference pitch.
- **Neural Amp** (Add effect → Amp): plays a Neural Amp Modeler capture of a real amp. Drop a `.nam` file on the window (free captures are shared on sites such as ToneHunt). The lab keeps the last one.
- **Volume Leveler** (Add effect → Utility) at the end of the chain makes every preset equally loud.

## Report a bug
1. Leave everything as it is when the problem happens.
2. Click **Report a bug** (bottom right), write what happened, what you expected, and what you did just before.
3. Click **Save report**. The report goes to **Documents → Spidola reports** as one small text file (**Open the folder** shows it).
4. Send that file to the developer.

The report holds the lab's version, your chain and settings, your presets, the audio setup and the last messages. It holds no recordings and no personal files; your home folder's name is replaced by `~`.

## Where things are kept
Presets, the preset loop, the tuner setting and the last session: `%APPDATA%\Spidola` (Windows), `~/Library/Application Support/Spidola` (macOS), `~/.config/spidola` (Linux).
