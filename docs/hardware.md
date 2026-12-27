# Hardware architecture and chip selection

- **Owner decisions (2026-11-28):**
  - One PCB, chip-down. No DSP module.
  - No radio in v1: USB-C only.
  - The Daisy Seed is a reference design only.
- **Parts list for the schematic:** [hardware/parts-list.xlsx](../hardware/parts-list.xlsx), with a Power sheet and a Signal sheet. It gives the part number, maker, package, quantity, approximate price and LCSC number for each part.
- Items marked **(Qn)** wait for the owner ([open-questions.md](open-questions.md)).

## 1. Block diagram
```
 9V DC ─► fuse, reverse-polarity FET, TVS ─┬► buck 3.3V, 1.1 MHz ─► MCU, SDRAM, flash, display logic, relay
                                           ├► LED driver, 500 kHz ─► display backlight
                                           ├► 5V pre-reg ─► low-noise LDO 3.3V ─► codec analogue
                                           └► RC filter ─► op-amps, 9V

 IN ─► 1MΩ buffer ─► codec ADC1 ┐                 ┌ codec DAC1 ─► out stage ─┬► OUT
 RETURN ─► buffer ─► codec ADC2 ┘ SAI ◄─► MCU     ┤                          │ (bypass relay: IN → OUT when off)
                                                  └ codec DAC2 ─► send stage ─► SEND

 MCU ◄─► SDRAM (FMC) · QSPI flash · USB-C · SWD · display (SPI + DMA)
     ◄─► encoders, buttons, footswitches, LEDs (GPIO) · expression pedal (ADC) · backlight dimming (DAC)
```

## 2. Reference: what is on a Daisy Seed
Read from the published "reduced" schematics (Seed rev 7, Seed2 DFM) and from libDaisy's source. The reduced schematics hide the MCU, SDRAM and codec sheets.

| Block | Daisy Seed | Source |
|---|---|---|
| MCU | STM32H750IB (480 MHz Cortex-M7, 128 KB flash, ~1 MB RAM) | libDaisy Makefile |
| SDRAM | AS4C16M32MSA-6BIN, 64 MB, **32-bit** bus, CAS 3 | libDaisy `sdram.cpp` |
| Flash | IS25LP064A, 8 MB QSPI NOR (program + data) | DFM schematic |
| Codec | Seed rev 4: AK4556; rev 5: WM8731; rev 7 / DFM: PCM3060; **Seed3: TAC5242** | libDaisy `daisy_seed.h` |
| Clock | 16 MHz crystal (ABM8-16MHZ); SAI clocks from the MCU PLL | DFM schematic |
| 3.3 V digital | Buck: TPS6217x (rev 7), ST1S03 (DFM), 2.2–3.3 µH | schematics |
| 3.3 V analogue | From 3.3 V digital through 5.1 Ω + 22 µF (rev 7) or a ferrite bead (DFM) | schematics |
| 5 V analogue | LP2985 (rev 7), LD1117-5V (DFM); DFM needs VIN ≥ 6.5 V | schematics |
| Audio I/O | Input: 3.6 kΩ + 4.7 µF to the codec. Output: 4.7 µF + 47 kΩ to AGND + 100 Ω. **No buffers**, line level only. DFM: differential outputs | schematics |
| USB | Micro-USB (rev 7), USB-C (Seed3), ESD array on D+/D−, VBUS divider; the board is not powered from USB | schematics |
| Other | BOOT and RESET buttons, 2 × 5 1.27 mm SWD/JTAG header, SDMMC1 + SAI2 + USB HS on the pins | schematics |

What this means for us:
- The Seed is a **digital core plus a bare codec**. Everything a pedal needs (the 1 MΩ input, levels, the output driver, bypass, power from 9 V) is ours to design. That analogue part is where the quality is won or lost.

## 3. Chip selection

### 3.1 MCU and memory
**STM32H743ZIT6** (LQFP-144, 480 MHz, 2 MB flash, 1 MB RAM) + 16-bit SDRAM + 16 MB QSPI NOR flash. The owner accepted this on 2026-11-28.
- **Why:**
  - It is the same die as the Daisy's H750, so libDaisy drivers (MIT) port with little change.
  - The firmware fits in the internal flash, with no bootloader tricks.
  - No BGA anywhere: a 16-bit SDRAM in TSOP-II-54 next to an LQFP-144 is a proven pairing.
- **SDRAM:** 64 MB IS42S16320F-7TL for v1 (owner, 2026-12-04; replaces the 32 MB W9825G6KH-6I chosen on 2026-11-29). It holds the spare chain of the gap-free preset switch: 2 × 24 MB of slot memory + 5.5 MB looper + 1.5 MB amp = 55 MB.
  - Same TSOP-II-54 footprint and pinout as the W9825G6KH (JEDEC x16), so the 32 MB part stays a fallback if stock runs out. Both use A0–A12 for rows; the 64 MB part has 10 column bits instead of 9 (one FMC setting) and runs at 143 MHz, above the FMC's ~100–120 MHz SDRAM clock.
  - 64 MB holds about 5.8 min of mono float audio at 48 kHz.
  - LCSC stock of the 64 MB part is low (parts list S4): check before ordering.
  - A 16-bit bus at ~100 MHz gives ~200 MB/s. Audio needs a few MB/s, so a 32-bit bus buys nothing.
