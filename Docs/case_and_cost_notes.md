# Case and JLC cost notes (23 Nov 2026)

Suggestions for the 3D-printed case and for lowering the JLCPCB order cost. Board positions are from
`ESP32S3_Audio_Cam_POE.kicad_pcb` in KiCad coordinates (mm; the board is 100 x 100 mm, from 50, 50 to 150, 150).
Positions updated 6 Dec 2026 for the single-sided layout.

## 3D case

### Sound (matters most for echo)
- **Separate, sealed chambers** for the speaker and for each mic; gasket (foam or TPU) between the case and the
  board around each mic port. Sound reaching a mic through the inside of the case can't be cancelled well.
- **Mic ports over U16 (61.0, 53.1) and U17 (126.8, 53.5)**, top corners, about 1 mm holes with acoustic mesh.
  Check the MSM261DGT003 datasheet for which side its port is on (top or through the board) before placing them.
- **Speaker away from the mics, facing the room.** It plugs into J10 (138.1, 83.1) on the right (or J20). A speaker
  at the bottom centre puts both mics about 100 mm from it (`firmware/tools/echo_predict.py --speaker X,Y`). In a
  classroom the reverb dominates, so this helps less than the sealed chambers (see `echo_prediction.md` on the
  firmware branch).
- **A closed back volume for the speaker** (30-50 cm3 for a 40-50 mm speaker); an open back sounds thin and leaks
  sound into the mic chambers.
- Re-run auto-tune after the board goes in the case (`unit_tool.py tune auto`).

