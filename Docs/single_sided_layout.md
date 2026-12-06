# Single-sided layout (branch `single-sided`)

Goal: every JLC-assembled part on one side, on a 4-layer board, with all v0.1b features kept, plus a room-number
switch. Started from `kicad10-port` at 981c517.

## Current state (6 Dec 2026, board R0.1, not yet released)

Fully routed (see "Routing finished" below); 100 x 100 mm (KiCad 50, 50 to 150, 150), 4 layers. The tables further down
("What changed", "Layout") describe the November placement and are kept as history; where they disagree, this table
is right.

| Region | Parts (KiCad x, y) |
|---|---|
| Top edge | U16 and U17 microphones (61.0, 53.1) and (126.8, 53.5); DISP1 display (98.0, 63.0) with U11 TM1637 left of it; U19 LoRa (127.7, 65.8); ANT3 on the right edge |
| Upper left | servo headers J5-J8 (x 57, y 62-72), J11-J13, U20 PCA9685 and U21 TCA9555, the lamp FETs Q3-Q8 and their outputs J17-J19 |
| Below the display | VOL+ PB13 (89.5, 80.55) and VOL- PB14 (106.3, 80.55), with R118/R119 beside them; J20 speaker plug (117.3, 80.2), opening downwards; H1 (97.4, 84.2) |
| Right edge | J1 USB-C (146.4, 73.8) with U3; CN1 audio jack (144.3, 86.0); U15 amplifier and J10 speaker; CARD1 microSD (142.8, 100.2); ANT1 (148.8, 116.8); D9 status LED; RST2 and BOOT1 |
| Middle | U7 ESP32-S3 (121.3, 103.5) with U13 flash and Y1; FPC1 camera connector (91.0, 98.2); U5/U6 camera LDOs; U12 temperature sensor |
| Left middle | the camera lane and heatsink pad (54-72 x 90-106); buttons QUIET PB10 (office case), MODE PB1, UP PB12 (y 109.8), TALK PB11, SETUP PB2, OFFICE PB7 (y 122.0); functions as of 6 Dec 2026, set in `Panel.h`; SETUP, MODE, UP and DOWN are under the cover; U22 TCA9555 between them |
| Bottom left | power: U18 AXP2101 (73.8, 140.9), U1 buck, PB3 POWER, J14-J16 |
| Bottom middle | DOWN PB5 (79.6, 134.2); the red LOCKDOWN button is PB4 (117.5, 116.3); J21 LD2410C and J22 LD2450 radar connectors; U9 W5500 (112.0, 128.5) and X1; H3 (96.5, 119.5) between OFFICE and LOCKDOWN; H4 (112.0, 144.0) |
| Bottom right | PoE line side: T1, J9 RJ45 (129.2, 142.6) facing down, U14 PoE module on the back (128.9, 129.1), bridges D5-D7 |
| Back | BT1 18650 holder (62.2, 99.5, along the left side) and U14 |

Mounting holes: H1 (97.4, 84.2), H2 (135.4, 53.8), H3 (96.5, 119.5), H4 (112.0, 144.0). H3 moved on 6 Dec from
(62.6, 116.2), behind the battery holder, to between OFFICE and LOCKDOWN, in the button row; I2C.SCL and SDA bend up
round it with 45-degree jogs (SCL still above SDA). All four holes get a post.

Changes of 6 Dec 2026 after the routing:
- **Ground:** about 15 patches of top-side pour had ground pads on them and no via to the ground plane. Each now has
  a via: nine on short stubs, four routed, and one inside the pad at C116 pad 2 and at R55 pad 1 (no room beside
  them). The ground strip at the antenna end (R86, C68, C60, C63) is linked by a 0.2 mm top track from the via at
  (144.35, 116.35) along y 116.9 through the ANT1 keep-out and down x 147.55 to C68 pad 2 (2.5 mm from C68 pad 1,
  as the PoE isolation rule asks). Nothing is unconnected.
- **Volume switches** PB13/PB14 are 2.05 mm lower (y 80.55) so the full-size button cap clears the display. R118 and
  R119 moved beside them, below the LORA lines, and VOL+ got a new via at (85.9, 78.1).
- **J20** is turned so the speaker lead leaves downwards, away from VOL-. SPK.OutPS reaches it through two vias and
  a short back-side track.
- **Test points:** 41 of the 57 parked test points are back on their nets, all on the back of the board: on an
  existing via or back-side track where there was one, otherwise on a new via with a short top-side stub (most
  under 1.5 mm; TP34, TP39, TP79 and TP133 are 4 to 5 mm). Still parked outside the outline, with
  their real nets again (so KiCad shows their ratsnest lines; DRC lists them as the 16 unconnected items), because no clear place was found: TP35-TP38, TP40, TP41, TP49, TP65, TP78, TP80, TP83,
  TP134-TP136; and TP60, TP61 (transformer centre taps), which cannot keep 2.5 mm from the line side. `tools/pcb_place_testpoints.py` does the placing.
- **Silk:** the button labels name the functions of `Panel.h`; the version reads R0.1, as in the title blocks.
- **RJ45 notch:** the board outline now has the notch the sunk jack J9 needs (14.3 mm wide, from the bottom edge up
  to y 142.5). J9 moved 0.5 mm down so its two peg holes clear U14's pads on the back. The shield link (FGND1) runs
  round the notch on the back at y 142.05, and the inner VBUS run crosses above it at y 141.8. The two J9 edge
  clearance errors are gone.
- **Track tidy** (`tools/pcb_tidy_tracks.py`): stacked duplicate segments removed, segments that were not
  horizontal, vertical or 45 degrees turned into a 45 plus a straight where there was room, and track ends that
  stopped inside a pad linked to the pad's middle. RF, USB, the Ethernet line side, the camera bus, the crystal
  and the flash lines were left alone. About 40 odd-angle segments remain, on those nets or where there is no room.
