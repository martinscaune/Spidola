# Release notes

What is new in each release of the Spīdola Lab and plugin, newest first. Each section becomes the description of its GitHub Release. The day-by-day details are in the [changelog](changelog.md).

## 1.4.1

Themes, easier bug reports, and two fixes for problems a user reported on Linux. The effects, the amps and the sound are the same as in 1.3.0.

If you have 1.4.0, please update: by mistake that download was the same program as 1.3.0, so everything below is new to you.

### New
- **Themes:** change the whole look of the lab and the plugin in **Settings → General → Theme**. Three are built in:
  - **Spidola:** the dark look you know, still the default;
  - **Neon:** old Japanese neon signs over a wet street at night, with a slowly breathing glow;
  - **Marble:** a light theme, a city carved in white marble with green vines.
- **Make your own theme** with a text editor, no programming needed. Press **Open the themes folder** in **Settings → General**, copy a theme and change its colours, corners, glow, fonts and pictures. The [themes guide](themes.md) lists every setting.
- **Share a theme** by zipping its folder. A mistake in a theme does no harm: that setting falls back to the built-in look, and Settings shows what is wrong.
- **Send a bug report through GitHub:** describe the problem in **Report a bug** and press **Send through GitHub**. Your browser opens a new report with the title filled in; paste the rest (it is already copied) and press Create. This needs a free GitHub account, and everyone can read the report. Without an account, **Save as a file** works as before.
- **Bug reports say more about the computer,** so a problem can be found without asking you ten questions: the exact system (e.g. Linux Mint and its version), processor and memory, displays and scaling, the sound cards and sound system, each audio device the lab found, what happened when it tried to open them, and the theme. Your home folder's name is left out, and nothing is sent until you send it yourself.

### Fixed
- **Overlapping and cut-off panels** in small windows and with high display scaling, e.g. a 2560 x 1600 laptop at 200 %. The lab and the plugin now shrink to fit their window. If the text gets too small, make the window larger.
- **No sound on Ubuntu, Debian or Linux Mint ("cannot connect to JACK or PipeWire (status 17)"):** the lab now finds PipeWire's JACK library by itself; `pw-jack` is no longer needed. You need the package once: `sudo apt install pipewire-jack`. A USB interface such as a Focusrite Scarlett needs no extra driver on Linux.
- **Audio problems are explained:** the message says what to install or check. Point at it, or open **Settings → Audio**, to read all of it.

### The pedal
Not part of this download, but this is where the hardware stands:
- The circuit board is drawn and routed, and sized for a Hammond 1590XX enclosure. No board has been made yet.
- The first firmware for the pedal's own processor compiles. It has not run on real hardware yet.

### Known issues
- The sound fix was tested on Fedora with the kind of JACK library Ubuntu uses, not yet on Ubuntu or Mint. If it still fails there, please send a bug report.
- Themes have been tried in the lab on Linux only, not yet on Windows, on a Mac or in the plugin inside a DAW.
- A damaged font file in a theme can close the program, and in the plugin the DAW with it. Use fonts from a source you trust.
- The macOS lab and plugin have not yet been tried on a Mac. Bug reports are very welcome.
- MIDI has not yet been tried with a real controller or drum machine.
- Impulse responses must be 48 kHz WAV files; longer ones are cut to 43 ms.
- Windows SmartScreen and macOS warn about an unsigned app; the [quick start](lab-quickstart.md#start-it) shows how to open it anyway.

## 1.4.0

**Please use 1.4.1 instead.** By mistake this download was built from an older state: apart from the version number it is the same program as 1.3.0. The themes announced for it are in 1.4.1.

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
