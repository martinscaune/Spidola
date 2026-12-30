# Spīdola Lab: quick start (pre-alpha)

Spīdola Lab is the test bench of Spīdola, an open-source multi-effect guitar pedal that is still being built. It runs the pedal's effects on your computer, live through your audio interface. The same screen also comes as a **plugin** for a recording program (see "In a DAW").

This is a **pre-alpha**: things will break. Please try it, play with it, and **report everything that is odd, broken or hard to use** (see "Report a bug").

The version is shown at the bottom right, e.g. `SL-W1.2.0`: SL is Spīdola Lab, the letter is the system (W Windows, M macOS, L Linux), then major version, features, fixes.

## Start it
- **Windows:** unzip `spidola-lab-windows.zip`, open the folder, run `spidola-lab.exe`. Windows may warn that the app is unknown: click **More info → Run anyway**.
- **macOS:** double-click `spidola-lab-macos.tar.gz` to unpack it, then in Terminal: `xattr -dr com.apple.quarantine spidola-lab` (inside the folder) and `./spidola-lab`. Allow microphone access when asked; that is how macOS names audio input.
- **Linux:** unpack with `tar -xzf spidola-lab-linux.tar.gz`. The lab uses PipeWire's JACK support. Fedora has it; on Ubuntu, Debian or Mint install it once with `sudo apt install pipewire-jack`. The audio interface itself needs no driver. Start the lab with `./spidola-lab` from a normal terminal, not from one inside a Flatpak or Snap app (such as an editor). If sound stops everywhere, run `systemctl --user restart wireplumber pipewire pipewire-pulse`.
- Keep the `fonts` folder next to the program.
- **New versions** are on the [Releases page](https://github.com/martinscaune/Spidola/releases). When one is out, the footer shows **Version X.Y.Z is out**; click it to open the download page. The lab asks GitHub at most once a day, when it starts; untick it in **Settings → General** to stop that. Your presets stay when you replace the program: they live in the settings folder (see the end of this guide).

## Sound
- Plug the guitar into your audio interface (a USB interface such as a Focusrite works best; a laptop's own input is noisy and slow).
- The lab only works with an audio interface: the computer's own sound chip is not offered. If you plug it in while the lab is open, it is found within a few seconds; **Settings → Audio → Look for interfaces again** forces a new look.
- **macOS, two devices** (for example one for input, another for output): make an **aggregate device** in **Audio MIDI Setup** (+ → Create Aggregate Device, tick both, set the interface as clock source and **Drift Correction** on the other). The lab sees it as one interface. It adds a few milliseconds of safety buffer, so one interface for both is still best.
- Pick the input in the **Input** menu at the top left. On a Focusrite Solo the guitar jack is **input 2**. The outputs are at the bottom of the same menu; on Windows and macOS your computer's own headphone jack is there too (a little more delay than the interface).
- The sound is **stereo**: chorus, delays, reverbs and the Rotary Speaker spread left and right. Put them at the end of the chain.
- Set the interface to **48 kHz** if its software lets you.
- The top line shows the delay from input to output ("round trip"). Under about 10 ms feels instant.
- **Windows:** the lab uses your interface's **ASIO** driver (Focusrite's comes with Focusrite Control). Set the buffer to **64 or 128 samples** in the interface's own control panel, then start the lab again. Close other music programs first: an ASIO driver often serves only one program at a time. If the top line says **WASAPI** instead of ASIO, the driver did not start (the reason is shown); it still works, but with more delay.
- No guitar at hand? Drop a 48 kHz WAV file on the window and it plays in a loop.

## Use it
- The first start opens with the maker's chain, presets and preset loop; change them as you like, they are yours.
- **+ Add effect** adds a pedal; click a pedal to edit it, drag it into the gap where you want it, click its light to switch it on or off.
- **Knobs:** type a value in the box and press Enter; right-click a slider to reset it.
- **SYNC** (on time and speed knobs): the knob picks a note value (1/4, dotted 1/8, …) and follows the tempo.
- **LFO** (on every knob): the knob moves by itself between two values, at a rate in Hz or in time with the tempo. Try it on the wah's Pedal.
- **Tempo** (top right of the chain): drag, double-click to type, or tap it with **T**. Each preset keeps its own tempo.
- **Presets:** type a name and **Save**; **Load** brings one back. Add presets to the **preset loop** (top right): keys **1–9** load them, **Space** switches between the last two; drag one onto another to reorder. Switching never cuts the sound, and delay and reverb tails ring on.
- **Looper** (bottom right): **L** records, plays and overdubs; **K** stops and starts. It keeps playing when you change presets, so you can play a backing part and solo over it. With **Count-in** set, the first recording waits for one or two bars of clicks, so you have time to get your hands on the guitar. **Click** (key **C**) is a metronome at the preset's tempo; it is never recorded.
- **Mute** (beside Volume, key **M**): silence while you talk; the tuner still works.
- **Share a preset:** send the preset's `.txt` file (Load → Open the presets folder). The other person uses **Load → Import a preset file...** or drops it on the window, and it sounds the same.
- **Tuner** (top): always on. **A4 440 Hz** changes the reference pitch.
- **Amp** (bottom, beside the looper), three tabs. The amp tab you pick is the one that plays; it stays when you switch presets.
  - **Neural:** a Neural Amp Modeler capture of a real amp. Press **Load model...** and pick a `.nam` file (unzip it first if it came in a zip), or drop one on the window. Free captures are shared on sites such as TONE3000.
  - **Modelled:** a built-in amp fitted to a clean capture: a similar tone at about a twentieth of the computer's effort.
  - **Cabinet:** a speaker cabinet after either amp. **Load IR...** takes a cabinet impulse response (a 48 kHz WAV). Most full-rig captures already include the cabinet, so leave it off with those.
- **Settings** (key **,** — on a Mac also Cmd+, — or the **Settings** button at the bottom): audio input and output, MIDI, the list of every key, and the update check.
- **MIDI** (Settings → MIDI): pick the port of your controller, drum machine or DAW. Program changes 1, 2, 3... load the preset loop's entries; the MIDI clock sets the tempo (delays, LFOs, click); **Learn**, then move a knob in the lab, then a knob on the controller, and that controller knob moves it from then on.
- **Volume Leveler** (Add effect → Utility) at the end of the chain makes every preset equally loud.

## In a DAW (the plugin)
The `plugin` folder holds the same screen and chain as a plugin, for recording guitar in a DAW (Reaper is a good choice; its trial works fully). Use **either** the lab **or** the DAW at one time: both want the audio interface.

1. **Install it.** Copy the `spidola.vst3` folder from `plugin` to:
   - Windows: `C:\Program Files\Common Files\VST3\`
   - Linux: `~/.vst3/` (make the folder if it is missing). Use the DAW's own download, not a Flatpak: a Flatpak DAW cannot load the plugin.
   - macOS: `~/Library/Audio/Plug-Ins/VST3/`, and for Logic or Ableton also `spidola.component` to `~/Library/Audio/Plug-Ins/Components/`. The plugin is not signed, so first run `xattr -dr com.apple.quarantine spidola.vst3 spidola.component` in Terminal inside `plugin`. In Ableton, check that **Settings → Plug-Ins** has **Use Audio Units** and **Use VST3 Plug-In System Folders** on, then press **Rescan**. The macOS plugin is new and not yet tried on a Mac: reports are very welcome.
2. **Audio settings in the DAW** (Reaper: **Options → Preferences → Audio → Device**):
   - Windows: choose **ASIO** and your interface's ASIO driver (Focusrite's comes with Focusrite Control; for others try FlexASIO or ASIO4ALL). Set the buffer to **64 or 128 samples**. Other drivers or bigger buffers give a big delay.
   - macOS: choose your interface under **Core Audio** and a buffer of **64 or 128 samples**.
   - Linux: choose **JACK**, and start Reaper with short cycles: `PIPEWIRE_QUANTUM=64/48000 reaper` (use 128 if it crackles). Without it the delay is about 50 ms.
   - Set the project to **48 kHz** (Reaper: **File → Project settings**). At another rate the plugin shows a red warning and the effects sound wrong.
3. **Add it to a track:** click the track's **FX** button and search for **Spidola**.
4. **Hear yourself:** arm the track (round red button), switch monitoring on (the speaker icon beside it), and set the track's input to the guitar's input (Focusrite Solo: **Input 2**, mono).
5. **What is different from the lab:**
   - The chain is saved in the DAW project. Presets and the preset loop are shared with the lab.
   - No amp and no looper: for an amp, put the free Neural Amp Modeler plugin after Spidola; the DAW records and loops.
   - Keys 1–9, Space and T work when the plugin's window has the focus.
   - **Report a bug** saves to the `reports` folder inside the Spidola settings folder (see the end).

## Report a bug
1. Leave everything as it is when the problem happens.
2. Click **Report a bug** (bottom right), write what happened, what you expected, and what you did just before.
3. Send it, one of two ways:
   - **Send through GitHub** (needs a free account; everyone can read the report): your browser opens a new report. Click into its text, paste (Ctrl+V, on a Mac Cmd+V) and press **Create**.
   - **Save as a file:** send that file to the developer.
4. Both ways also save the report in **Documents → Spidola reports** as one small text file (**Open the folder** shows it). From the plugin it goes to the `reports` folder in the settings folder below.

The report holds the lab's version, your chain and settings, your presets, the last messages, and what the lab runs on: the system, processor, memory, displays, sound cards and audio devices. It holds no recordings and no personal files; your home folder's name is replaced by `~`. Nothing is sent until you send it.

## Where things are kept
Presets, the preset loop, the tuner setting and the last session: `%APPDATA%\Spidola` (Windows), `~/Library/Application Support/Spidola` (macOS), `~/.config/spidola` (Linux).