- **Placement fixes:** C23 0.2 mm right (out of Y1's keep-out), R111 0.12 mm right (clear of PB1, which stays put; the PMU.IRQ track beside R111 jogs 0.2 mm further right), TST-R24 0.07 mm
  right and C116 0.07 mm left (clear of each other; C116's in-pad via stays where it was), R63 0.15 mm down (clear of
  C115). Their tracks were stretched to follow. U7 and J1 are typed as through-hole (their thermal vias and shell
  pins are plated holes); they are still in the placement file for JLC.
- **J5-J8 courtyards** narrowed to the 2.54 mm width of the header on the board (the library's is 3.54 mm), so
  the four servo headers no longer overlap; they sit at 3.39 mm centres. 
- **U19 (LoRa module):** its footprint has a through-hole and a surface pad for each pin (either fitting works).
  For DIO1-DIO4 the surface pad had a copy net (DIO1_1 ...); both pads of each pin are now on one net. DIO1-DIO4
  go nowhere else, so no copper changed. **DRC: 0 errors, 0 unconnected.**
- **Silkscreen references** (`tools/pcb_silk_refs.py`): every visible reference was placed again, centred, next to
  its part and clear of pads, other silk and the board edge; 25 went down to 0.8 mm text to fit. 36 references found
  no clear place and are hidden on the print (they stay in KiCad and the fabrication layer), as are the 19 test
  points parked outside the board and J9 (its middle is in the notch). Silk warnings: 416 before, 43 after, none on a
  reference; the rest are footprint outlines (BT1, ANT3, the edge connectors, test-point circles on the back), which
  JLC clips where they cross pads.
- **Schematic:** R22 (ETH.CS) and R110 (LED data) are drawn at the ESP32 like the other series resistors it
  drives; the W5500 side of R22 is now net ETH.CS.W5500 (the board net was renamed to match).
- **3D:** the microphones U16/U17 have a model (a plain 2 x 4 x 1 mm can; the height is assumed). C105, C12 and
  C71 are marked do-not-populate, so the 3D viewer hides them unless "show not populated" is on.

## What changed

| Area | Change |
|---|---|
| Assembly | All SMD parts on the top (front) side. 93 former bottom parts were moved to the top and re-placed. |
| Battery holder | BT1 (18650 holder) is on the **back** and is meant to be hand-fitted (it is the only part there). It must be removed from the JLC BOM/position file, or JLC will quote a second side. |
| Floor and room | New SW1 (floor) and SW2 (room on that floor): Nidec Copal SH-7010 style 10-position BCD rotary switches (`Button_Switch_SMD:Nidec_Copal_SH-7010B`). They connect to U21 (TCA9555) port 1, which was unused. No LCSC number yet. |
| Test points | The one-pin 1.00 mm header test points (PMU rails and others) are now 1 mm SMD test pads (`TestPoint:TestPoint_Pad_D1.0mm`). Same nets, still easy to solder a wire to, and they no longer block the inner and bottom layers. |
| Camera breakout | The camera FPC breakout is gone: net ties NT1-NT22 are now plain wires and their 49 test pads (TP10-TP14, TP86-TP129) are deleted, so each FPC1 pin goes straight to its circuit. The unused FPC1 pins (1, 23, 24 and the two mounting tabs) have no-connect flags. This removed about 70 hard-to-route connections around FPC1. To re-map pins for a different camera, cut and jumper the traces instead. |
| Board | 100 x 112 mm before routing (it may grow), 4 layers: Top / GND / VCC / Bottom. COM pour on Top, Bottom and GND. Solid +3V3 plane on VCC (PMU.Vsys is routed, not a plane split). Copper-pour keepouts at both chip antennas. |

| Camera | FPC1 has a clear 20 mm wide lane from its cable opening to the left board edge, between CN1 and CARD1. An OV2640 on the common 21 mm flex lies flat in the lane, lens up, on a bare-copper COM pad (17 x 15 mm, no solder mask, 56 thermal vias to the GND plane) that works as its heatsink: stick it down with a thermal pad. A longer flex can leave the board edge instead, or fold back over a separate heatsink. The silk "CAMERA HEATSINK (COM)" marks the pad. |
| Ethernet | J9 (RJ45) now sits on the bottom edge with the cable entering from the bottom, right next to the T1 magnetics (much shorter MDI pairs than before). J1 USB-C, U1 and U3 moved right to make room. |
| Mounting holes | H1-H3: M3 (3.2 mm, non-plated) at the left edge below the ESP32, top-right and bottom-right corners. They are board-only (not in the schematic or BOM). The top-left corner is the antenna keepout and the bottom-left is the PoE module, so there is no fourth corner hole. U17 moved 8 mm left to clear H2 (mic spacing is now about 75 mm). |
| Spare IO pads | TP132-TP141, 1 mm pads to solder a wire to (see below). |

The schematic changes are the two switches, their labels, a note, the test-point footprint fields, the spare IO
pads, and the removed camera breakout (net ties and their test pads). Nothing else in the circuit changed.

USB-C (J1) stays on the bottom edge next to its power parts. The ESP32 is in the top-left corner and the left edge
near it is taken by H1, CN1 and the camera lane, so there is no edge spot near U7. The ESP32-S3 USB is full speed
(12 Mbit/s), which tolerates the roughly 100 mm route.

### Spare IO / expansion pads

U7 (ESP32-S3R8) has no free GPIO: GPIO33-37 belong to its in-package octal PSRAM and must stay unconnected. The
spare IO that is easy to bring out comes from the I2C expanders:

| Pads | Signal | Notes |
|---|---|---|
| TP132-TP136 | U20 PCA9685 LED11-LED15 | PWM outputs (servo/LED/FET drive), set over I2C |
| TP137 | U21 TCA9555 INT | open drain, active low; add a pull-up if you use it |
| TP138-TP141 | I2C SDA, SCL, +3V3, COM | a row next to the servo headers for adding another I2C device |

They are DNP test points, so JLC places nothing on them.

### Floor and room switches

- SW1 = floor (0-9), SW2 = room on that floor (0-9). The switch common goes to COM. After the 22 Nov pin remap
  the bits are interleaved on U21 port 1 (as in `firmware/src/board/Pins.h`):
  P10 ROOM.1, P11 ROOM.4, P12 FLOOR.1, P13 FLOOR.4, P14 FLOOR.2, P15 FLOOR.8, P16 ROOM.2, P17 ROOM.8.
- The signals are active low: read port 1 and invert it, then
  floor = 8·P15 + 4·P13 + 2·P14 + P12 and room = 8·P17 + 4·P11 + 2·P16 + P10.
- **Check:** the switches need pull-ups on port 1. I believe the TI TCA9555 has internal 100 kΩ pull-ups (the
  TCA9535 does not), but confirm this in the datasheet. If it doesn't, add 8 x 100 kΩ to +3V3.
- Suggested IP scheme: static `x.y.z.(100 + 10 x floor + room)`, with floor 0 / room 0 meaning DHCP. The firmware
  should also show the room number (for example "2-7" or "207") on the 7-segment display at boot, so whoever swaps
  a unit can confirm the setting.

## Layout

| Region | Parts |
|---|---|
| Top-left corner | ANT1 (ESP32 chip antenna) with a no-pour keepout; U7 ESP32-S3, U13 flash and Y1 next to it, so the RF feed is short |
| Top centre | DISP1 3-digit display with U11 TM1637; the button row PB1/PB2/PB4/PB5/PB3 underneath |
| Top corners | U16 and U17 mics, about 80 mm apart (good spacing for the two-mic beamforming) |
| Right | U19 LoRa module; ANT3 on the right edge with a keepout; servo headers J5-J8 stacked on the right edge; U20 PCA9685 and the lamp FETs inboard |
| Centre | U18 AXP2101 PMU block; FPC1 camera connector |
| Left edge | H1; CN1 audio jack; the camera lane and heatsink pad; CARD1 microSD; BOOT1 and RST2 below them |
| Bottom | U14 PoE module, D5/D6 bridges, D7 TVS, T1 magnetics, U9 W5500, J9 RJ45 facing down, U1 buck, J1 USB-C, H3 |
| Lower middle | SW1 (floor) and SW2 (room) switches next to U21 |

### Things to check in KiCad before ordering

1. **J1 USB-C orientation.** J1 was a bottom part. After flipping it, I rotated it so the opening should face the
   bottom edge. Check it in the 3D view.
2. **FPC1 and camera.** Checked against the Union Image ZY-XSF3M2640B drawing (the usual 24-pin OV2640 module):
   its gold contacts are on the bottom of the flex, opposite the lens, with the stiffener on the lens side. FPC1
   (AFC01-S24FCC-00) is bottom-contact, so the flex goes in contacts down and the camera lies flat with the lens up.
   Pin 1 lands on pad 1 and the pinout (1 NC, 2 AGND, 3 SDA, 4 AVDD 2.8 V, ... 24 Y0) matches the schematic.
   Confirm on your own module that the contacts are on the side opposite the lens.
3. **ANT1 and ANT3 footprints.** In both footprints, pad 1 (feed) overlaps pad 3 (COM), which DRC reports as a
   short. Check against `Docs/C2925417.pdf` and `Docs/C5370061.pdf`.
4. **Edge connectors.** CN1, CARD1, J9 and J1 sit at the board edge. Check how far each should overhang the outline.
5. **JLC rotation.** The `JLCPCB Rotation Offset` fields are unchanged. Check the flipped parts (especially U1, D9
   and the mics) in JLC's placement preview.
6. **Parts moved for routing (22-23 Nov).** Around U7: Y1, C3, C6, R1 1 mm down; C30, C23 1 mm right. Around U18:
   the C79-C89 cap row 1.2 mm up and spread out, their test points into two rows on the back, C92 and C93 turned
   sideways, C73 flipped, C76, C90, D15, L5 and C96 nudged, C91 and C94 moved out of the way. Check the new
   courtyard overlaps (C92/U18, C73/L5/C75, R66/L5) and that the decoupling still sits close enough to its pins.
   Routing status and what is still open: `routing_handoff.md`.

## USB stitching, Ethernet SPI, U20 and U21 (22 Nov 2026)

- **USB stitching vias.** 27 ground vias (0.6/0.3 mm) along both sides of the D+/D- pair at about 2.5 mm pitch,
  0.95 mm or more from the pair centre, placed wherever pads, tracks and keep-outs allow.
- **Ethernet SPI and control lines** (zone-aware router, these nets only): ETH.SCLK, ETH.CS, ETH.INT_EXP and
  ETH.RST_EXP are complete; ETH.MOSI and ETH.MISO reach the LoRa module and the W5500 resistors but not U7 pins
  9 and 8 (see below).
- **U20 and U21** (router restricted to connections touching these two chips, including their supply and ground
  pins): 42 of 46 connections.
- The router was not allowed to delete any hand-routed net; all of them are still complete and DRC shows no new errors.

Open after this step:

| Net | Where it stops | Why |
|---|---|---|
| ETH.MOSI, ETH.MISO | U7 pins 9, 8 (right side) | R99, R100, C30, C23 sit 1.4 mm from the pins; needs a hand fan-out like the top row |
| FLOOR.1, FLOOR.2, FLOOR.8 | SW1 to U21 pins 13-18 | not analysed yet |
| PMU.IRQ | U21 pin 5 to U18 pin 14 | 60 mm run across the board; search limit reached |
| +3V3 | one pad at U20/U21 | no free spot for a plane via beside it |

Note: this step put 0.12 m of signal track on In2 (the +3V3 plane layer) in 32 segments. In1 is still untouched.

Board totals now: 393 unconnected items; F.Cu 1.20 m, B.Cu 0.71 m, In2 0.12 m, In1 none; 193 vias.

## Rest of the PoE / Ethernet area (22 Nov 2026)

The short local nets were routed with the zone-aware grid router, restricted to these nets only: W5500 crystal,
LED resistors, EXRES, 1V2/TOCAP capacitors, the series resistors on its SPI/INT/RST pins, its test points, every
+3V3A pad (each drops a via into the +3V3A island on In2), and the PoE module's 5 V output (/POE_5V, D11 to
TST-R25). 52 of 56 connections routed; no new DRC errors; none of the hand-routed tracks was touched.

Left open on purpose (all four are links to bottom-side test points):
- Net-(T1-Pad4), Net-(T1-Pad5) to TP61/TP60: these test points sit under the transformer, 1 mm from the
  cable-side tracks, so a via there would break the isolation distance.
- Net-(TP37-Pad1) (U9 pin 40 to TP37) and Net-(U14-ADJ) to TP65: no room for a via beside the pin; TP65 also
  already clashes with BT1's bottom pad.

Still unrouted in this area because they belong to board-wide nets: the ESP32-side SPI lines (ETH.SCLK, MOSI, MISO,
CS, INT, RST from R22-R27 to U7/U21), COM pads, +3V3, VBUS and Vdrive.

Board totals now: 434 unconnected items; 0.78 m of track on F.Cu, 0.36 m on B.Cu, none on In1 or In2; 117 vias.

## W5500 pairs and USB D+/D-, routed by hand (22 Nov 2026)

**W5500 to transformer.** U9 has RX above TX on its pins and T1 has TX above RX, so the pairs must cross.
- RX stays on F.Cu: U9 pins 6/5 to R49/R48 and on through C51/C50 to T1 pins 6/8. RX- runs down a 0.2 mm lane
  between U9's pin ends and R49, then under C53.
- TX leaves U9 pins 2/1 inward, drops through two vias under the chip, runs as a pair on B.Cu and comes up in vias
  beside R46 and R44, 1.5 mm from T1 pins 1/3. No parts were moved for this.
- Both centre-tap nodes are connected. The TX one (R45 to C52/T1 pin 2) runs over the top of R46 and reaches T1
  pin 2 from under the transformer, because C52's ground pad blocks the direct path.
- The +3V3A island on In2 was widened to x = 95.3 so the B.Cu pair stays over one plane.
- To keep 1.75 mm between that centre-tap track and the cable side, the three line-side verticals under T1 moved
  0.6 mm right (x = 99.4, 99.8, 100.2), and one Bob Smith via moved to the right of R60.

**USB.** ESP32 pins 26/25 to U3, R11/R10 and J1, all on F.Cu over the In1 ground plane, no vias, 0.2 mm tracks with
0.2 mm gap. The pair runs up the left side of the LoRa module, across above it at y = 75, up at x = 135 and into
U3 from below. D+ goes to U3 pin 4 and on from pin 3 over the top of U3 to R11. D- goes up a 0.6 mm slot between
TST-R3 and D1 to U3 pin 6 and R10. The two pins of each line on U3 are linked under the part. At J1 the four
D+/D- contacts are joined around the ends of the pads. One ground stitching via (139.2, 69.8) was removed to let
the pair turn. The ESP32-S3's USB is full-speed (12 Mbit/s); the pair is about 60 mm long and not length-tuned.

## Ethernet / PoE line side, routed by hand (22 Nov 2026)

Everything inside the PoE isolation area is routed. The W5500 side of the transformer is not (see the end).

- **Data pairs.** Each pair leaves T1's cable-side pads inward, runs under the transformer and drops straight onto
  the RJ45 pins: TD+/TD- to pins 1/2, RD+ to pin 3, RD- to pin 6. No vias. Going around the outside of T1 would
  have crossed the pairs, because T1's pin order is the reverse of the RJ45's. The verticals stay 1.5 mm from T1's
  W5500-side pads. There is no plane under these pairs (the isolation area has none), so they are not
  impedance-controlled; the runs are 17-21 mm.
- **Centre taps** (TXCM, RXCM) to bridge D6 on F.Cu, 0.3 mm.
- **Spare pairs** (VP on pins 4/5, VN on pins 7/8) join at the RJ45, pick up R60/R59, then go to bridge D5 on B.Cu
  (0.4 mm) through one via at each end, because pins 4/5 sit between the RD+ and RD- drops.
- **Bob Smith node** (R59, R60 to C65, R61, R62) on B.Cu, passing above the RJ45's locating-peg cut-out.
- **Rectifier outputs** D5/D6/D7/C107 to U14 pins 5-8: 0.5 mm tracks on F.Cu, no vias.
- **Frame ground:** the two RJ45 shield tabs are joined on B.Cu; C59/C60/C62/C63/C65 connect to the tabs.
- **Unused transformer taps** (T1 pins 12, 13) go to their bottom test points with a via in each test point.
- The isolation outline gained the strip between T1's underside and the RJ45 pins (96.2-98.6 x 144.6-148.9).

The W5500 side is described in the section above.

## Camera bus, routed by hand (22 Nov 2026)

The camera lines are drawn as a planned bus, not auto-routed. Everything else is still unrouted.

**Why parts moved.** The series resistors sat in rows 0.5 mm apart (0.09 mm clearance for a trace between pads), and
the passives around U7 were 0.4-1.3 mm from its pin rows. U7 is an ESP32-S3R8, so GPIO26 and GPIO33-37 (the side
facing the camera) belong to the in-package PSRAM and cannot be used.

**Pin assignment (U7).** Only six free pins can reach the camera on the top layer without crossing a fixed net.
They carry MCLK (pin 27), D7 (36), HREF (37), VSYNC (43), SCL (44), SDA (45). The other eight lines use the top pin
row: D2 (15), D1 (16), D3 (17), D0 (18), D4 (19), PCLK (21), D5 (23), D6 (24). The nets they displaced moved to
freed pins: SD.MISO (6), SPK.DIN (7), ETH.MISO (8), ETH.MOSI (9), LORA_CS (10), ETH.SCLK (51, GPIO45).

**Parts re-placed.**
- R88-R95, R97, R98: one column at x = 96.25, rows 0.8 mm apart with wider gaps where a line passes straight through.
- R19, R18, C21 (PWDN/RST parts), R17, R16 (I2C pull-ups), TST-R7/8/9 (moved below the bus to y = 111.5).
- At U7: C24, C25, R96, C22 moved up and away from the top pin row; L2, TST-R5, C11 moved down 0.95 mm and J3 down
  1.3 mm to open three trace lanes under the bottom pin row.

**Routing.**
- FPC1 to the resistor column: every line fans up at 45 degrees from the 0.5 mm pin pitch.
- D0-D6 and PCLK drop to B.Cu through a via right after their resistor, run as one 8-trace bus at 0.4 mm pitch
  (y 94.2-97.0), and come up in a single via row at y = 97.6, 3 mm above U7's top pins. The top pins fan out to that
  row so each via sits at least 0.55 mm from its neighbours.
- MCLK, D7 and HREF stay on F.Cu in the corridor above the camera regulators; VSYNC, SCL and SDA stay on F.Cu below them.
- B.Cu runs over the +3V3 plane (In2); the "ESP32 3V3 island" zone was removed so the bus does not cross a plane split.
- The fan-out stubs for the non-camera pins between the camera pins (USB D+/D-, MIC.SCK, the 3.3 V pin) are drawn too.

| Net | Length | Vias |
|---|---|---|
| D0-D6 | 29.6-38.0 mm | 2 each |
| PCLK | 37.4 mm | 2 |
| D7, HREF | 23.6, 23.8 mm | 0 |
| MCLK | 29.0 mm | 0 |
| VSYNC, SCL, SDA | 26.3-29.7 mm | 0 |

Data-to-clock length spread is about 14 mm (roughly 0.1 ns), not length-matched.

Not done / to check: FPC1's power and ground pins (they leave to the left, under the connector); the pull-up rail
Net-(R16-Pad1); /GPIO26 to TP15 (not usable on the R8 chip); pin map in Pins.h updated but not compiled.

## Zones (22 Nov 2026, before signal routing, for review)

Already present: COM pour on F.Cu, B.Cu and In1 (ground plane), +3V3 plane on In2, both over the whole board.

Added:

| Zone | Layers | Outline (mm) | Purpose |
|---|---|---|---|
| PoE isolation (rule area, no pour; tracks, vias and pads allowed; redrawn 4 Dec, see the end) | F.Cu, In1, In2, B.Cu | 14-point outline: under the cable side of T1 from x 98.6, right to 129.2 (just past U14 pins 5-8), down to the board edge, left to J9 and the Bob Smith parts (to x 85.0) | keeps the ground and +3V3 planes out from under the line side |
| Vsys island, net /PMU.Vsys | In2 | 64-80 x 146-158 | all 17 Vsys pads sit above it |
| 3V3A island, net +3V3A | In2 | 73-94 x 132.5-143.5 | all 13 +3V3A pads (W5500) sit above it |
| ESP32 3V3 island, net Net-(U7-VDD3P3_RTC) | In2 | 117-129 x 97-110 | all 11 pads of the ESP32's filtered 3.3 V rail sit above it |

The islands have priority 2 over the +3V3 plane (priority 1) and are not connected to anything until routing adds
vias, so DRC lists them as isolated copper for now (16 notes). No +3V3 pad that needs the plane lies inside an island
except one at U7.

Line-side nets (inside the cut-out): /W_TD_P, /W_TD_N, /W_RD_P, /W_RD_N, /W_VP, /W_VN, /W_TXCM, /W_RXCM,
Net-(C65-Pad2), Net-(C68-Pad1), Net-(D5-+), Net-(D5--), /FGND1.

Open points found while drawing the cut-out:

- C61, C64, D11 and TST-R25 (the PoE module's 5 V output parts, nets /POE_5V, COM, VBUS) sit inside the line side,
  between D6 and U14 pins 7/8, about 1 mm from Net-(D5--). They belong on the output side of U14 (pins 1/2, x = 140).
- C59, C60, C62, C63 (100 nF) connect /FGND1 to COM, and C68 (100 nF) connects the Bob Smith node to COM. These
  bridge the isolation barrier, so they need a voltage rating to match (typically 2 kV parts); the BOM values were
  not checked.
- BT1's B.Cu pad for Net-(J14-Pin_1) and two bottom test points lie under T1 inside the cut-out.
- /FGND1 has no pour of its own; a small frame-ground pour around J9 could be added.

## RF and U20 update (22 Nov 2026, later)

After the right-edge parts were moved down (commit 66f6d82):

- **ANT1** now sits on the right edge below RST2, level with U7 pin 1. Keep-out 145-150 x 106.0-111.9 mm, feed pad
  at the top end, R86 at the bottom end. The feed is one straight 20.7 mm run along y = 107.1 from L3 to the
  antenna, with C15 on it just outside the keep-out and fence vias on both sides. This replaces the ANT1 position
  and feed described in the next section. ANT3 and its feed are unchanged.
- **U20/U21 remap.** Letting signals change chip was tried for the plain on/off outputs (RC.PWR, MISC.OUT1-3,
  CAM.PWR, LORA_RST, ETH.RST): it left 1 crossing, against 0 when every signal stays on its own chip, so nothing
  changed chip. U21 is unchanged. U20 outputs are now: LED0 EXP.PWM15, LED1 RC.PAN, LED2 RC.TILT, LED3 EXP.PWM14,
  LED4 RC.ROT, LED5 RC.OTHR, LED6 EXP.PWM12, LED7 EXP.PWM11, LED8-10 MISC.OUT1-3, LED11 LED.WH, LED12 LED.OTH,
  LED13 EXP.PWM13, LED14 LED.IR, LED15 RC.PWR. This replaces the U20 table below. Pins.h is updated, not compiled.
- **U20/U21 remap to the routed trace ends (29 Nov 2026).** This replaces the line above. U20: LED0 RC.PWR,
  LED1 RC.PAN, LED2 RC.TILT, LED3 EXP.PWM14, LED4 RC.ROT, LED5 RC.OTHR, LED6 EXP.PWM12, LED7 EXP.PWM11,
  LED8 MISC.OUT1, LED9 MISC.OUT3, LED10 MISC.OUT2, LED11 EXP.PWM15, LED12 EXP.PWM13, LED13 LED.WH, LED14 LED.IR,
  LED15 LED.OTH. U21 port 1: P10 FLT.M3, P11 FLT.M1, P12 FLT.M2, P13 FLT.OTH, P14 spare (EXP.P14), P15 FLT.IR,
  P16 FLT.WH, P17 FLT.RC. Port 0 is unchanged. Pins.h is updated.

## RF layout and pin remap (22 Nov 2026)

Done on the hand-placed board (commit 9f7a1d5). Nothing else is routed yet.

### Antenna footprints were wrong

Both antenna symbols had a third pin, wired to ground, whose pad shared the feed terminal of the part. Both parts
have only two terminals (feed, and a far end that goes to ground through a tuning part), so the feed was shorted
to ground. Pin 3 is removed from both symbols, and both footprints now have two full-width pads as in the
datasheets (Docs/C2925417.pdf for ANT1, Docs/C5370061.pdf for ANT3).

### ANT3 (915 MHz, H2U646MHLQ0200) and U19

- Antenna on the right board edge, 0.3 mm in, feed end towards U19's antenna pin.
- Keep-out (no pour, no vias, all four layers): 10 mm deep x 12.8 mm along the edge, as in the layout guide.
- C106 (far-end tuning capacitor) at the top end of the antenna, its ground pad on the keep-out boundary.
- Matching in line directly below the feed pad: C105 (shunt), R85 (series), C104 (shunt).
- Feed about 14 mm long. C13 was nudged 0.4 mm to clear the keep-out.

### ANT1 (2.4 GHz, KH-3216-H0209) and U7

- ANT1 was parked in the top-left corner, about 85 mm from the ESP32's RF pin. It is now on the right board edge
  between ANT3 and RST2, about 30 mm of feed from U7 pin 1.
- Keep-out 5.0 mm deep x 5.9 mm along the edge (datasheet layout 1). R86 (far end to ground) at the top end.
- C12 (shunt) and L3 (series) sit at U7 pin 1; C15 (shunt) sits at the antenna feed, just outside the keep-out.
- C30, C23 and TST-R10 were moved 1.9-3.4 mm to make room for C12/L3 at the pin.
- Not checked: the two keep-outs are 8.5 mm apart on the same edge, and ANT1's keep-out ends 0.7 mm above RST2.

### Feeds

- 0.38 mm track on F.Cu over the In1 ground plane (0.21 mm prepreg, er 4.5), calculated at about 50 ohm. Not
  verified with the board house's impedance calculator.
- A design rule keeps the ground pour 0.4 mm from the feeds so the pour does not lower the impedance.
- 0.6/0.3 mm ground vias fence both feeds at 1.5 mm pitch wherever parts allow, and stitch the ground around both
  keep-outs (54 vias).
- The matching values are the schematic's; they need tuning on a network analyser on the real board.

### Pin remap (schematic, board pad nets and firmware/src/board/Pins.h; no routing)

Nets were re-assigned to pins so that the straight lines from each pin to the nearest pad of its net have the
shortest total length, which removes crossings. Ratsnest crossings at each chip:

| Chip | Before | After |
|---|---|---|
| U7 ESP32-S3 | 125 | 31 |
| U20 PCA9685 | 6 | 0 |
| U21 TCA9555 | 26 | 0 |

Rules used: USB, flash, boot and crystal pins stay. U7 pins 12, 13 and 22 (wired straight to R99, R100, R96) and
pins 49, 50 (I2C, wired straight to J3) stay; most of U7's remaining 31 crossings come from these. GPIO45 and
GPIO46 (strapping pins) now carry only CAM.MCLK and SD.CLK, which the ESP32 alone drives; this also removes the
old boot risk from camera D1/D2 on those pins. On U21 the control lines stay on port 0 and the floor/room
switches on port 1, as the firmware expects.

U7:

| Pin | GPIO | Was | Now |
|---|---|---|---|
| 7 | GPIO2 | CAM.HREF | CAM.D6 |
| 8 | GPIO3 | CAM.MCLK | CAM.D5 |
| 9 | GPIO4 | SD.MISO | CAM.PCLK |
| 10 | GPIO5 | SD.CLK | CAM.D4 |
| 11 | GPIO6 | SD.MOSI | LORA_IRQ |
| 14 | GPIO9 | ETH.MOSI | MIC.CLK |
| 15 | GPIO10 | LORA_IRQ | ETH.MISO |
| 16 | GPIO11 | LORA_CS | ETH.MOSI |
| 17 | GPIO12 | ETH.MISO | ETH.SCLK |
| 18 | GPIO13 | ETH.SCLK | LORA_CS |
| 19 | GPIO14 | ETH.CS | SPK.DIN |
| 21 | GPIO15 | MIC.CLK | CAM.D2 |
| 23 | GPIO17 | CAM.D6 | CAM.D1 |
| 24 | GPIO18 | CAM.D7 | CAM.D3 |
| 27 | GPIO21 | SPK.DIN | CAM.D0 |
| 36 | GPIO47 | CAM.SDA | CAM.D7 |
| 37 | GPIO48 | CAM.SCL | CAM.HREF |
| 43 | GPIO38 | CAM.D5 | CAM.SCL |
| 44 | GPIO39 | CAM.PCLK | CAM.SDA |
| 45 | GPIO40 | CAM.D4 | SD.MISO |
| 47 | GPIO41 | CAM.D0 | SD.MOSI |
| 48 | GPIO42 | CAM.D3 | ETH.CS |
| 51 | GPIO45 | CAM.D1 | CAM.MCLK |
| 52 | GPIO46 | CAM.D2 | SD.CLK |

U20:

| Pin | Output | Was | Now |
|---|---|---|---|
| 8 | LED2 | RC.TILT | EXP.PWM15 |
| 9 | LED3 | RC.ROT | RC.TILT |
| 10 | LED4 | RC.OTHR | RC.ROT |
| 11 | LED5 | LED.WH | EXP.PWM14 |
| 12 | LED6 | LED.IR | RC.OTHR |
| 13 | LED7 | LED.OTH | EXP.PWM12 |
| 17 | LED10 | MISC.OUT3 | EXP.PWM11 |
| 18 | LED11 | EXP.PWM11 | MISC.OUT3 |
| 19 | LED12 | EXP.PWM12 | EXP.PWM13 |
| 20 | LED13 | EXP.PWM13 | LED.WH |
| 21 | LED14 | EXP.PWM14 | LED.OTH |
| 22 | LED15 | EXP.PWM15 | LED.IR |

U21:

| Pin | Port bit | Was | Now |
|---|---|---|---|
| 4 | P00 | TM.CLK | PWM.OE |
| 5 | P01 | TM.DIO | PMU.IRQ |
| 6 | P02 | PWM.OE | ETH.RST_EXP |
| 7 | P03 | CAM.PWR | ETH.INT_EXP |
| 8 | P04 | LORA_RST | CAM.PWR |
| 9 | P05 | PMU.IRQ | LORA_RST |
| 10 | P06 | ETH.INT_EXP | TM.CLK |
| 11 | P07 | ETH.RST_EXP | TM.DIO |
| 13 | P10 | FLOOR.1 | ROOM.1 |
| 14 | P11 | FLOOR.2 | ROOM.4 |
| 15 | P12 | FLOOR.4 | FLOOR.1 |
| 16 | P13 | FLOOR.8 | FLOOR.4 |
| 17 | P14 | ROOM.1 | FLOOR.2 |
| 18 | P15 | ROOM.2 | FLOOR.8 |
| 19 | P16 | ROOM.4 | ROOM.2 |

The firmware pin map is updated to match but has not been compiled or run.

## Earlier routing status (20 Nov 2026, superseded by the hand placement of 21 Nov)


The grid router now stops at **50 unconnected** items (82 -> 61 -> 50). DRC is clean apart from the known
ANT1/ANT3 pad overlap; schematic parity 0. Via size is unchanged (0.6/0.3 mm) and tracks are 0.2/0.3 mm.

| Group | Count | Notes |
|---|---|---|
| RF feeds (/RF1, /RF1-ANT, /LORA1-ANT) | 8 | left for hand routing on purpose (50 ohm feeds) |
| COM and +3V3 pads | 5 | |
| Power rails (PMU.Vsys 2, Va1, Va4, U18-SW, +2V8 2, +1V5) | 8 | |
| Camera (D1, D2 x2, D4, D5, MCLK, PWDN, HREF, SDA, SCL) | 10 | long U7 to FPC1 links |
| Others | 19 | Ethernet SPI 6, USB 3, I2C.SDA 2, I2S 2, flash QSPI 2, single links |

Copper in use: F.Cu 3.0 m of track, B.Cu 1.4 m, In2 (+3V3 plane) 1.3 m in 576 segments, In1 (GND plane) 0.5 m in
120 segments, 704 vias.

How this board was made (each step on top of the one before):

1. **Parts spaced out from the chips.** 43 small passives that sat 1.0-1.4 mm from the U7 and U18 pins were pushed
   straight out to about 3 mm (82 -> 61 together with steps 3-5).
2. **Parts spread over a wider area.** About 120 small front-side parts within 20 mm of U18 and 14 mm of U7 were
   moved radially outward (factor up to 1.35 at the chip, fading to nothing at the edge of the region, 1.4 mm on
   average) and then pushed apart to at least 0.35 mm. Parts on the RF nets were not moved.
3. **Fan-out first, vias away from the chips.** Each U7/U18 signal pin gets a track that only runs outward to a
   via at least 1.0 mm outside the pad row, vias at least 1.25 mm apart. 81 of 89 pins escape this way.
4. **Both inner layers open to signals** (In2 cost 0.8x, In1 1.0x of an outer layer).
5. **Rip-up.** After every second clean-up round, each blocked connection is routed through existing tracks, the
   tracks in the way are deleted and re-routed in the next round.
6. **No straight-line limit.** The router used to give up when a route strayed more than 15 mm from the box around
   its two ends. It may now search the whole board, so routes can go the long way round or along the board edge.
   This step alone took the 61 board to 51-55; it is slow (about 2 hours per round).

Things to review on this board:

- In1 is not a solid ground plane: 0.5 m of signal track cuts slots in it. Return paths for fast signals crossing
  those slots need a look. In2 (+3V3) carries 1.3 m of signal track and is cut up in the same way.
- The PMU (U18) inductors and capacitors and the U7 decoupling capacitors are now several mm from their pins.
  The switching-regulator loops (LX/SW nodes) should be checked against the AXP2101 layout guidance.
- Short local links were routed after the fan-out and some go through vias; not checked one by one.

## Battery plan: LiFePO4 (proposal, not in the schematic yet)

Requirements: rechargeable, at least 2 hours idle plus 30 min talking plus 30 min speaker, long cycle life, low fire
risk.

### Energy estimate

| Mode | Time | Power | Energy |
|---|---|---|---|
| Idle on Wi-Fi (ESP32-S3 modem sleep, display) | 2 h | ~0.35 W | 0.7 Wh |
| Talking (Wi-Fi TX + mics + AEC) | 0.5 h | ~1.2 W | 0.6 Wh |
| Speaker (MAX98357, moderate volume) | 0.5 h | ~1.5 W | 0.75 Wh |
| Converter losses (~15%) | | | 0.3 Wh |
| **Total** | | | **~2.4 Wh** |

One 18650 LiFePO4 cell (3.2 V x 1.5 Ah = 4.8 Wh) gives about 2x margin. A 26650 cell (3.0-4.0 Ah) would give
3-5x, but needs a different holder.

### Why LiFePO4

- 2000+ cycles to 80% capacity, versus about 500-1000 for NiMH.
- It tolerates being held near full charge on standby. NiMH is worn out by the constant trickle charge a backup
  battery sits on.
- It is the safest lithium chemistry: thermal runaway is far less likely than with Li-ion/LiPo.
- One cell instead of three AA cells.

### Circuit changes needed

The AXP2101 can only charge Li-ion (4.0-4.4 V), so the LiFePO4 version needs:

1. **Charger:** a LiFePO4 linear charger with 3.6 V CV and about 0.5-1 A, with an NTC input (reuse NTC1).
   Candidates: CN3058E (ESOP-8, cheap), TI BQ25070, Microchip MCP73123. Set it to stop at 3.6 V and recharge
   below about 3.35 V, rather than float at 3.6 V, for longer life. Block charging below 0 °C.
2. **Power path:** ideal-diode OR of the 5 V input (Vdrive: PoE/USB) and the cell (for example 2 x LM66100), so the
   load runs from 5 V when it is there and from the cell otherwise.
3. **3.3 V rail:** LiFePO4 runs from 2.5 V to 3.6 V, on both sides of 3.3 V, so U1 (buck only) cannot run from it.
   Replace U1 with a buck-boost (for example TPS63802, or TPS63020 for more current) fed from the OR'd rail.
4. **Speaker amp:** the MAX98357 runs from 2.5-5.5 V, so it can stay on the OR'd rail.
5. **Monitoring:** an INA219 (I2C) on the cell for voltage and current. A LiFePO4 voltage curve is too flat for
   voltage-only fuel gauging, so firmware counts coulombs. The PMU interrupt and power key go away with the
   AXP2101. PB3 can become a normal button on U21.
6. **Protection:** use a protected cell, or add a DW01 + dual FET. Its 2.4 V undervoltage cutoff suits LiFePO4, and
   the charger already limits the top end.

This removes U18, L5-L9 and most of the 2.2 µF / 22 µF PMU capacitors, so the board area roughly balances out.
The layout keeps the AXP2101 block in place until you approve this plan.

## Firmware changes this layout needs

- Read the floor and room from U21 port 1 (see above).
- No GPIO changes: everything else keeps its schematic pins.

## Camera remap (2026-11-24)

Before, the camera data lines sat on U7's top edge (pins 15-24), to the right of USB (pins 25/26), so USB and the
camera had to cross and one of them needed vias. Now the fast camera lines (D0-D7, PCLK, XCLK/MCLK) are on the
left and bottom edges, the side facing the series resistors R88-R98 and FPC1, in the same top-to-bottom order as
the resistor column. USB runs straight up on the top layer; the camera lines reach the FPC on the top layer with no
vias. The slow lines that moved to the top edge (SD, Ethernet SPI clock and CS, I2C SDA, camera SCCB, HREF, VSYNC)
may use vias. Pin 49 (U0TXD, I2C.SCL) stays: a camera input there would fight the boot log.

(The pin table above has pins 36 and 37 swapped: pin 36 is SPICLK_N = GPIO48, pin 37 is SPICLK_P = GPIO47.)

| Pin | GPIO | Was | Now |
|---|---|---|---|
| 15 | GPIO10 | CAM.D2 | SD.CLK |
| 16 | GPIO11 | CAM.D1 | SD.MOSI (SD CMD) |
| 17 | GPIO12 | CAM.D3 | ETH.SCLK |
| 18 | GPIO13 | CAM.D0 | ETH.CS |
| 19 | GPIO14 | CAM.D4 | I2C.SDA |
| 21 | GPIO15 | CAM.PCLK | CAM.SDA |
| 23 | GPIO17 | CAM.D5 | CAM.SCL |
| 24 | GPIO18 | CAM.D6 | CAM.VSYNC |
| 27 | GPIO21 | CAM.MCLK | CAM.HREF |
| 36 | GPIO48 | CAM.D7 | CAM.D2 |
| 37 | GPIO47 | CAM.HREF | CAM.D1 |
| 43 | GPIO38 | CAM.VSYNC | CAM.D3 |
| 44 | GPIO39 | CAM.SCL | CAM.D0 |
| 45 | GPIO40 | CAM.SDA | CAM.D4 |
| 47 | GPIO41 | SD.MOSI | CAM.PCLK |
| 48 | GPIO42 | ETH.CS | CAM.D5 |
| 50 | GPIO44 | I2C.SDA | CAM.D6 |
| 51 | GPIO45 | ETH.SCLK | CAM.MCLK |
| 52 | GPIO46 | SD.CLK | CAM.D7 |

Strapping pins: GPIO45 (flash voltage) carries MCLK, which only the ESP32 drives, so the camera can't hold it high
at reset. GPIO46 carries D7, a camera output; GPIO46 only matters in download mode (GPIO0 low, where GPIO46 high is
invalid). The camera is unpowered at power-up (TCA9555 P04 is an input at reset, R14 holds Q1 off), so this only
matters if BOOT is held while the camera is on. J3 (DNP I2C pads) keeps I2C.SDA through a new label; its wire to
pin 50 was cut. The board's pad nets were synced (tools/pcb_sync_netlist.py); 116 track/via pieces on the moved
nets were removed for re-routing. Firmware: Pins.h on fw/r1-intercom.

### SD and Ethernet to the right edge (2026-11-24)

The SD card and the W5500 are lower left of U7, but their lines left from the top and right edges and crossed USB,
the flash and the camera. Now they use the right edge's free pins 6-11 (GPIO1-6): the lines leave the bottom-right
corner and run under the camera bundle without crossing it. SD is innermost (its card is higher on the board), then
Ethernet. They pass the crystal (Y1) and the antenna feed (pin 1, L3/C12): keep them a little clear there. Ethernet
MISO/MOSI also go up to the LoRa module, which needs a via or two. ETH.CS stays on the top edge (vias are fine).

| Pin | GPIO | Was | Now |
|---|---|---|---|
| 6 | GPIO1 | SD.MISO | SD.MISO (SD D0) |
| 7 | GPIO2 | SPK.DIN | SD.CLK |
| 8 | GPIO3 | ETH.MISO | SD.MOSI (SD CMD) |
| 9 | GPIO4 | ETH.MOSI | ETH.SCLK |
| 10 | GPIO5 | LORA_CS | ETH.MISO |
| 11 | GPIO6 | LORA_IRQ | ETH.MOSI |
| 15 | GPIO10 | SD.CLK | LORA_IRQ |
| 16 | GPIO11 | SD.MOSI | LORA_CS |
| 17 | GPIO12 | ETH.SCLK | I2C.SDA |
| 18 | GPIO13 | ETH.CS | ETH.CS |
| 19 | GPIO14 | I2C.SDA | SPK.DIN |

Slow camera lines: SCCB SDA/SCL and VSYNC (pins 21, 23, 24) still start right of USB and need a via under it; the
camera side of USB has only 12 usable pins for 14 camera lines. C22 (PCLK filter cap) should sit next to pin 47.

### Assembly changes for JLC (2026-11-24)

- U7's footprint attribute is SMD (its thermal vias had made KiCad call it through-hole, so the position file
  could have skipped the ESP32).
- R4/R5 (USB-C CC 5.1k) moved from the bottom to the top, beside J1 (141.0, 60.6 / 62.4): JLC assembles one side.
- BT1 (18650 holder, bottom) is excluded from the BOM and position files: fit it by hand (LCSC C2988620).
- R111/R112, 1k in series with the two front buttons PB1 (TALK) and PB7 (OFFICE), next to U22 (static protection
  for the buttons people touch). Move them with U22 when it is rotated.
- Still to fix in placement: TP141, TP2 and TP65 overlap BT1's pads (TP141 shorts COM to the battery pad).
- On the JLC order: ask for U7's thermal-pad vias to be tented/filled; expect edge rails (parts near the edge).

## Pin remap, zones and test points (4 Dec 2026)

After the parts were placed again, the pins of U20, U21, U22 and the non-camera GPIOs of U7 were re-assigned so their
ratsnest lines cross as little as possible (pairwise swaps that cut crossings first, then length, from the parts' board
positions). Ratsnest crossings among each chip's own lines:

| Chip | Before | After |
|---|---|---|
| U20 PCA9685 | 9 | 0 |
| U21 TCA9555 | 29 | 0 |
| U22 TCA9555 | 22 | 0 |
| U7 ESP32-S3 | 4 | 0 |

Rules used: the camera pins of U7 stay (their tracks are routed), as do USB, flash, the boot straps (GPIO0, 3, 45, 46),
UART0 (GPIO43 = I2C.SCL, GPIO44) and the PSRAM pins. Pins with nothing on the other end (spare PWM outputs, SETUP, TALK8,
TALK9, U21 P14, U22 P17) stay (U21 P14 and U22 P17 were used on 5 Dec, below). U21 now has outputs and inputs on both ports, so its driver in `main.cpp` writes and reads
all 16 bits. Where a series resistor was wired straight to a pin (R111, R112 on U22; R99, R100, R96 on U7) the wire was
split: the resistor keeps its net label and the pin got a short wire with the new one. The firmware follows in
`board/Pins.h` and `board/Panel.h`. Net names are unchanged: net /BTN.DOWN is still PB5 (the OFFICE cap) and
/BTN.OFFICE is PB7 (DOWN).

U7 ESP32-S3:

| Pin | Function | Was | Now |
|---|---|---|---|
| 6 | GPIO1 | SD.MISO | ETH.MISO |
| 7 | GPIO2 | SD.CLK | RADAR.TX |
| 9 | GPIO4 | ETH.SCLK | SD.MISO |
| 10 | GPIO5 | ETH.MISO | SD.CLK |
| 11 | GPIO6 | ETH.MOSI | ETH.SCLK |
| 12 | GPIO7 | ESP.MIC.SD | ETH.MOSI |
| 13 | GPIO8 | ESP.I2S.WS | ESP.MIC.SD |
| 14 | GPIO9 | MIC.CLK | ESP.I2S.WS |
| 15 | GPIO10 | RADAR.TX | SPK.DIN |
| 16 | GPIO11 | LORA_CS | MIC.CLK |
| 17 | GPIO12 | I2C.SDA | ETH.CS |
| 18 | GPIO13 | ETH.CS | LORA_CS |
| 19 | GPIO14 | SPK.DIN | ESP.MIC.SCK |
| 22 | XTAL_32K_N | ESP.MIC.SCK | I2C.SDA |

U20 PCA9685:

| Pin | Function | Was | Now |
|---|---|---|---|
| 6 | LED0 | RC.PWR | MISC.OUT2 |
| 7 | LED1 | RC.PAN | RC.PWR |
| 8 | LED2 | RC.TILT | RC.PAN |
| 10 | LED4 | RC.ROT | RC.TILT |
| 11 | LED5 | RC.OTHR | RC.ROT |
| 15 | LED8 | MISC.OUT1 | RC.OTHR |
| 16 | LED9 | MISC.OUT3 | LED.WH |
| 17 | LED10 | MISC.OUT2 | LED.IR |
| 20 | LED13 | LED.WH | LED.OTH |
| 21 | LED14 | LED.IR | MISC.OUT1 |
| 22 | LED15 | LED.OTH | MISC.OUT3 |

U21 TCA9555 (0x20):

| Pin | Function | Was | Now |
|---|---|---|---|
| 4 | P00 | PWM.OE | LORA_RST |
| 5 | P01 | PMU.IRQ | CAM.PWR |
| 6 | P02 | ETH.RST_EXP | TM.DIO |
| 7 | P03 | ETH.INT_EXP | TM.CLK |
| 8 | P04 | CAM.PWR | FLT.RC |
| 9 | P05 | LORA_RST | FLT.IR |
| 10 | P06 | TM.CLK | FLT.OTH |
| 11 | P07 | TM.DIO | FLT.WH |
| 13 | P10 | FLT.M3 | PWM.OE |
| 15 | P12 | FLT.M2 | PMU.IRQ |
| 16 | P13 | FLT.OTH | ETH.RST_EXP |
| 18 | P15 | FLT.IR | ETH.INT_EXP |
| 19 | P16 | FLT.WH | FLT.M3 |
| 20 | P17 | FLT.RC | FLT.M2 |

U22 TCA9555 (0x21, buttons):

| Pin | Function | Was | Now |
|---|---|---|---|
| 4 | P00 | BTN.TALK1 | BTN.VOL_DOWN |
| 5 | P01 | BTN.MODE | BTN.VOL_UP |
| 6 | P02 | BTN.UP | BTN.TALK1 |
| 7 | P03 | BTN.DOWN | BTN.TALK11 |
| 9 | P05 | BTN.OFFICE | BTN.TALK10 |
| 13 | P10 | BTN.TALK10 | BTN.MODE |
| 14 | P11 | BTN.TALK11 | BTN.DOWN |
| 15 | P12 | BTN.TALK12 | LORA_IRQ |
| 17 | P14 | LORA_IRQ | BTN.TALK12 |
| 18 | P15 | BTN.VOL_UP | BTN.OFFICE |
| 19 | P16 | BTN.VOL_DOWN | BTN.UP |

**Later move (5 Dec 2026): W5500 lines to U22.** The W5500's reset and interrupt ran from U21 (top left) to R27/R26
(bottom middle), about 70 mm. They now come from U22, about 30 mm, and LORA_IRQ takes U21's spare P14 (U19 is at the
top, nearer U21):

