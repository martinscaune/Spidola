# Issues

Known problems, open ones first, then fixed ones. Errors found in datasheets, vendor libraries and older files are logged here, not silently fixed. To report a new one, open a GitHub issue; the lab's **Report a bug** button writes a file with your settings to attach.

## Open

### Lab and plugin
- **macOS:** the plugin (VST3, CLAP, AU) is built by CI only and not yet tried on a Mac; nor is the lab with live audio.
- **Unsigned downloads:** Windows SmartScreen warns about an unknown app (**More info → Run anyway**); macOS blocks it until its quarantine flag is removed ([quick start](lab-quickstart.md#start-it)).
- **MIDI** is tested with simulated messages only (`core_test`), not yet with a real controller or drum machine.
- **Interface re-check** and **Look for interfaces again** are not yet tried with a real interface plugged in while the lab runs.
- **Cabinet impulse responses** must be 48 kHz WAV files; others are refused with a message (no resampling yet). Longer ones are cut to 2048 taps (43 ms).
- **Not yet tried with live audio:** the stereo output, the output menu, and the Windows lab switching from ASIO to a built-in output. All are built and tested without sound only.
- **Themes:** a damaged font file in a theme can close the program (2 of 60 deliberately damaged fonts did), because ImGui's font reader does not check inside the tables. The choice is saved only after a second on screen, so the next start is safe. In the plugin it would close the DAW too.
- **Linux, Flatpak DAWs** (e.g. Reaper from Flathub) skip the plugin without a message: their C library (glibc 2.42 in the 25.08 runtime) is older than the one the plugin is built for (2.43). Use the DAW's own download.
- **Linux, laptop sound chips:** PipeWire with Intel SOF laptop audio (`hw:sofsoundwire`, Fedora, 2026-12-04) at the lab's 64-frame cycles falls into an endless "snd_pcm_avail after recover: Broken pipe" loop and stays there after the lab quits; new audio clients then wait forever. Only restarting PipeWire clears it. The lab therefore offers audio interfaces only; a USB interface (Focusrite) at 64 frames is fine.

### Datasheets
- **LMR51430 (SLUSEF4A):** page 1 and Figure 6-1 name the package DBV (SOT-23, 1.45 mm high), but every orderable part and the package drawing are DDC (SOT-23-THIN, 1.1 mm max). Use the DDC drawing (pages 30–32) for the footprint.
- **FC68148 (Cliff drawing, issue 10):** the small schematic seems to show pin 2 = switch and pin 3 = sleeve, the reverse of KiCad's `Barrel_Jack_Switch` symbol; the drawing does not say it in words. To be checked on a sample ([hardware-library.md](hardware-library.md)).
- **TAC5242 (SLASF27A p. 59):** the land-pattern dimension "2X (3.8)" is the span between pad centres, not the outer pad edge (measured on the drawing; read the other way, the corner pads of neighbouring rows overlap).

### Our files
- **KiCad library, `Diode:SMAJ20A`** (via `SM6T6V8A`): a unidirectional TVS whose pins are named A1 and A2 as if it were bidirectional. The graphic and the numbering are right (pin 1 = cathode = pad 1 of `D_SMA`); only the names mislead. Used on the Power page with the value SMAJ18A.
- **KiCad library, `Diode:BAV99`:** pin 1 is named "K" and pin 2 "A", but pin 1 is the anode of the lower diode and pin 2 the cathode of the upper one (Nexperia BAV99 datasheet, pinning). The graphic and the numbering are right; only the names mislead. Wired by number: 1 → GND, 2 → rail, 3 → signal.
- **KiCad library, `USB_C_Receptacle_GCT_USB4105-xx-A_16P_TopMnt_Horizontal`:** the GND pads A1/B12 and A12/B1 sit 0.19 mm from the footprint's own locating holes, below KiCad's default 0.25 mm hole clearance, so DRC reports 4 errors. JLCPCB asks for 0.2 mm from a non-plated hole to copper (capabilities page, 2026-12-22), so the footprint is 6 µm short. Ask JLC or widen the locating holes' clearance before ordering; otherwise exclude the 4 errors.
- **KiCad library, `MCU_ST_STM32H7:STM32H743ZITx`:** both VCAP pins are "power output", so joining them as the datasheet asks (Table 15) gives an ERC pin-to-pin error. The connection is right; exclude the error in KiCad.

### Board, from the schematic review of 2026-12-27
Open points that need a part choice, a measurement or a layout decision:
- **L1:** the saturation current is not confirmed.
- **U8–U12, OPA1678IDR (SOIC-8, C192421):** 0 in stock at JLCPCB on 2026-12-27; five boards need 25. The same chip in VSSOP-8 (OPA1678IDGKR, C2863133, $1.57) has 4,414, but needs another footprint. The owner keeps the SOIC-8 part (2026-12-27): check the stock again before the order, or buy it elsewhere. The OPA1642 does not replace it: its inputs reach only (V+) − 3.5 V (datasheet), so with the 3.75 V reference the buffers would clip at about +4 dBu, below the codec's +8.2 dBu.
- **U6, IS42S16320F-7TL (64 MB SDRAM, C1348750):** 0 in stock at JLCPCB on 2026-12-27; five boards need 5. The faster -6TL (C17672183) has 0 too. The 32 MB fallback W9825G6KH-6I (C97572, same footprint) has 2,067, but does not hold the spare chain for the gap-free preset switch.
- **U13, TAC5242IRGER (codec, C47122155):** 1 in stock at JLCPCB on 2026-12-27; five boards need 5. No other variant is listed with stock.
- **J3, 1271WVS-2X5P (C56446092):** its listing has no drawing. Compare the pads (2.4 × 0.74 mm at ±1.95 mm) with the maker's drawing before the order.
- **R1 is not pulse-rated** (no pulse-rated 10 Ω in 2010 found at JLCPCB). Its datasheet allows about 4.7 W for 5 s and gives no pulse curve. Plug-in on 9 V is 8.1 W peak, 8.9 mJ, about 2 ms: expected to be fine. A wrong 18 V adapter gives 32 W peak: not proven.
- **Codec input overload:** the input protection may start to conduct near +11 dBu (not confirmed; measure on the first board or ask TI).
- **SDRAM read margin:** about 1.1 ns of the 10 ns clock at 100 MHz (chip 5.4 ns, processor setup 3 ns, tracks about 0.5 ns; estimate). If the start-up test fails on a board (2 blinks), slow the SDRAM to 67 MHz: `MEM_R = 3` in `clocks.cpp`, which also slows the QSPI flash to 33 MHz, and set 67 instead of 100 in `REFRESH` in `memory.cpp`.
- **Expression pedals** wired tip = wiper (e.g. Yamaha FC7) do not work; to be stated in the manual.

## Fixed

### Lab and plugin
- **2026-12-30:** the public release 1.4.0 has no themes, although its notes describe them: the tag `fw-v1.4.0` pointed to an older commit (781eb6c). 1.4.1 has them.
- **2026-12-30:** in a window smaller than 1500 x 860 (times the display scale) the panels overlapped and ran past the edge (user report, 2560 x 1484 at scale 2). The interface now shrinks to fit.
- **2026-12-30:** "cannot connect to JACK or PipeWire (status 17)" (user report). Reproduced with JACK2's `libjack.so.0`, which Ubuntu and Debian load by default and which finds no server under PipeWire. The lab now tries PipeWire's own library next, and names the package if it is missing. Not yet tried on Ubuntu itself.

### Our files
- **2026-12-27:** the preset store formatted the flash on any mount error, so one bus error at start would have erased all presets. A bus error now only fails the mount.
- **2026-12-27:** `pinmap.csv` named the net of pin 32 (VREF+) `3V3_A_MCU`; on the board it is `VREFP_MCU`, joined to that supply through the 0 Ω star link.
- **2026-12-27:** the support frame had deep, sharp grooves where its arms met the round bosses, and nothing placed it in the box. It is now a ring that fills the box from wall to wall, with conical boss feet.
- **2026-12-27:** the board did not fit the real 1590XX. Hammond's drawing shows a screw post in every corner over the full height; both back corners of the board, the RETURN jack, hole H3 and a corner of the display ran into them. The earlier walls and the 3 mm lid (really 2.25 mm) were estimated from the 1590J. Parts moved and the corners notched ([hardware.md](hardware.md) §3.7).
- **2026-12-27:** nothing connected the box to GND. The IN and OUT jacks (REAN NYS229) now do, through their metal bushings.
- **2026-12-27:** the IN jack sat right under the VALUE encoder's pins. It moved to y 52, between the encoder and button pins.
- **2026-12-27:** ribbon header J11 without a key and the sideways offset of J10 and J11: gone, the board is one piece without a ribbon.
- **2026-12-27:** the LCSC number of the display connector in `parts-list.xlsx` (C424678) was the FH28-50S, not the FH28D-50S-0.5SH(05). Now C3195311.
- **2026-12-27:** `hardware.md` gave +11.2 dBu as the op-amps' output limit, which assumed a 4.5 V reference. With 3.75 V it is +8.6 dBu guaranteed and +10.7 dBu ideal, still above the codec's +8.2 dBu.
- **2026-12-27:** the pin map gave PA9 the function `USB_OTG_FS_VBUS`. The 47k / 100k divider is meant for a plain input (AN4879 §2.6.1); row corrected.
- **2026-12-27:** KiCad could not open the board of commit `9485d01` ("3 is not a valid layer count"). The placement script had listed the copper layers as F, B, In1, In2; KiCad reads that order but drops In2 when it saves. Repaired by adding the In2.Cu line in the right order (F, In1, In2, B). DRC then gives the same result as before the save: 0 parity errors, only the 4 known USB-C hole clearances. Two test saves with `kicad-cli pcb upgrade` kept all four layers.
- **2026-12-22:** the roadmap gave the Neutrik jack axis as 9.1 mm above the board ("Neutrik drawing"); Neutrik's STEP model puts it at 8.14 mm (9.1 is half the body width). Corrected in the roadmap; the I/O board and the 3D model use 8.14 mm.
- **2026-12-22:** the placement script turned the Neutrik jack anchor the wrong way for bottom-side parts, so the first I/O-board placement put the back jacks 16 mm off their axes, and the concept art's back-jack positions taken from it were wrong. Fixed in the placement and the concept art; caught by a pad-extent check before DRC.
- **2026-12-22:** the Power page used the AO3401A symbol where the parts list has AO3407A. The value is now AO3407A; the symbol stays, as both have G = 1, S = 2, D = 3 (AO3407A datasheet p. 1, SOT-23 top view).

### Lab and plugin
- **2026-12-03:** Space switched presets 1 → 2 → 1 and then stayed on 1: the loader overwrote the "previous preset" name while loading. It now keeps a copy.
- **2026-12-04:** the lab froze after switching to the laptop's own input and then would not open: the sound chip stalled PipeWire and the lab waited forever. Every call that waits for PipeWire now gives up after 3 s, and the window says how to restart it.
- **2026-12-04:** the Windows lab sounded slower than shown: WASAPI adds buffering the lab cannot see. It now uses the interface's ASIO driver first.
- **2026-12-04:** the plugin in a DAW on Linux had about 21 ms of extra delay: PipeWire's default 1024-frame cycle. Start the DAW with `PIPEWIRE_QUANTUM=64/48000` (see the README's build notes).
- **2026-12-04:** on Windows the factory preset loop named presets that did not exist: Git checked the files out with CRLF line endings. They are now always LF, and the lab also reads a loop file edited in Notepad.
- **2026-12-06:** dropping a `.nam` file on the Windows lab did nothing (likely dragged straight out of a zip). The amp now has a **Load model...** button.
- **2026-12-15:** an interface plugged in while the lab was open never appeared; the lab now looks again every 3 s while it has no audio.
- **2026-12-06:** the Ubuntu build of the plugin failed (an ignored `system()` result is an error there), and on macOS the plugin's "Open the presets folder" called `xdg-open`, which macOS does not have.

### Lessons from the earlier course project
Problems in the 2024–2025 course project's files (`old/`, not published). The new design avoids each one.
- **BOM:** the ADC was an ADS127L01, a single-channel precision measurement ADC (about €13 each). The FX loop needs 2 inputs, so this meant 2 ADCs plus a separate DAC (TAD5112). One 2-in / 2-out audio codec (TAC5242) does the job for less.
- **BOM:** an STM32H743 paired with a Teensy 4.1 just for the UI: two powerful MCUs. v1 drives the screen from the one MCU.
- **Effect prototype (`live_testing/main.c`):** the effect order was hard-coded in the audio callback. The chain engine makes the order data instead.
- **Effect prototype:** the settings were a `volatile` struct read by the callback. `volatile` does not make multi-field updates safe: the callback could see half-updated settings. Parameters now reach the audio thread through atomics.
- **Effect prototype:** if PortAudio delivered more than 256 frames, the callback processed only 256 and left the rest of the output buffer unwritten (clicks or garbage). The lab now cuts any buffer into 32-sample blocks.