- **Pins:** 101 of the 114 I/O pins are assigned and 13 are spare; see §3.6.
- **Check:** the datasheet promises 480 MHz only for **silicon revision V** (DS12110 Rev 11, note 3 under the feature table); revision Y runs at 400 MHz. The errata (ES0392 Table 2) also lists newer revisions T, 4, 5 and 6, grouped with V, but the datasheet does not state their speed. Check the revision mark on the chips you buy.
- **Considered and not chosen:**
  - STM32H723 + PSRAM: fewer memory pins, but errata on memory-mapped PSRAM writes, and only 8 MB.
  - STM32H750: cheapest, but only 128 KB of flash.

### 3.2 Audio codec
**One TI TAC5242**, stereo (2 in / 2 out), the same codec as the Daisy Seed3. Channel 1 is the guitar in and the main out; channel 2 is the FX loop. **No stereo output in v1** (owner, 2026-11-28): the pedal goes straight into an amp; stereo can come in v2. Facts from datasheet SLASF27A:

| Item | Value | Datasheet |
|---|---|---|
| Dynamic range | ADC 119 dB, DAC 120 dB (differential) | p. 1 |
| Configuration | Pins only: MD0 picks controller/target and I2S/TDM; MD1/MD2 the word length and filter; MD4/MD5 the input/output type. No I2C driver | Tables 7-1 to 7-3, 7-10 |
| Clocking | Target mode: the MCU drives BCLK and FSYNC, and the codec's PLL runs from BCLK. **No MCLK needed** | §7.3.3 |
| Filter delay at 48 kHz, linear-phase | ADC 17 + DAC 17.3 = 34.3 samples = **0.71 ms** | Tables 7-16, 7-28 |
| Filter delay at 48 kHz, low-latency | ADC 6.6 + DAC 7.19 = 13.8 samples = **0.29 ms**. Target mode with MD2 = MD1 = high (3.3 V, 32-bit) | Tables 7-3, 7-21, 7-33 |
| Full scale | 2 V RMS differential, 1 V RMS single-ended (AVDD 3.3 V) | p. 1, §7.3.5 |
| ADC input impedance | **5 kΩ ±20 %** per pin: drive it from op-amps | §7.3.4 |
| Supply | AVDD 3.3 V: 26.7 mA (2 ADC + 2 DAC line-out, 48 kHz). IOVDD 3.3 V: 0.1 mA | p. 11 |

- **Latency estimate:** with 16-sample blocks, the round trip is 2 × 16 / 48 kHz = 0.67 ms of blocks + 0.29 ms of filters ≈ **0.96 ms**. The analogue filters and the SAI FIFOs add a little, so we measure it.
- **Alternatives considered:** AKM AK4619VN (4 in / 4 out in one chip, but needs I2C and has lower specs) and the PCM3060 (older, lower specs).

### 3.3 Analogue front end and outputs
**Signal levels (gain staging):** unity gain from the guitar to the output. The codec takes 2 V RMS differential (+8.2 dBu, 5.7 Vpp) at full scale. So each input is split into two legs of half the signal (+v/2 and −v/2), whose difference is the guitar signal itself. The codec then clips at +8.2 dBu, which meets the ≥ +8 dBu target (requirements §4). The output path mirrors this: the codec's differential output becomes single-ended at unity gain, up to +8.2 dBu.

**Mid-rail reference: 3.75 V, not 4.5 V.** The OPA1678's input common-mode range is (V−) + 0.5 V to (V+) − 2 V (datasheet, input voltage range). On 9 V that is 0.5–7.0 V.
- With a 4.5 V reference, the 1 MΩ input buffer could only rise 2.5 V before clipping: +7.2 dBu, below the codec's +8.2 dBu.
- A 3.75 V reference centres the range: ±3.25 V, or +9.4 dBu. So the codec stays the limit.
- The output stages swing around the same 3.75 V: +8.6 dBu with the datasheet's 0.8 V from the rail (p. 8), +10.7 dBu if they reached GND. That is only 0.4 dB above the codec.

