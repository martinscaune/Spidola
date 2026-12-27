# Release notes

What is new in each release of the Spīdola Lab and plugin, newest first. Each section becomes the description of its GitHub Release. The day-by-day details are in the [changelog](changelog.md).

## 1.4.0

### New
- **Themes:** change the whole look in **Settings → General → Theme**. Built in: **Spidola**, the look you know; **Neon**, old Japanese neon signs at night; and **Marble**, a city carved in white marble with green vines.
- **Make your own theme** with a text editor: copy a theme's folder, change colours, shapes, fonts and pictures, and share it as a zip. The [guide](themes.md) lists every setting.

### Known issues
- A damaged font file in a theme can close the program.

## 1.3.0

### New
- **Amp section with three tabs.** The tab you pick is the amp that plays.
  - **Neural:** a Neural Amp Modeler capture (`.nam`), as before.
  - **Modelled:** a built-in clean amp fitted to a capture of a boutique "Steel String" amp. It sounds close to the capture and takes about a twentieth of the computer's effort, so it is the one to use on a slower laptop or when the audio crackles.
  - **Cabinet:** a speaker cabinet after either amp, built in or loaded from an impulse response (**Load IR...**, a 48 kHz WAV). Most full-rig captures already include a cabinet; leave it off with those.
- **Bit Crusher** (Add effect → Distortion): fewer bits and a lower sample rate, for lo-fi grit.
- **MIDI** (Settings → MIDI), for controllers, drum machines and DAWs:
  - program change 1, 2, 3... loads preset loop entries 1, 2, 3...;
  - **Learn:** move a knob in the lab, then a knob on your controller, and the controller moves it from then on;
  - the MIDI clock sets the tempo of delays, LFOs and the click.
- **Settings window:** press **,** (on a Mac also **Cmd+,**) or click **Settings** at the bottom. It has the audio input and output, MIDI, a list of every key and mouse shortcut, and the update check.
- **An interface plugged in later is found:** without audio the lab looks again every few seconds, and **Settings → Audio → Look for interfaces again** does it at once.
- **macOS:** the plugin is now included for Mac too, as VST3, CLAP and AU (for Logic and Ableton). The lab asks Core Audio for shorter buffers (64 samples), for less delay.

### Changed
- The **Updates** box moved from the bottom bar to **Settings → General**.

### Known issues
- The macOS lab and plugin have not yet been tried on a Mac. Reports are very welcome (the **Report a bug** button writes a file to attach).
- MIDI has not yet been tried with a real controller or drum machine.
- Impulse responses must be 48 kHz WAV files; longer ones are cut to 43 ms.
- Windows SmartScreen and macOS warn about an unsigned app; the [quick start](lab-quickstart.md#start-it) shows how to open it anyway.