| Chip | Pin | Function | Was | Now |
|---|---|---|---|---|
| U21 | 16 | P13 | ETH.RST_EXP | spare (EXP.P13) |
| U21 | 17 | P14 | spare (EXP.P14) | LORA_IRQ |
| U21 | 18 | P15 | ETH.INT_EXP | spare (EXP.P15) |
| U22 | 15 | P12 | LORA_IRQ | ETH.INT_EXP |
| U22 | 20 | P17 | not connected | ETH.RST_EXP |

U22 P17 is U22's only output; firmware sets its latch high before making it an output, so the W5500 is never held in
reset by accident (at power-up the pin is an input with the TCA9555's pull-up, as on U21 before). Firmware:
`pins::exp2` in `board/Pins.h`, `ethReset()` in `main.cpp`. ETH.CS stays on GPIO12: it frames every SPI transfer, which an
I2C expander is far too slow for.

**SD remap (5 Dec 2026).** With R23/R25 moved next to U7 and the SD lines routed from the card on F.Cu (top to bottom
CMD, CLK, D0), U7's SD pins were put in the same order so the lines go straight in without crossing or vias:

ETH.MISO moved up beside the other two SPI lines (it goes up to U19 with them), and the SD lines and RADAR.TX each moved
down one pin:

| Pin | GPIO | Was | Now |
|---|---|---|---|
| 6 | GPIO1 | ETH.MISO | RADAR.TX |
| 7 | GPIO2 | RADAR.TX | SD.MISO (D0) |
| 8 | GPIO3 | SD.MOSI (CMD) | SD.CLK |
| 9 | GPIO4 | SD.MISO (D0) | SD.MOSI (CMD) |
| 10 | GPIO5 | SD.CLK | ETH.MISO |

Pins 11 (ETH.SCLK) and 12 (ETH.MOSI) are unchanged. Firmware: `SPI_MISO = 5`, `RADAR_RX = 1`, `SD_CMD = 4`, `SD_CLK = 3`,
`SD_D0 = 2` in `board/Pins.h`. GPIO3 (the JTAG-source strap) now carries SD CLK, pulled up by R31; the strap is ignored
unless its eFuse is burned. ETH.MISO has no room for a via to the right of pin 10 (R23 and the SD lines), so its first
via goes under U7 beside the ETH.SCLK and ETH.MOSI vias.

Zones redrawn for the new positions of the Ethernet, PoE and power parts:

| Zone | Layers | Outline (mm) | Purpose |
|---|---|---|---|
| PoE isolation (rule area, no pour) | F.Cu, In1, In2, B.Cu | 10 points: x 128.9 (under the middle of T1 and U14) to 146.3, from y 118.0 down; at y 136.9 it steps left to x 124.6 (between U14 pin 1 and J9 pin 1), at y 141.5 to x 117.38 (between the COM and FGND1 pads of C59/C62); right edge x 148.17 below y 145.0 (between the FGND1 and COM pads of C60/C63); bottom past the board edge | keeps the planes out from under the line side: T1 cable side, U14 pins 5-8, D5-D7, C107, R59-R62, C65, C68, J9. J9's shield (FGND1) and the FGND1 pads of C59/C60/C62/C63 are inside too; the design rules count FGND1 as logic side, so this only keeps pour off them |
| 3V3A island, net +3V3A | In2 | x 99.0-122.2, y 123.0-130.6, notched at the top-left corner | all 13 +3V3A pads; the notch keeps TST-R12's +3V3 pad over the +3V3 plane |
| Vsys island, net /PMU.Vsys | In2 | x 58.0-81.3, y 133.1-149.1, notched at x 64.5-66.5 down to y 137.9 | all 16 Vsys pads; the notch keeps TST-R29's +3V3 pad over the +3V3 plane |

Kept as they are: the ANT1 and ANT3 keep-outs (both antennas are still where the keep-outs are) and the camera heatsink
rule area (FPC1 and the heatsink pad have not moved). No zone was found that no longer serves a part, so none was removed.

**Isolation gap to check:** U14 pin 1 (/POE_5V, DC side) is 1.4 mm from J9 pin 1 (line side) at y 137.8-139.0. The
boundary runs between them, but 1.4 mm is little for the 1500 V test; moving J9 or U14 apart would help.

Test points parked right of the board (TP47, TP49, TP56, TP57, TP63, TP85) now carry `<net>_DISABLED_<ref>` nets like the
others, so they show no ratsnest. Schematic parity lists them, as it does the other parked test points.

## Ethernet and I2S routing (5 Dec 2026)

Hand-routed by script (the rules-based router found no path for these nets).

- **U7 to the LoRa module U19 (ETH.SCLK, ETH.MOSI, ETH.MISO).** From the three vias under U7 the lines run up the B.Cu
  corridor between MIC.CLK (x 123.5) and MIC.SD (x 125.25): SCLK x 123.856, MOSI 124.188, MISO 124.719. Leaving U7 the
  order is MOSI, SCLK, MISO; U19 needs SCLK, MOSI, MISO, so MOSI hops over SCLK on F.Cu above U7 (vias at 124.8, 97.6
  and 126.0, 96.6). U7's back ground pad reaches x 123.45, so nothing passes left of the vias. At y 71-74 the lines
  change to F.Cu and fan out to U19's pins 10-12.
- **ETH.CS**: U7 pin 17 straight up into R22.
- **U9 (W5500).** Its SPI pins face away from U7, into a 1.2 mm gap beside R24/C37, so pins 32, 33 and 35 drop through
  vias just inside the pin row (SCS 109.25, 129.1; MOSI 110.05, 130.79; SCLK 110.85, 129.79) and continue on B.Cu under the chip. R24 to
  pin 34 on F.Cu. R26 and R27 traded places so INT (pin 36, round the corner) and RST (pin 37, straight down) reach their
  resistors without crossing.
- **ETH.INT_EXP / ETH.RST_EXP** (U22 to R26/R27): on F.Cu, down from U22, along y 124 under PB7, down between J21 pads
  4 and 5, along y 136. To keep them from crossing, U22's two lines were swapped: RST on pin 15 (P12), INT on pin 20 (P17);
  firmware `pins::exp2` follows. They pass under U22 pins 16-19 (RADAR.OUT, BTN.TALK12, BTN.OFFICE, BTN.UP), which will
  need vias to get out.
- **I2S.SCK / I2S.WS** (R96/R100 to the amp U15): F.Cu across the MIC.SD diagonal, B.Cu straight up at x 127.9 and
  129.5, F.Cu into U15 pins 16 and 14 (the SCK via sits in the 1.0 mm gap between JP5 and JP6).

- **U7 side to U9 (SCS, ETH.SCLK.W5500, ETH.MOSI.W5500, the ETH.MISO branch to R24).**
  - SCS leaves R22 over the top of U7 on F.Cu at y 95.9, between I2S.SCK and the MOSI hop, then drops to B.Cu at
    (127.15, 97.55).
  - B.Cu columns run down the right of U7 (MISO x 126.6, SCS 127.15, MOSI 127.85, SCLK 128.6). Each makes one
    45-degree jog left under Y1, passing the COM via at (127.05, 107.6), to vias at y 116.9 (x 121.4 to 123.8).
  - An F.Cu band runs left under PB4, top to bottom MISO, SCS, MOSI, SCLK at y 117.55 to 118.6. Left of PB4 the
    top three step up 0.2 mm so C39's COM pad keeps its thermal spokes.
  - B.Cu columns then run down under U9 to the pin vias. MISO comes up at (106.4, 129.2) and goes into R24.1 on F.Cu.
  - Script: `tools-scratch/hand_eth4.py`. All Ethernet and I2S lines are now routed.

## Power area, bottom left (5 Dec 2026)

Hand-routed by script (`tools-scratch/hand_pm1.py`); the rules-based router timed out here.

- **TLV62568 buck (U1).**
  - VIN: from TST-R1 down the left of TST-R2 into U1 pin 4, with C1 beside it and R3 off C1.
  - SW: U1 pin 3 to L1 pin 1 (0.6 mm).
  - Output: L1 pin 2 to C8, a sense line along y 131.4 to the divider top R76, and a B.Cu hop to TST-R2.
  - Divider: R76 to R74 on F.Cu, R74 to R75 on B.Cu, R75 to U1 FB and R9.
  - EN: a via in the gap under U1, then B.Cu to R3.
  - U1's ground pin has a via under the part.
- **D10/R53** joined. R53 and TST-R2 each have a +3V3 via to the VCC plane.
- **Vdrive:** TST-R1 to R108 on F.Cu (0.6 mm). From R108 a 0.6 mm F.Cu track runs east along y 124.9, down x 85.6
  and back west along y 149.0 to TST-R28.
- **Ground vias** for C1 and R9, whose pads the new tracks hem in.
- **Schematic fix (same day):** DCDC1 and DCDC4 were wired backwards. LX1 (pin 22) and LX4 (pin 8) were on the
  output nets and FB1/FB4 on the inductors. L8 and L6 moved up one pin row, so LX1/LX4 now go to the inductors
  (nets Net-(U18-LX1), Net-(U18-LX4)) and FB1/FB4 to /PMU.Vo1 and /PMU.Vo4.

### AXP2101 (U18) placement and routing

Script: `tools-scratch/pm_place_route.py`.

- **U18 moved 4.15 mm east.** BT1's large B.Cu pad (x 58.4-66.0, y 138.3-143.4) is under the old left side, so no
  via could go there. BT1 also has a 2.4 mm hole at (70.23, 135.34) just above U18.
- **Top (LDO outputs):**
  - The ten top pins run straight up between the BT1 hole and PB5. The two Vsys pins (17, 13) drop to vias at
    y 137.0 on the way.
  - The eight 2.2 uF LDO caps sit in pin order in one row at y 130-131 (C83 Vd1 ... C87 Vd2), each with a COM via
    above.
- **West:**
  - Vsys 23/24 go to a via at (70.3, 140.1), with C93 beside it.
  - DCDC1: L8 is upright at x 66.9, with C78 and TST-R29 beside it. TST-R29's +3V3 pad has a via north of the Vsys
    island.
  - DCDC2: L7 and C77 sit over BT1 on F.Cu.
  - VBACKUP, VRTC and PWROK step down to J15, C90 and D15/R67.
  - PWRON drops to B.Cu and runs along y 137.5 to PB3.
- **East:**
  - Vcpu goes to C86.
  - DCDC4 (L6) and DCDC3 (L5) sit side by side, with FB4 around the top of L6 and FB3 under L5.
  - C76, C75 and C91 sit in a column at x 83.4. C73 (VREF) and D14/R66 (CHGLED) are below.
- **South:**
  - Bottom-row fan-out to vias: TS, BAT, two Vsys, IRQ, SCL and SDA.
  - DCDC5: L9 with C95/C97 along the board edge.
  - VBUS goes to C74 and TST-R28.
  - BAT runs on B.Cu into BT1's pad. J14 joins BT1 on B.Cu, and C96 has a via into BT1's pad.
  - TS runs on B.Cu to J16 and NTC1.
  - The Vsys/COM caps C89, C92, C94 and C88 sit in a row at y 148.95, each pad with its own via.
- **I2C pair:** SDA/SCL vias under U18's bottom-right corner, then B.Cu east along y 145.5/146.2 and up
  x 80.2/80.53. IRQ ends at a via (its run to U21 is outside this area).
- **Vsys island** (VCC layer) widened east from x 81.3 to 85.0 for the east-side Vsys vias.
- Everything in the area is connected except IRQ, which goes to U21 outside the area. J15's ground pin shows a
  starved-thermal warning; it reaches the inner GND plane.

## PoE / Ethernet line side, bottom right (5 Dec 2026)

Script: `tools-scratch/poe_route.py`. DRC enforces the 2.5 mm barrier rule on every pass.

- **Fixed, not moved:** J9, T1, U14, D5, D6, C59/C62 and C60/C63.
  - C60/C63 and C68 keep their COM pads outside the "PoE isolation" no-pour area. That area has no pour on any
    layer (the inner GND plane too), so a COM pad inside it would be cut off.
- **J9 to T1:** TD_P, TD_N, RD_P and RD_N go up under T1's body (x 128.3-130.1), 2.5 mm clear of T1's logic-side pins.
  They enter pins 16, 14, 11 and 9 from inside.
- **Centre taps:** TXCM and RXCM go to D6.
- **Spare pairs:**
  - VN runs on F.Cu to D5 pin 3.
  - VP drops through a via between J9 pins 4/5 and runs on B.Cu to D5 pin 4 and to R60, because it has to cross RD_N.
- **Termination:**
  - R59 and R60 sit between D6 and D5.
  - TERM runs north under D6 to R61/R62, which sit above D6. TERM2 goes to C68, whose COM pad is at the board edge.
  - TERM also runs south under D5 and between D7's pads to C65. C65 is upright, with its FGND pad at J9's right
    shield tab.
- **Bridge outputs:**
  - BR_P goes from D6 straight down to D5 and C107, then to D7. It reaches U14 pins 5/6 on B.Cu.
  - BR_N runs down a spine at x 146.0 from D6 and D5. It reaches U14 pins 7/8 on B.Cu, together with C107.
  - D7 is turned round so its BR_N pad sits over U14 pin 8, with a via in the pad.
- **Shield:**
  - C65, C60 and C63 join J9's right tab. C59/C62 join the left tab.
  - The two tabs are also linked on B.Cu along y 147.3.
- **PoE 5 V:** U14 pins 1/2 (back) go through a via to C64, C61 and D11, and D11 to TST-R25. VBUS from TST-R25 leaves
  the area.
- **Moved:** R59, R60, R61, R62, C65 and C68 to the positions above. D7 is turned round in place.
- **W5500 to T1 (logic side):** routed with a small local grid router, `tools-scratch/lrouter.py` (job file
  `w5job.json`; extract.py and apply_routes.py read and write the board). No parts moved.
  - U9's right-side power pins 3, 4, 8, 9 and 11 have vias just inside the pin row.
  - TD_OUT_N crosses the receive lines on B.Cu (two vias). TD_OUT_P runs on F.Cu up x 121.95 to R46/T1 pin 1.
  - RD_OUT_P goes to R49/C51. RD_OUT_N goes under U9's body and out at its corner to R48/C50. It is about 5 mm
    longer than RD_OUT_P, which is harmless at 100 Mbit.
  - Centre taps: C52 and R45 to T1 pin 2; R49, R48 and C53 to T1 pin 7.
  - R36 to EXRES1. The passives' +3V3A and COM pads each have a via.

## Microphones (5 Dec 2026)

Routed with the local router (`tools-scratch/lrouter.py`, jobs `mic16_job.json`, `mic17_job.json`, `sck_job.json`).
No parts moved.

- **U16 (MIC.R) and U17 (MIC.L):**
  - Each mic's supply runs through its TST-R (TST-R26, TST-R27) to C69/C70.
  - The L/R select pin goes to JP7/JP8, and the jumper's other side to TST-R20/TST-R21.
  - Each COM pad and +3V3 pad has a via.
  - MIC.CLK and MIC.SD already reached both mics.
  - A keep-out along the top board edge keeps the vias clear of it.
- **ESP.MIC.SCK:** U7 pin 19 to R96 (the I2S clock series resistor), which was still open.

## Top edge digital lines (5 Dec 2026)

Routed with the local router (`tools-scratch/lrouter.py`). No parts moved. The final copper is in `top_final.json`.

- **Display:** U11 (TM1637) to DISP1 (11 lines), with TM.CLK/TM.DIO, their pull-ups and caps, and the U11 supply
  network. The display's pin order is crossed against TM1637's, so the lines swap layers under U11.
  - The working order is in `disp_esc_7.json`; other orders leave one or two pads boxed in. Escape vias were
    tried on the display pads, but the final routes don't use them, so they were removed.
- **Servo lines:** U20 to R104-R107 and J5-J8 (RC.PAN, RC.TILT, RC.ROT, RC.OTHR), plus RC.PWR, PWM.OE, FLT.RC and
  MISC.OUT2.
- **Other lines:** the Q2 enable/input, LORA_CS (R115), LORA_RST and LORA_IRQ to U19, the volume-button lines, and
  the USB CC pins.
- **Ground pads:** the new tracks cut several COM pads off the pour (U20 pins 24/25, U21 pins 2/3/21, C47, C120).
  Each got its own via; `fix_job.json` reroutes LORA_RST, LORA_IRQ, MISC.OUT2, PWM.OE and FLT.RC after them.
  - The U11 supply link from R39/TST-R14 to C43 runs above TST-R14, which leaves room for C47's ground via.
- **Not routed:** LORA_CS from U7 pin 18 up to U19 (outside this band). Power, LED and RF nets in the band were
  left alone.

## VBUS (5 Dec 2026)

VBUS runs on the inner VCC layer (In2), 0.6 mm wide, round the outside of the board. This replaces the first
F/B route (backup in `tools-scratch/before-vbus-20261205`).

- **Path on In2:** from the USB end down the right edge, then along the bottom edge to the power area. About
  152 mm on In2 (`tools-scratch/vbus_in2.json`). The +3V3 plane pulls back from it.
- **Vias to the parts:** four, at (147.31, 80.39) by USB, (116.2, 144.1) by the PoE module, (98.59, 133.07) and
  (69.3, 127.0) in the power area. Short F/B stubs join them to D1/R50/TST-R3, TST-R25, R114/J22 and R108
  (`tools-scratch/vst_job.json`, 12 mm on F.Cu, 4 mm on B.Cu, 3 more vias).
- **Via spots** were picked clear of copper on every layer. One early spot sat on an F.Cu INT_EXP track and KiCad
  merged the two nets.
- **Ground vias:** C54, C55 and C67 (by the amp U15) have their own COM vias from the first route; they stay.

## Five longest open nets (5 Dec 2026)

Routed with the local router after VBUS (`tools-scratch/five_job3.json`):

| Net | F.Cu | B.Cu | Vias |
|---|---|---|---|
| PMU.IRQ (U21.15 to the AXP2101 via by U18) | 46 mm | 24 mm | 3 |
| CAM.PWR (U21.5 to R15) | 49 mm | 7 mm | 2 |
| BTN.VOL_DOWN (R119 to U22.4) | 45 mm | 3 mm | 4 |
| RADAR.TX (U7.6 to J22 and R113) | 14 mm | 33 mm | 3 |
| EXP.INT (U21.1 to U22.1) | 14 mm | 28 mm | 2 |

- **PMU.IRQ:** U18 pin 38 is too boxed in to start from, so it goes to the via (75.4, 145.3) that already joins
  that pin.
- **Ground vias:** C39, R28, R79, R8 and U5 pin 1 got their own COM vias because the new tracks cut them off the
  pour.

## Vdrive on the inner VCC layer (5 Dec 2026)

Vdrive runs on In2, 0.6 mm wide, about 222 mm, hugging the board edges (`tools-scratch/vd_in2_job2.json`).

- **Path:** from the power area (via by TST-R1) up the left edge, across the top edge, then down at about x 138 to
  the right-side group (R40, JP3, TST-R16, TST-R18). Short branches reach the left-middle group
  (TST-R22/23/24/30/32/31) and TST-R17 at the top left.
- **Vias:** nine, one per part or group, each joined to its pads by a short top/bottom stub (0.4 mm). The four
  right-side parts are linked on F.Cu and share one via.
- **Why the top edge:** the shortest way to the right-side group crossed the middle of the +3V3 plane at y 78 and
  would have left a long slot under bottom-layer signals. A keep-out makes it go round the top instead.
- **Router fixes:** a keep-out outside the routing box used to wrap round and block the whole grid. Square
  through-hole pins on In2 are now treated by their corners.

## Speaker amp block (5 Dec 2026)

Routed with the local router on VM105 (`tools-scratch/spk_job4.json`).

- **Routed:** SPK.OutP and SPK.OutN from U15 to C66/C67 and the jack CN1 (0.3 mm, the widest that leaves U15's
  0.5 mm-pitch pins), the amp supply (C54, C55, TST-R18), the gain jumpers JP3–JP6 with R40/R41, MODE (R43,
  TST-R16), the three test points and I2S.WS from U7 to R100.
- **Placement:** C67 moved 0.5 mm right, and its old ground via (which sat across OutN's way out of U15) was
  removed. C67's ground now goes to the via by C55.
- **Ground:** U15 pins 11, 15 and the exposed pad share one ground via at (131.2, 85.25).
- **Keep-out:** CN1 has a board-edge cut-out at 140.2–141.7 x 85.25–86.75; tracks keep 0.5 mm off it.
- **Still open:**
  - SPK.DIN from U7 pin 15. That pin is boxed in by the MIC.CLK escape from pin 16 and the Ethernet/I2S lines
    above U7.
- **J10/J20 fix (schematic):** a stray `SPK.OutPS` label sat on U15's OUTN wire and merged the two nets, so both
  pins of J10 and J20 were on OutN. The label is removed. Now SPK.OutPS = CN1 pins 5/6 + J10.1 + J20.1 (the
  speaker feed through the jack's contacts), and SPK.OutN = U15.10, C66, CN1.1, J10.2, J20.2. Both are routed
  0.3 mm. CN1 pins 5/6 being the tip's normally-closed switch is taken from the schematic; check it against the
  PJ-316C-6A drawing.

## Batch routing, 5 Dec 2026 (evening)

Routed with the local router on VM105 (job files and scripts in `tools-scratch/`). Open links went from 202 to 36,
with DRC errors still at the original 15.

- **Plane hookups:** every +3V3, +3V3A and COM pad now reaches its plane (KiCad connectivity check).
  - +3V3 vias stay out of the two In2 islands; +3V3A vias stay inside its island.
  - FPC1.15 and C21 needed room. CAM.PWR between y 90.9 and 104.4 was rerouted, and CAM.HREF's bend by C21 moved
    by up to 0.9 mm.
- **Q3–Q8 outputs:** IN/OUT and RC.VDD at 0.4 mm, EN and FLT lines at 0.2 mm.
  - U21's bottom pins 19–21 have fixed straight escapes (FLT.M3, FLT.M2 and the pin 21 ground via straight below
    its pin).
  - 7SEG.SEG2/SEG3, I2C.SCL and LORA_IRQ were cut near U21 and reconnected.
- **U22 buttons:** all lines routed. BTN.TALK10's via above U22 pin 12 moved so that pin reaches ground.
- **Remaining power and signal nets** at 0.3 mm (power) or 0.2 mm (signals). U12's footprint asks for 0.2 mm
  clearance, so BTN.UP keeps 0.21 mm from it.
- **Still open:**
  - CHIP_BOOT, CHIP_PU, OSC_OUT, CK_XTAL1, U9-TOCAP, +2V8 (FPC1 pins 4/11), Net-(C3-Pad1), Net-(D4-Pad1),
    Net-(U3-VBUS), SPK.DIN and LORA_CS: pins boxed in round U7, U9 and FPC1.
  - ANT1 and ANT3 feeds: left for impedance-controlled routing.
  - 18 COM items: loose bits of ground fill, not pads.
- **Router fixes in this pass:**
  - Targets at track ends only count on layers that really have copper there.
  - A blocked pad marks the net failed instead of stopping the run.
  - Plane hookups can end at an existing via.
  - Inner-layer tracks keep vias off them.

## Routing finished (6 Dec 2026)

- **Tidy:** the 64 nets made by the grid router were simplified from 1477 to 625 segments (each chain straightened
  within 0.08 mm, pads, vias and junctions fixed). Older hand-shaped routes were left as they were. Two dangling
  MIC.SD pieces were removed.
- **Hand routing (owner):** LORA_CS, SPK.DIN, CHIP_PU, CHIP_BOOT, OSC_OUT, C3, +2V8, D4, U9-TOCAP, CK_XTAL1 and
  U3-VBUS, round U7, U9 and FPC1.
- **Antenna ends:** ANT1 pad 2 to R86 and ANT3 pad 2 to C106 by short direct tracks. These are the antennas' far
  ends (to ground through a tuning part), not the 50 ohm feeds.
- **Ground:** C37, X1 pins 2 and 4, and C40 got their own COM vias.
- **Mounting holes:** moved onto the board by the owner (H1 97.4, 84.2; H2 135.4, 53.8; H3 62.6, 116.2 and
  112.0, 144.0). Two holes are both named H3.
- **DRC:** every net is connected. The 15 errors are the placement items listed before (U19 dual-net pads,
  courtyard overlaps, J9 edge clearance, C23 in a rule area, two footprint-type mismatches). The 15 open items
  are COM fill scraps: KiCad's connectivity check shows every pad on its plane; removing floating islands in the
  COM zone settings would clear them.
- **3D:** every part's 3D model resolves; a full board STEP is on M: (`exports/board_20261206.step`).
  `enclosure/board_features.json` is refreshed from this board and the three case versions are rebuilt for it
  (see `case_and_cost_notes.md`, "6 Dec rework").

## USB and RF routing (4 Dec 2026)

Placed and routed by script; the rest of the board is still for the router.

- **USB parts.** R11 (D+) and R10 (D-) sit straight beside J1, U3 (USBLC6) left of them with each line passing
  straight through it (D+ pins 3 to 4, D- pins 1 to 6, joined under the part), TST-R3 below U3. U3's ground pin has a
  via under the part. U3 moved 1 mm down to clear U19's courtyard.
- **USB at J1.** The USB-C pads alternate D+, D-, D+, D- (B6, A7, A6, B7). D+ joins on the top layer; A7 drops to
  the bottom with a via and comes back up beside R10, where B7 joins it. All vias are 0.6/0.3 mm (house rule).
- **USB to U7.** After U3 the pair drops to the bottom layer, runs at 45 degrees and straight down under the
  board (over the In2 plane), and comes up through two vias just above U7 pins 25/26. Tracks are 0.2 mm, about
  1.2 mm apart: the ESP32-S3's USB is full speed (12 Mbit/s), so the pair is not impedance-matched. CC, VBUS and
  ground at J1 are not routed.
- **2.4 GHz feed.** U7 pin 1 (0.2 mm for the first 0.65 mm, clear of pin 2), C12, L3, then 0.38 mm down past
  RST2/BOOT1, along y 109.3, 45 degrees down to C15 and ANT1. About 26 mm.
- **915 MHz feed.** U19 pin 1, 45 degrees up past C13, along y 66.3, into C104 from below, R85, C105 and ANT3.
  About 16 mm.
- **Ground fence.** 34 ground vias beside the feeds at 1.5 mm pitch, 1.05 mm from the centre line, wherever they
  clear pads and tracks; none inside the antenna keep-outs.
- **Checked:** DRC with zones refilled shows no copper errors and no unconnected items on these nets. Not
  checked: the impedance with the board house's calculator, and anything on a real board.