| Block | Circuit and values |
|---|---|
| Input (×2: guitar IN, FX RETURN) | Jack tip → 10 MΩ to GND (stops pops on plug-in) → 100 nF C0G/film → node → 1.1 MΩ to VREF (input ≈ 1 MΩ, high-pass 1.4 Hz) → 1 kΩ → op-amp + input with 100 pF C0G to GND (RF filter) and BAV99 clamps to 9V_A/GND → **buffer** (follower) |
| Split into two legs | Buffer → **inverting stage, gain −0.5** (20 kΩ in, 10 kΩ ∥ 100 pF feedback, + input at VREF) → leg M (−v/2) → **inverting stage, gain −1** (10 kΩ / 10 kΩ ∥ 100 pF) → leg P (+v/2) |
| Into the codec | Each leg → 49.9 Ω → 10 µF (low voltage coefficient, e.g. electrolytic with + to the op-amp, as the datasheet asks in §8.2; avoid X7R here) → INxP / INxM. The codec input is 5 kΩ, so the high-pass is ≈ 3 Hz. IN1 = guitar, IN2 = return |
| Outputs (×2: main OUT, FX SEND) | OUTxP → 10 kΩ → + input, 10 kΩ ∥ 330 pF to VREF; OUTxM → 10 kΩ → − input, 10 kΩ ∥ 330 pF feedback: a **difference amplifier**, gain 1, with a 48 kHz low-pass against the DAC's ultrasonic noise. Use 0.1 % resistors for best common-mode rejection (1 % works). Then 10 µF (+ to the op-amp) → 100 Ω → jack, with 22 kΩ to GND on the jack side. The reference is VREF_OUT, not VREF. OUT1 = main out (through the relay), OUT2 = send |
| VREF | 9V_A → 100 kΩ / 71.5 kΩ divider (3.75 V at 9.0 V) + 4.7 µF → two op-amp followers: one → 47 Ω → VREF net with 10 µF + 100 nF (input stages), one → VREF_OUT straight to the output stages, so their signal current does not modulate VREF |
| Op-amp rail (9V_A) | VIN_PROT → ferrite → 10 Ω → 220 µF + 100 nF; 100 nF at every op-amp. **9 V is final** (owner, 2026-11-28) |
| Op-amp count | 3 per input × 2 + 1 per output × 2 + 2 followers (VREF, VREF_OUT) = 10 sections = **5 × OPA1678**, none spare. The OPA1642 (JFET input) is a pin-compatible upgrade for the two buffers; it has its own common-mode limit to check |
| Bypass relay | Omron G6K-2F-Y DC3, DPDT, coil 33 mA at 3 V, 91 Ω, so ≈ 36 mA from 3V3_D; pulls in at ≤ 80 % of 3 V (datasheet). Pole 1: COM = IN jack; NC = bypass wire; NO = input stage. Pole 2: COM = OUT jack; NC = bypass wire; NO = output stage. **Not powered = bypass**: the guitar passes when the pedal is off or crashed. Driver: BSS138 (fully on at 3.3 V), 100 Ω from RELAY_EN, 100 kΩ gate pull-down (off at reset), 1N4148W across the coil. Mute the output in firmware while it switches |

**Op-amp rail: why 9 V and not 18 V**
- **What 18 V buys:** the op-amps swing about 17 Vpp instead of about 7.5 Vpp. That is about 7 dB more headroom: +17.8 dBu instead of +10.7 dBu before they clip.
- **Why it matters in an analogue overdrive:** there the op-amp circuit *is* the effect. More headroom means a louder, more open sound before the circuit clips.
- **Why it does not help here:**
  - The codec clips first. Its full scale is 2 V RMS = +8.2 dBu, fixed by its 3.3 V supply.
  - On 9 V, the op-amp outputs swing to at least +8.6 dBu (+10.7 dBu ideal), and their inputs accept +9.4 dBu with the 3.75 V reference. Both are above the codec's +8.2 dBu.
  - The distortion is made in software, so the analogue stages only need to stay clean up to the codec's limit.
- **When 18 V would help:** only together with a pad (an attenuator) in front of the codec, for very hot sources such as line-level gear in the FX loop. Each 6 dB of pad also costs 6 dB of noise floor, out of the codec's 119 dB.
- **What it costs:** a charge pump. That is an extra chip, more current, and a switching noise source next to the audio; it must run well above 20 kHz.
- **Decision: 9 V** (owner, 2026-11-28).

### 3.4 Power (9 V in)
- **Input:**
  - The pedal standard: a 5.5 × 2.1 mm barrel, centre-negative (Boss style), 9 V. It is the plug on Boss, Voodoo Lab and Truetone supplies, so any pedal power supply fits. Jack: Cliff FC68148 (DC10A), with a 2.1 mm pin.
  - Reverse polarity: a P-MOSFET, which drops less than a Schottky diode.
  - Overvoltage: an 18 V TVS (SMAJ18A) and a resettable fuse (hold 0.75 A, 0.56 A at 60 °C). The clamp stays below the 30 V maximum of the L78L05.
  - Gate clamp: a 12 V Zener from gate to source and 100 kΩ to GND keep the P-FET's V_GS within ±20 V while the TVS clamps at up to 29.2 V.
- **Rail names** in the schematic: VIN_PROT (after the protection, Power page only), 3V3_D, 3V3_A_CODEC, 9V_A, VIN_BL (backlight driver input) and GND.
- **3.3 V digital:** a TI LMR51430YFDDCR buck (4.5–36 V in, 1.1 MHz).
  - It runs in **forced PWM**: a fixed frequency at every load.
  - The power-saving mode of other variants skips pulses at light load, which puts ripple into the audio band.
- **Backlight:** a second LMR51430, used as a 160 mA constant-current source at 500 kHz.
  - The different switching frequency keeps the two converters from beating against each other. Two free-running converters at nearly the same frequency produce a tone at their difference frequency, which can land in the audio band.
  - Here the difference is about 600 kHz.
- **Analogue:**
  - A 5 V pre-regulator (L78L05), then a low-noise LDO (TPS7A2033) for the codec's 3.3 V analogue supply.
  - The op-amps run from the filtered 9 V input.
  - Each rail gets its own filtering, and the layout needs an analogue ground plan.