### Front panel
- **Display window** over DISP1 (79.0-117.0 x 52.1-73.9), with a smoked or tinted insert.
- **Caps through the face** (each over its own switch, the labels are also on the board's silk):
  TALK PB11 (55.0, 122.0) at the left, OFFICE PB7 (87.8, 122.0) 33 mm right of it, and LOCKDOWN PB4 (117.5, 116.3)
  under the clear lid (layout of 6 Dec 2026; TALK and OFFICE are that far apart so the wrong one is not pressed by
  mistake). VOL+ PB13 (89.5, 80.55) and VOL- PB14 (106.3, 80.55) below the display, and in the office case QUIET
  PB10 (55.0, 109.8) above TALK.
- **Under the cover:** SETUP PB2 (71.4, 122.0), MODE PB1 (71.4, 109.8), UP PB12 (87.8, 109.8), DOWN PB5
  (79.6, 134.2), POWER PB3 (53.6, 138.1) for the AXP2101, RESET RST2 and BOOT BOOT1. No version of the case has a
  cap or a hole over SETUP, so the room number can only be changed with the front cover off. The board's silk
  names each switch by its function. The lid's neck is 11 mm wide so its right clip clears the status light, the
  light has no engraved ring, and the red button's guide is cut back round the 2-pin header J3.
- **Display window** (`display_window`, 6 Dec): a pane of 2 mm clear acrylic, laser cut from the same sheet as the
  lid (`display_window.dxf`), dropped into a pocket in the face from the front and glued at two corners. It rests
  on the box that goes down to the display, so a poke goes into the pane and the box, not into the LED digits.
- **Inner plate** (`inner_plate`, 6 Dec): a 1 mm printed sheet over the board, under the cover. With the cover off
  you see the plate and not the electronics. It has holes for the four setup switches, with SETUP, MODE, UP and
  DOWN engraved beside them, and cut-outs for the cap stems, the display, the jacks, the camera and every part
  taller than 2.5 mm (taken from the board's STEP export by `board_tall.py`). It stands on three collars round
  the heads of the board's screws and lifts straight off. RESET, BOOT, POWER and the test links are under it.
- **Room number** printed or engraved on the front, and on the inside of the camera cover (the cover self-test
  reads it).

### Camera
- Lens opening in front of FPC1's camera, with the **servo-driven cover** (PCA9685 output) and its closed position
  over the printed room number.
- The camera lies on the bare COM heatsink pad: leave room for a thermal pad, and a short air path.
- An IR-clear window if the IR LED (LED.IR) is used for night images.

### Mounting, heat, access
- Fits a single-gang box or surface mount; the RJ45 (J9, 129.3, 142.6) enters from the bottom edge, lower right.
- **PoE module U14 and the bridge diodes get warm:** vents low and high on that side, away from the mic chambers.
- Access with the cover off: USB-C J1, the microSD slot CARD1 and the audio jack CN1 (all on the right edge), the
  battery holder BT1 on the back (along the left side).
- **ASA** for the ordered cases (does not yellow or turn brittle with age; JLC3DP prints it in black or white). PETG for prototypes, not PLA or ABS. Tamper-resistant screws for hallway units.

### Three versions of the case (28 Nov; reworked for the Dec 2026 board on 6 Dec)

**6 Dec rework** (`case_clam.py`, all three versions rebuilt; the script's fit check shows no new interference):
- Every cap and opening comes from `board_features.json` (run `board_features.py` after a layout change): OFFICE is
  now PB5's own position, not a fixed one.
- TALK and OFFICE caps are 10.5 x 9.5 mm (were 14 mm wide): TALK is 16.4 mm from LOCKDOWN and must clear the lid.
- The face is flat and 2.3 mm further out (FRONT_H 9.4 mm, over the RJ45 jack's 8.85 mm), so there is no raised step
  over the jack: the jack moved to the lower right, under where OFFICE now sits.
- The audio jack opening is in the right wall (CN1 moved to the right edge).
- Camera shutter: the lens opening is 10 mm and the paddle disc 11.6 mm (were 12 and 15), because TALK's cap is
  14 mm from the lens. The paddle now turns UP to open and on to the flag position, away from TALK; the left wall's
  slot runs from y 23.5 to 56.5 (case y) for it, and the cover is cleared along its whole swing.
- The people sensor sits left of the RJ45 plug (case x 50), the cable hole in the back plate and the knock-out are
  under the plug, and the mobile coupler is left of the plug (case x 47.5).
- **Board hole H3** moved on 6 Dec from behind the battery holder to (112.0, 109.0), beside the LOCKDOWN button, so
  the case has four posts again and the hardest-pressed button has a post right behind it.
- Every cap has two stop legs either side of its switch, so a hard press goes into the board, not the switch. The red
  cap's right foot is cut back to 1.05 x 1.55 mm so it misses two vias (ETH.MISO, ETH.CS.W5500) beside PB4. The
  switch travel the stop is set for (0.25 mm) is assumed, not measured: check the click comes before the stop.
- The cable opening in the back plate is a wide rectangle (case x 26 to 90, 26 mm tall) from behind the plug far to
  the left, so the cable can leave the wall on the left and reach the jack at an angle with a service loop.
- Not test printed or fitted.

`enclosure/case_clam.py` builds one of three versions, chosen with the environment variable `CASE_VARIANT`:

- **room** (default, `out_clam/`): the classroom unit.
- **office** (`out_clam_office/`): one more small round button, **QUIET**, over PB10 above TALK. It needs one more printed part, `clam_quiet_button`.
- **mobile** (`out_clam_mobile/`): the network cable plugs in from outside. A keystone RJ45 coupler (the snap-in kind for wall plates) clicks into the bottom wall, and a short flat patch lead (about 15 cm) goes from it to the board's jack inside. The back plate has no cable hole. The opening is the usual keystone size from published drawings and is NOT test fitted: print the bottom edge alone first and try the coupler.

All three: the face is thinned to 1.2 mm from the inside in front of the people sensor (2.0 mm of ASA is close to the thickness that reflects 24 GHz most).

**Volume buttons (29 Nov, moved 6 Dec), all three versions:** below the display, VOL+ (PB13) left of VOL- (PB14), each under the same cap as TALK and OFFICE (print four of `clam_button`; the small round `clam_vol_plus` / `clam_vol_minus` caps are gone) with its name engraved below it. The switches moved 2.05 mm down on the board so the cap's guide clears the display. The switches are the same part as the other buttons (C720477 since 4 Dec, C318884 before) on U22: VOL+ = P01 (expander bit 1), VOL- = P00 (bit 0) since the 4 Dec remap (P15, P16 before), pressed = low, each through 1k (R118, R119). Two more printed parts, `clam_vol_plus` and `clam_vol_minus` (the sign is engraved in the cap); they are the QUIET cap's size with shorter, off-centre legs that stand above and below the switch, beside the USB tracks that run under the lower one. Not test printed.

### Where to print the cases (prices of 28 Nov 2026, 35 units)

| Where | Per unit (two halves) | Notes |
|---|---|---|
| JLC3DP, ASA black | $55.97 + shipping, about $60 | live quote; duty may come on top |
| US online service | about $8 to $70 | estimates from published rates, no quote yet; the cheapest found publishes $0.075/g for ASA |
| Own enclosed printer | $3 to $5 of ASA filament | about 5 to 7 hours of printing per unit (estimate) |

US import duty on plastic prints from China is about 40% (JLC3DP pre-charges it on DDP shipping); the $800 duty-free limit no longer applies. No local shop in southern Maine with published ASA prices was found. Get two real US quotes before ordering.

## JLCPCB cost

1. **Extended parts cost a setup fee each** (about $3 per unique extended part per order); basic parts don't.
   The design has about 60 unique LCSC parts; upload the BOM to JLC to see which are extended, then move passives
   to basic values where the value can change (e.g. one 10 uF size, 0402 basics instead of 0603/0805 where the
   rating allows). Each one moved saves the fee on every order.
2. **Board size:** 100 x 112 mm. JLC's lowest price tiers stop at 100 x 100 mm; trimming 12 mm can cut the bare-board
   price noticeably at small quantities. Worth checking once routing is done.
3. **Keep to JLC's standard 4-layer process:** 1.6 mm, JLC04161H-7628 stackup (their impedance control is free with
   it), lead-free HASL rather than ENIG, through vias only (now enforced at 0.6/0.3 mm). U18's footprint has 16
   thermal holes of 0.2 mm under its exposed pad: check whether JLC treats them as via-in-pad (a paid option on
   4 layers); 0.3 mm holes may avoid it.
4. **Single-sided assembly** is already the case (BT1 is hand-fitted on the back): no second-side setup or stencil.
5. **Through-hole parts** (BT1, the 1 mm and 2.54 mm headers J5-J8, J10-J16) cost extra to assemble at JLC; leaving
   them for hand soldering is cheaper for a pilot run.
6. **Quantity:** price per board drops sharply from 5 to 30-50 boards; for 40 rooms plus spares, order the pilot
   (5) first, then one run of about 50, panelized.
7. **Biggest single parts:** the PoE module (DP9900M, C5380106), the ESP32-S3, the W5500 and the camera
   connector. Compare the PoE module against an Ag9900M-class alternative before the large order.
8. **Test points** are DNP already: no cost.

## Lamp outputs and LEDs (checked 23 Nov)

| Output | Drives | On-board LED |
|---|---|---|
| LED.WH | Q3 -> lamp header J13 | D12 white through 10 kOhm (indicator, ~0.3 mA) |
| LED.IR | Q4 -> lamp header J12 | D13 **IR** (IR26-21C) through 10 kOhm |
| LED.OTH | Q5 -> lamp header J11 | none |
| MISC1-3 | Q6-Q8 -> J17-J19 | D16-D18 **IR** through 10 kOhm |

- Lamps plug into the headers; the AO3401A switches carry several amps. J11 is the call / alarm light (a red or
  amber LED or beacon). J12 can drive an IR illuminator for night vision (850 nm, with a camera module that has no
  fixed IR-cut filter).
- **Check:** D13 and D16-D18 are infrared LEDs used as "output on" indicators at about 0.3 mA. Nobody can see
  infrared, and that current lights nothing. If they are meant as visible indicators, a JLC basic visible LED
  (green or red 0603) fits better; if they were meant to light the scene for the camera, they need to be IR
  illuminator parts with far more current.
- Status LEDs (23 Nov 2026): D3 yellow = Ethernet link, D4 green = Ethernet activity (blinks on transmit and
  receive; the W5500 has one activity output for both), D14 **blue** = charging (KT-0805B, C2293, with R66 now
  1 kOhm so it lights from Vsys), D15 green = PMU power good, D8 green = USB power, D10 red = 3.3 V. D3/D4 were
  wired backwards (the W5500 LED pins are active low: they pull low when lit): now anode to +3V3, cathode through
  R34/R35 to the pin. D9 (WS2812B RGB) is separate and unchanged. These are not the lamp outputs.
- Lamp-output indicators: D12 white (white lamp, J13), D13 IR (IR illuminator, J12), J11 has none. D16-D18 (MISC1-3
  outputs, J17-J19) are now plain green 0805 KT-0805G (C2297, a basic part already on the board) instead of IR LEDs:
  they just show the output is on.
- Output switches (23 Nov 2026): SY6288AAAC current-limited switches instead of bare P-FETs on all seven outputs
  (lamps, MISC, servo power). A shorted output draws at most its limit (0.8-1.6 A) and then cycles on thermal
  shutdown, and the firmware switches it off on the fault flag, so a cable short does not take down the 5 V rail.
  0.6 A parts because the PoE module (DP9900M-5V) gives about 1.8 A at 5 V in total (9 W, 6 W at 70 C). Rotary
  switches SW1/SW2 removed (room number is set on the panel); their expander inputs read the fault flags.
