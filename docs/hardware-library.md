# KiCad library: what we have, what was drawn, what is missing

Status of every part in [parts-list.xlsx](../hardware/parts-list.xlsx), checked on 2026-12-22 against the KiCad 10.0.8 stock libraries. The footprint for each part is in the list's yellow column.

## Where parts come from
- **KiCad's own libraries** for everything they cover: 27 of the 38 lines in the parts list.
- **Our own parts** in `hardware/lib/` for the rest, generated from the datasheets by one script:
  `.venv/bin/python tools/kicad_parts.py` (1.6 s; needs `cadquery` from `tools/requirements.txt`).
  - `Spidola.kicad_sym`: symbols.
  - `Spidola.pretty/`: footprints.
  - `Spidola.3dshapes/`: STEP models, linked as `${KIPRJMOD}/../lib/Spidola.3dshapes/…`.
- The STEP models are plain shapes without colours, so they show grey in KiCad. Colours made the files about 18 times larger, and they changed on every run. All five together are 0.55 MB.
- The downloaded SnapEDA files (`AO3407A`, `LMR51430YFDDCR`, `SMAJ20A` footprints and five STEP models in `lib/3dmodels/`) stay on the owner's disk only (decision 2026-12-09). The schematic no longer uses them.
- **KiCad's 3D models are not installed** on the owner's PC (`/usr/share/kicad/3dmodels` is empty), so stock parts show no 3D body. On Fedora: `sudo dnf install kicad-packages3d`.

## Drawn from the datasheets (2026-12-22)

| Part | Symbol | Footprint | 3D model | Source |
|---|---|---|---|---|
| TAC5242 codec | `Spidola:TAC5242` (new; LCSC C47122155) | `TI_RGE0024R_VQFN-24-1EP_4x4mm_P0.5mm_EP2.1x2.1mm` | yes | SLASF27A p. 4–5 (pins), p. 58–60 (RGE0024R) |
| FC68148 DC jack | stock `Connector:Barrel_Jack_Switch` | `BarrelJack_Cliff_FC68148_Horizontal` | yes | Cliff drawing FC68148, issue 10 |
| FH28D-50S FPC connector | stock `Connector_Generic_MountingPin:Conn_01x50_MountingPin` | `Hirose_FH28D-50S-0.5SH_1x50-1MP_P0.50mm_Horizontal` | yes | Hirose FH28 catalogue p. 3, 6 |
| PEC11R-4220F-S0024 encoder | stock `Device:RotaryEncoder_Switch_MP` | `RotaryEncoder_Bourns_PEC11R-4xxxF-Sxxxx_RearFacing` | yes | Bourns PEC11R REV. 04/26 p. 2–3 |
| E35RM-I-XS800-N display | none (its FPC lands on the FH28) | `Display_FocusLCDs_E35RM-I-XS800-N_Outline` (outline only, no pads) | yes | Focus LCDs drawing rev 1.0, 2020-09-17 (datasheet p. 4) |

Dimensions used:
- **TAC5242 (RGE0024R)**
  - Pads: 0.6 × 0.24 mm at 0.5 mm pitch, centres 3.8 mm apart, so they reach 0.2 mm past the 4 mm body.
  - Four 0.25 mm corner pads (A1–A4 = VSS) at ±1.725 mm.
  - Exposed pad: 2.1 mm, pad 25 = VSS. Paste is 4 × 0.94 mm squares (80 %).
  - The datasheet's optional thermal vias (5 × Ø0.2 mm) are left to the layout.
  - Symbol: the five VSS pins are stacked on one visible pin.
- **FC68148**
  - Origin at pin 1 (rear contact); the plug opening faces +x.
  - Pin 3 is 6.15 mm in front of pin 1 (7.4 mm from the front face). Pin 2 is 10.7 mm from the front and 5.0 mm to the side.
  - Slots 3.5 × 1.0 mm, pads 4.5 × 2.0 mm.
  - Body 9.0 × 14.2 × 11.0 mm; plug axis 6.4 mm above the board.
  - Pins 2 and 3: Cliff's small schematic seems to show 2 = switch, 3 = sleeve; KiCad's `Barrel_Jack_Switch` has them the other way round. Both are tied together on the Power page (owner, 2026-12-22), so the order does not matter.