- **Power budget at 9 V:**

| Load | Rail | Current | Source |
|---|---|---|---|
| MCU at 480 MHz | 3.3 V digital | 150–250 mA, max. 439 mA | estimate; maximum: DS12110 Table 119, all peripherals on, 85 °C |
| SDRAM | 3.3 V digital | 50–80 mA, max. 150 mA | estimate; maximum: IS42S16320F datasheet p. 16 (I_DD4, -7) |
| Display logic | 3.3 V digital | 13 mA typ | display spec |
| Relay coil | 3.3 V digital | ~36 mA | G6K datasheet: 33 mA at 3 V, 91 Ω |
| Backlight | LED driver | 160 mA at 3.2 V, full brightness | display spec |
| Codec | 3.3 V analogue (linear from 9 V) | 26.7 mA | TAC5242 datasheet |
| L78L05 itself | 9 V | ~6 mA | datasheet |
| Op-amps | 9 V | 20 mA typ, 25 mA max. | OPA1678 datasheet: 2 / 2.5 mA × 10 sections |

- **Total:**
  - **Typical:** backlight at half, MCU and SDRAM at the low end: ≈ 1.8 W, or ≈ **200 mA**.
  - **Busy:** backlight at full, MCU at 250 mA, SDRAM at its maximum: ≈ 3.0 W, or ≈ **336 mA**.
  - **Everything at its datasheet maximum:** ≈ 3.8 W, or ≈ **418 mA**.
  - The buck efficiency is assumed to be 85 %.
- So the ≤ 500 mA limit (H2) holds even with everything at its maximum. A 100 mA output is not enough.

### 3.5 Display, controls and connectivity
**Owner request (2026-11-28):**
- A large control screen, with several buttons and knobs beside it for quick control.
- Two footswitches: FS1 cycles through the presets, FS2 switches to the selected one.
- USB-C, and no radio.
- The display below is accepted (Q13, owner).
- Layout: screen top left, knobs and buttons top right, footswitches bottom left and bottom right, so the knobs are far from the feet.
- Three identical endless knobs: SELECT, VALUE and VOLUME. Effects have anywhere from 1 to 10 parameters, so a row of fixed parameter knobs does not fit.

**The display: which one, what drives it, what powers it.**

| Question | Answer |
|---|---|
| Which display | **3.5" IPS TFT, 320 × 480, 800 cd/m²:** Focus LCDs E35RM-I-XS800-N, with an ST7796SI controller and a full datasheet. IPS reads from any angle, including looking down at the floor. 800 cd/m² stays readable under stage lights |
| What drives it | **The main MCU, directly,** over 4-wire SPI with DMA. The controller keeps the image in its own memory, so the MCU only sends what changes |
| How fast | The ST7796S is rated for a 66 ns SPI write cycle, so 15 MHz at most (datasheet, 4-SPI timing table). A full-screen redraw is 480 × 320 × 16 bit = 2.46 Mbit, so **≈ 160 ms** within spec. A changed value or a meter takes a few ms. Running SPI faster than rated is common, but out of spec |
| Faster mode, also wired (owner, Q14) | The panel's **8-bit parallel** mode is also rated at 66 ns per write. At 2 bytes per pixel, a full screen takes **≈ 20 ms**, 8× faster. The pin map keeps 8 port-B pins for its data lines (LCD_DB0–7). The panel's IM2 pin picks the mode: high = SPI, low = 8-bit parallel. So a resistor choice switches it, and no respin is needed |
| Panel connections | IM0, IM1 high; IM2 high or low through a resistor option. RD pulled up to 3.3 V. VSYNC, HSYNC, PCLK, DE to GND (RGB mode unused). XR, YD, XL, YU not connected (no touch). WR/SCL = LCD_SCK, SDA = LCD_MOSI, SDO = LCD_MISO (optional), RS = LCD_DC, CS = LCD_CS, RESET = LCD_RST. DB0–DB7 = LCD_DB0–7; DB8–DB17 to GND |
| Why no second MCU | The audio runs in a high-priority interrupt and the UI in the background. Drawing can slow the UI down, but it can never interrupt the audio. One MCU means one firmware, one USB update path, and no protocol between two chips. The DSP target is ≤ 70 % CPU, which leaves ~30 % for the UI. The H743 also has a 2D graphics accelerator (Chrom-ART) for fills and copies. We measure this on the dev board; a second MCU stays a fallback, not a plan |
| What powers it | **Logic:** the 3.3 V digital rail (13 mA typ). **Backlight:** 8 LEDs in parallel, 3.2 V, 160 mA, from its own constant-current driver, dimmed by the MCU's DAC. The driver's enable pin comes from the MCU (LCD_BL_EN, pulled low), so the backlight stays dark until the firmware has drawn the first screen. We avoid PWM dimming: it switches 160 mA on and off at hundreds of Hz to a few kHz, which can leak into the audio as a whine |
| Stock | It was out of stock at Focus LCDs when checked. Fallback: a generic ST7796S 3.5" panel |

**Front panel** (owner, 2026-11-28):
```
 ┌──────────────────────────────────────────────────┐
 │  ┌──────────────────────────────┐   ( SELECT )    │
 │  │                              │                 │
 │  │      3.5" screen             │   ( VALUE )     │
 │  │      chain / parameters      │                 │
 │  │                              │   ( VOLUME )    │
 │  └──────────────────────────────┘  [BACK] [SAVE]  │
 │                                                  │
 │   ( FS1 )                              ( FS2 )    │
 │   scroll                               activate   │
 └──────────────────────────────────────────────────┘
```
- **Three identical knobs:** endless encoders with a push button built into the shaft (Bourns PEC11R-4220F-S0024). They share the same look, feel and knob caps, and one footprint.
  - **SELECT:** on the home screen (effect chain + preset name), turn to pick an effect and push to open it. Inside the effect, turn to scroll through its 1 to 10 parameters.
  - **VALUE:** changes the parameter SELECT points at. Push resets it to the default.
  - **VOLUME:** the master volume, applied digitally and shown on the screen while it moves. Push to mute (handy while tuning).
- **The one trade-off:** an endless VOLUME knob has no end stops, so its position does not show the volume; the screen does. The volume is stored, so it comes back the same after power-off.
- **BACK:** one level up; hold it for the home screen. **SAVE:** store the preset.
- **FS1:** scroll to the next preset (it flashes on the screen). **FS2:** switch to it. Hold FS2 for bypass, hold FS1 for the tuner (firmware proposals).
- The screen is used in landscape (480 × 320). The panel's flat cable then leaves at its left or right side, which matters for the PCB placement.
- The size of the top panel follows from this sketch and sets the enclosure (mechanical). The display alone is 85 × 56 mm.

**Controls and connectivity:**

| Function | Proposal |
|---|---|
| Knobs | 3 × Bourns PEC11R-4220F-S0024: 6 mm metal flatted shaft, 20 mm long, M7 × 0.75 threaded bushing with a nut to the panel, 24 detents, push switch (20,000 cycles). Pin code 4 = horizontal/rear facing, for a board parallel to the panel. Values never jump when a preset loads, because they live on the screen |
| Knob caps | 3 × the same cap for a 6 mm flatted shaft, chosen with the mechanical design |
| Buttons | 2 × 12 mm tactile buttons with caps (Omron B3F-4055): BACK and SAVE |
| Footswitches | 2 × soft-touch momentary (PBS24B4), each with a status LED. FS1: scroll presets. FS2: activate the selected one |
| Expression | TRS jack → RC filter + clamp → MCU ADC |
| USB | USB-C 2.0 device: firmware updates through the STM32 ROM DFU bootloader, the editor protocol, later USB-MIDI. Not a power input. ESD array (USBLC6-2SC6) and 5.1 kΩ CC resistors |
| Debug | 2 × 5 1.27 mm SWD header, or a Tag-Connect footprint |
| Storage | QSPI NOR flash for presets and data. microSD: **Could** |
| MIDI | Not in v1 (owner, 2026-12-04). For v2: TRS type A in + optocoupler |
| Wireless | None in v1 (owner decision) |

### 3.6 Pin map
- **File:** [hardware/Spidola_V1/pinmap.csv](../hardware/Spidola_V1/pinmap.csv). It lists all 144 pins with the net name, function, alternate-function (AF) number, direction, block and notes. The firmware will mirror it.
- **Source:** ST's machine-readable pin data for the STM32H743ZITx (LQFP-144), the same data STM32CubeMX uses ([STM32_open_pin_data](https://github.com/STMicroelectronics/STM32_open_pin_data)). A script checked three things:
  - every function exists on its pin;
  - no pin or net is used twice;
  - every switch input has its own interrupt line.
- **Result:** 101 of the 114 I/O pins are assigned. That includes 7 reserved pins and the 8 for the display's parallel option. 13 are spare.

| Block | Pins | Peripheral | Notes |
|---|---|---|---|
| SDRAM | 39 | FMC bank 1, AF12 | Same bank and address as the Daisy Seed (0xC0000000). Chip select and clock enable are on PC4/PC5, not on the PC2_C/PC3_C analog-switch pads |
| QSPI flash | 6 | QUADSPI bank 1, AF9/AF10 | PF6–PF10 + PG6, the Daisy Seed's pins, so its flash driver carries over |
| Codec | 4 + 1 | SAI1, AF6 | PE3–PE6, as on the Daisy Seed. Block A sends BCLK, FSYNC and the data to the codec; block B receives. No MCLK: the codec runs from BCLK (64 × 48 kHz = 3.072 MHz). CODEC_GPO is an optional interrupt |
| Display | 8 + 8 | SPI1 (AF5) on PA5–PA7; GPIO for CS, DC, RST; DAC1_OUT1 (PA4) for backlight dimming; LCD_BL_EN (PG11) switches the backlight driver | + LCD_DB0–7 on port B for the parallel option |
| Knobs | 9 | TIM4, TIM3, TIM5 in encoder mode (AF2) | The timers count knob steps in hardware, so no step is lost while the CPU is busy |
| Buttons, footswitches, LEDs, expression, relay | 9 | GPIO; expression pedal on ADC channel 11 (PC1) | |
| USB | 3 | USB OTG FS (AF10) on PA11/PA12; VBUS sense on PA9 | The ROM DFU bootloader uses exactly these pins |
| Debug | 5 | SWD (PA13, PA14, SWO on PB3); UART test pads on PB14/PB15 | The UART pads also reach the bootloader, as a backup to USB |
| Clock | 2 | 16 MHz crystal on PH0/PH1 | |
| Reserved | 7 | SDMMC1 (microSD) on PC8–PC12 + PD2; USART6_RX (MIDI in) on PG9 | Could features: keep these pins free |