- **FH28D-50S**
  - Lands: 0.3 × 1.3 mm (paste 0.25 mm wide); A = 24.5 mm from pin 1 to pin 50.
  - Fitting lands: 1.8 × 2.2 mm, H = 30.6 mm, J = 27.0 mm.
  - Row spacing: 2.2 + 3.9 + 1.3 mm, read as stacked from the drawing.
  - Housing 29.9 × 5.7 mm, 2.55 mm high, 5.4 mm with the actuator open.
  - Pin 1 is on the left, with the contact row at the top. The FPC enters on the fitting side, contacts down.
- **PEC11R-4xxxF-S**
  - Same row layout as the Alps EC11E: A-C-B at 2.5 mm pitch, 7.5 mm from the shaft; switch pins 5.0 mm apart, 7.0 mm on the other side.
  - Mounting slots 2.6 × 1.8 mm (+0.2), 13.2 mm apart; drilled 2.7 × 1.9 mm.
  - Pin holes 1.0 mm (+0.1), drilled 1.1 mm.
  - Body 13.4 × 12.5 × 6.5 mm. The M7 bushing ends at 13.5 mm and the 20 mm shaft at 26.5 mm above the board, flatted over its top 10 mm.

- **E35RM-I-XS800-N display**
  - A placement aid: outline, active area and FPC contact area on F.Fab, bezel on Dwgs.User; not in the BOM or the position file.
  - Origin at the module centre. Module 55.50 × 84.96 × 2.50 mm; bezel 51.36 × 75.84; active area 48.96 × 73.44 (2.96 mm from the top edge, 3.26 mm from the left in the front view).
  - FPC: 0.5 mm pitch × 49 = 24.5 mm, tail 25.50 mm wide, its right edge 15.76 mm from the module's right edge (front view); contacts 3.50 mm long.
  - Toggle `DISPLAY_FPC_FOLDED` (on): the FPC folds behind the module and ends 39.86 mm above the module's bottom edge, contacts facing down, as the drawing's bending diagram shows. Off: the FPC hangs flat below the module.
  - The model sits at z = 0; in the board, raise it (model offset z) to the real height of the module's back above the board.
  - **Pin order reverses:** folded, display pin 1 lands on FH28 pin 50. In the schematic, FH28 pin n = display pin 51 − n.
  - Not modelled: the drawing's "4-1.00" on the side view (possibly 1 mm tabs on the back) and the parts on the FPC (up to 1.2 mm).

Checks run:
- `kicad-cli sym/fp export svg`: the files load and look right.
- KiCad DRC on a test board with all five parts: 0 errors. The first run found the codec's corner pads (pins 1/24, 6/7, 12/13, 18/19) touching, because "2X (3.8)" had been read as the outer pad edge; it is the pad-centre span.
- 3D render: every model sits on its pads and holes; the display, raised 6 mm, has its folded FPC ending over the FH28.

## Stock footprints checked against datasheets
- **LMR51430 (DDC, both rails):** KiCad's `SOT-23-6` and `TSOT-23-6` have identical pads (1.325 × 0.6 mm at ±1.14 mm). TI's DDC land is 1.1 × 0.6 mm at ±1.35 mm (p. 31); KiCad's pads cover it. Use `TSOT-23-6` for the right 3D height (1.1 mm, not 1.45 mm). The schematic still has `SOT-23-6`.
- **B3F-4055:** `SW_SPST_Omron_B3F-40xx` has the B3F 12 × 12 mm pin grid, 12.5 × 5.0 mm.
- Not yet checked one by one: the remaining stock footprints in the parts list (roadmap, Phase 3).

## Still missing (needs the owner)
- **S23 footswitch PBS24B4:** no datasheet or drawing. Its panel-to-board height and how it connects (wires to pads, a connector, or PCB-mounted) decide the footprint.
- **S24 footswitch LEDs:** light pipes (owner, 2026-12-22). Proposal: a top-view 0805 LED (`LED_SMD:LED_0805_2012Metric`) under a Bivar PLP2 press-fit panel light pipe (3 mm head, for 1.2–2.4 mm panels, 3–10 mm and 0.100–1.200 in lengths). The length follows from the panel-to-board distance; footprint and model come then.
- Choices still open in the parts list (P2, P5, P10, P13, P14, S8, S9, S14, S21) get their footprint once a part is picked.