- **Bootloader pins:** the factory bootloader (AN2606 Rev 71, Table 145) listens for a host on PA3, PA10, PB11 and PB15 (UART receive), and on several I2C and SPI pins.
  - Nothing that toggles sits on PA3, PA10 or PB11.
  - On its receive pins (PA10, PB11, PB15) the bootloader turns on internal pull-ups, so PB15 needs no resistor.
  - Pins the bootloader reads must not float (AN2606 p. 50). PA3 has a 10 kΩ pull-up (R92); PA5 and PA7 (LCD_SCK, LCD_MOSI) have 100 kΩ pull-downs (R89, R90).
- **Avoided pins:**
  - PC13–PC15 are in the backup domain, with weak outputs.
  - PC2_C and PC3_C are analog-switch pads.
  - Both stay free.
- **Power pins:** the CSV has a note for each.
  - VCAP: **join both pins**, with a 2.2 µF ceramic at each, ESR < 100 mΩ (AN4938 §2.2, datasheet Table 15).
  - PDR_ON to VDD.
  - BOOT0: pull-down + BOOT button.
  - NRST: 100 nF + RESET button.
  - Decoupling (AN4938 Rev 7, §2.2): 100 nF per VDD pin + one 4.7 µF; VDDA and VDD33_USB 100 nF + 1 µF each; VBAT to VDD with 100 nF.
- **Errata** (ES0392 Rev 16): nothing changes the pin choices. Firmware notes:
  - clock the QUADSPI from a PLL, not HCLK (2.7.6);
  - set the SDRAM timings with the delays in 2.6.6;
  - clear the backup domain after power-on (2.2.32).

### 3.7 PCB: outline, mounting and design rules
- **Board:** one KiCad project and one panel: the main part and a break-off I/O part (owner, 2026-12-22). 4 layers, 1.6 mm, 135 × 86 mm overall (panel x 5–140, y 5–91 mm from the lid's top-left corner), under the display, knobs and buttons of the 1590XX lid. Surface-mount parts on the bottom; on top only the FH28 display connector and the footswitch LEDs (owner, 2026-12-22).
  - Main part: panel x 5–140, y 30.5–91 on the left, with a tongue to y 20.2 for the FH28 and the right part to y 5 (SELECT encoder).
  - I/O part: x 5–105, y 5–28.5 (100 × 23.5 mm), notch at x 49–62 for the FH28 tongue. A board with jacks on three walls and encoders through the top cannot be lowered into the box, so the back connectors break off and go in first.
- **Break-off:** 2 mm routed gap all round the I/O part, four 6 mm tabs: three across the back gap (x 15, 40, 70), one across the side gap (y 22). Each tab has a row of five 0.6 mm holes at 1 mm pitch on both board edges (`MouseBites_5x0.6mm_P1mm`, hole centres 0.1 mm into the tab, JLCPCB's panel rules). Snap the I/O part off after delivery and file the nubs. The back jack bodies end 0.5 mm inside the I/O edge, so the holes stay out of their courtyards.
  - Ordering: two designs in one Gerber with mouse bites; JLCPCB may count it as a panel of different designs. Ask their support before the order (roadmap).
- **Zones (rough placement):** MCU and SDRAM in the middle; IN pads, bypass relay K1 and the guitar input buffer U8 together at the right, so the high-impedance input stays short; codec and the other op-amps under the display; 3V3 buck at the back right; DC and USB come over the ribbon.
- **I/O part** (IO sheet of `Spidola_V1`): bottom side RETURN J7 (x 15.6), SEND J6 (x 36), EXP J8 (x 72), USB-C J2 (x 87.5), DC J1 (x 98.5), all against the back wall; USBLC6 U5, the 5.1 kΩ CC resistors R9/R10 and the ribbon header J11. Its nets are named `IO_…` so they stay apart from the main part's nets until the cable joins them.
  - The sleeves of SEND and RETURN use their own ground net (IO_GND_A, ribbon pins 13 and 15) that joins GND on the main part, so USB and supply current does not flow through the audio ground.
  - With nothing plugged into RETURN, its switch contact connects it to SEND, so an unused FX loop passes the signal.
  - Held only by the three Neutrik nuts: the chrome ferrule screws into the jack's 3 mm nose from outside (rear mounting, panel up to 4.7 mm).
- **Ribbon:** J10 (main, keyed 2 × 8 2.54 mm box header, x 82.5, y 36) ↔ J11 (I/O, plain 2 × 8 2.54 mm pin header, x 92.9, y 23.6) on a standard 16-way IDC cable, both headers on the bottom, pin n to pin n: 1–2 VIN_JACK, 3–4 GND, 5 VBUS, 6 GND, 7 USB_DP, 8 USB_DM, 9 GND, 10 EXP_TIP, 11 EXP_RING, 12 EXP_SN, 13 GND, 14 SEND_TIP, 15 GND, 16 IN2_J.
  - A box header (29 × 9.9 mm) does not fit beside the back jacks, so J11 is a plain header: mark pin 1 on the silkscreen and plug the socket by the mark.
  - J10 sits left of the VALUE encoder and J11 right of the EXP jack, so the cable runs 10 mm sideways in its loop under the boards.
- **IN and OUT** are panel jacks on the side walls (axis y 42), wired to 2.54 mm pads: IN at (116, 50), OUT at (43, 46). Their bodies sit in keep-out areas under the board.
- **Stack-up (proposal):** board top 8.5 mm under the lid inside: the display glass (6 mm folded FPC + 2.5 mm module) touches the lid, and the PEC11R keeps 5 mm of thread for a 3 mm lid and a 2 mm nut. Back jack axes 21.2 mm under the top face (Neutrik: 8.14 mm under the board, measured on Neutrik's STEP model), DC 19.5 mm, USB-C 14.7 mm. Lid thickness and the drafted walls are estimates until the Hammond drawing.
- **Mounting:**
  - Encoder nuts (top face) and the support holes hold the main part; the jack nuts hold the I/O part. Tighten all nuts with the boards in place, so nothing is bent.
  - Footswitch stomps go into the lid through the footswitch nut, not into the board. The tact buttons push the board down a little; the encoders 22 mm away take that.
  - At most four holes, one per corner (owner, 2026-12-22): H1 (9, 87) front-left, H2 (136, 87) front-right, H3 (136, 9) back-right, 3.2 mm, for nylon supports with an adhesive base (8.5 mm tall) or epoxied M3 standoffs. The back-left corner lies over the I/O part, so it has none. No screws show on the panel.
- **3D model:** `tools/assembly.py` renders the board (I/O part in place, tabs still on) in the enclosure with rough knobs, caps, footswitches, light pipes and panel jacks ([figures](figures/mechanical/)).

![Pedal, closed](figures/mechanical/assembly-closed.png)
![Back wall](figures/mechanical/assembly-back.png)
![Inside, from below](figures/mechanical/assembly-inside.png)

- **Footswitches:** wired to two 2.54 mm-pitch through-hole pads each (SW8, SW9: 1.0 mm holes, fit 24–26 AWG wire); 1.27 mm is too tight to solder wires.
- **Footswitch LEDs:** D7 at x 25, D8 at x 120, y 88: each 3 mm towards the middle from its footswitch, because the IN jack's tip pin sits at x 124 (owner, 2026-12-22). A straight light pipe sits right above each LED. Colour: yellow (owner, 2026-12-27).
- **Design rules** in `Spidola_V1.kicad_pro`, from the [JLCPCB capabilities page](https://jlcpcb.com/capabilities/pcb-capabilities) (read 2026-12-22, 4-layer, 1 oz outer):

| Rule | Set in KiCad | JLCPCB limit |
|---|---|---|
| Track width / clearance, minimum | 0.1 / 0.1 mm | 0.09 / 0.09 mm |
| Via drill / diameter, minimum | 0.2 / 0.45 mm | 0.15 / 0.25 mm; holes 0.2–0.25 mm with pads under 0.45 mm cost extra |
| Via annular ring, minimum | 0.1 mm | via pad 0.1 mm larger than the hole |
| Hole to copper | 0.2 mm | via hole to track 0.2 mm |
| Hole to hole | 0.25 mm | vias 0.2 mm, pad holes 0.45 mm |
| Copper to board edge | 0.3 mm | 0.2 mm |
| Solder mask web | 0.1 mm | 0.1 mm (green); expansion 1:1 (0 mm) |
| Silkscreen text height / line | 1.0 / 0.15 mm | 1.0 / 0.15 mm |

- **Net classes:**
  - Default: 0.2 mm track, 0.15 mm clearance, via 0.6 / 0.3 mm (no extra cost).
  - Power (GND, 3V3_*, 9V_A, VBUS, VIN_*, the Power page's input nets, backlight LED, VCAP): 0.5 mm track, 0.2 mm clearance, via 0.8 / 0.4 mm.
  - Audio (`/Audio/*` and VREF): 0.2 mm track, 0.2 mm clearance. Unnamed audio nets stay Default.
  - Preset widths 0.15–1.0 mm and vias 0.45 / 0.25, 0.6 / 0.3, 0.8 / 0.4 mm.
- **Not set:** the layer stackup (JLC's 4-layer thicknesses are not on the capabilities page) and impedance. USB here is full speed (12 Mbit/s), which needs no controlled impedance.
- **Proposed layer use, for the owner's layout:** bottom (parts and most tracks), In2 solid GND next to it, In1 power pours, top short tracks and GND.

## 4. Firmware consequences
- STM32CubeH7 HAL/LL (BSD-3), libDaisy drivers (MIT) and DaisySP (MIT) are all compatible with our GPL. DaisySP is plain C++ and also runs in the PC simulator.
- **Display UI:** LVGL (MIT) is a candidate GUI library. It draws only the changed areas, and it supports the H743's graphics accelerator.
- **Dev board before our PCB:**
  - A Daisy Seed3 ($34.99), as a *dev kit only*, not in the product. It has the same CPU family and the same codec, so firmware, latency and codec measurements carry over.
  - Alternative: a NUCLEO-H743ZI2. It has the exact MCU and a built-in debugger, but no codec and no SDRAM.

## 5. Next steps
1. Owner: review the wired schematic in KiCad 10.0 (`hardware/Spidola_V1/`, root + 8 pages; all wired 2026-12-22). The display is wired for both SPI and 8-bit parallel (owner, Q14).
2. Owner: set every symbol's value to the exact part number, then check and assign every footprint against its datasheet, before layout.
3. Review the schematic against the datasheets.

## Sources
- **Local copies** of the datasheets that could be downloaded are in `hardware/datasheets/`. They are not in git (manufacturer copyright). Every part's link is in `parts-list.xlsx`.
- STM32H743 documents from ST (open them in a browser; ST blocks scripted downloads):
  - [datasheet DS12110](https://www.st.com/resource/en/datasheet/stm32h743zi.pdf)
  - [reference manual RM0433](https://www.st.com/resource/en/reference_manual/rm0433-stm32h742-stm32h743753-and-stm32h750-value-line-advanced-armbased-32bit-mcus-stmicroelectronics.pdf)
  - [errata ES0392](https://www.st.com/resource/en/errata_sheet/es0392-stm32h742xig-and-stm32h743xig-device-errata-stmicroelectronics.pdf)
  - [AN4938, hardware getting started](https://www.st.com/resource/en/application_note/an4938-getting-started-with-stm32h74xig-and-stm32h75xig-mcu-hardware-development-stmicroelectronics.pdf)
  - [AN2606, bootloader](https://www.st.com/resource/en/application_note/an2606-introduction-to-system-memory-boot-mode-on-stm32-mcus-stmicroelectronics.pdf)
  - [AN2867, oscillator design](https://www.st.com/resource/en/application_note/an2867-guidelines-for-oscillator-design-on-stm8afals-and-stm32-mcusmpus-stmicroelectronics.pdf)
- [ST open pin data](https://github.com/STMicroelectronics/STM32_open_pin_data): `mcu/STM32H743ZITx.xml` and `mcu/IP/GPIO-STM32H747_gpio_v1_0_Modes.xml`, the source of the pin map
- [ST7796S controller datasheet](https://focuslcds.com/wp-content/uploads/Drivers/ST7796S.pdf): 4-SPI and 8080 timing tables
- Daisy schematics: [Seed rev 7 (reduced)](https://daisy.nyc3.cdn.digitaloceanspaces.com/products/seed/ES_Daisy_Seed_Rev7.pdf), [Seed2 DFM rev 5 (reduced)](https://daisy.nyc3.cdn.digitaloceanspaces.com/products/seed2-dfm/ES_Daisy_Seed2_DFM_Rev5-REDUCED.pdf)
- libDaisy: [sdram.cpp](https://github.com/electro-smith/libDaisy/blob/master/src/dev/sdram.cpp), [daisy_seed.h](https://github.com/electro-smith/libDaisy/blob/master/src/daisy_seed.h), [Makefile](https://github.com/electro-smith/libDaisy/blob/master/core/Makefile)
- TI TAC5242: [product page](https://www.ti.com/product/tac5242), [datasheet SLASF27A](https://www.ti.com/lit/pdf/SLASF27)
- TI LMR51430: [datasheet SLUSEF4A](https://www.ti.com/lit/ds/symlink/lmr51430.pdf) (variants: §5; inductor and capacitor values: Tables 9-1 and 9-2)
- Display: [E35RM-I-XS800-N spec](https://focuslcds.com/wp-content/uploads/Specs/E35RM-I-XS800-N_Spec.pdf), [product page](https://focuslcds.com/product/E35RM-I-XS800-N/)
- [AK4619VN product brief](https://mouser.com/datasheet/2/1431/Asahi_ak4619vn_Product_Brief-3476019.pdf)
- ST community on H723 + PSRAM: [APS12808 on H723](https://community.st.com/stm32-mcus-products-25/apmemory-aps12808-ospi-memory-connection-to-stm32h723zgt6-156209), [memory-mapped write issues](https://community.st.com/stm32-mcus-products-25/stm32h723-problem-with-serial-ram-in-memory-mapped-mode-42484)
- Bourns datasheets: [PEC11R encoder](https://www.bourns.com/docs/product-datasheets/pec11r.pdf) (How To Order, shaft dimensions)
- Pedal power standard (5.5 × 2.1 mm, centre-negative): [Voodoo Lab cable](https://long-mcquade.com/11179/Guitars/Cables-Power-Supplies/Voodoo-Lab/5-5mm-x-2-1mm-Standard-Center-Negative-Straight.htm), [Voodoo Lab Pedal Power ISO-5](https://www.guitarcenter.com/Voodoo-Lab/Pedal-Power-ISO-5-Power-Supply-1273887996416.gc); jack: [Cliff FC68148 (DC10A)](https://www.digikey.ie/en/products/detail/cliff-electronic-components-ltd/FC68148/20532435)
- LCSC part pages: the LCSC numbers in `parts-list.xlsx` (for example [STM32H743ZIT6, C114408](https://www.lcsc.com/product-detail/C114408.html))
