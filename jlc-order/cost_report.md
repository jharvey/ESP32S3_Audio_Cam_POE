# JLCPCB order report

Made by `tools/jlc_pack.py`. Prices are list prices from a public parts index; stock is not checked. Confirm in JLCPCB's quote.

- Parts placed by JLCPCB (top side): **311**, 88 different part numbers: 45 basic, 9 preferred, 34 extended.
- Placed parts with no LCSC number: none
- Fitted by hand: 4 items (see `hand_fit_lcsc.csv`).

| Order size | Placed parts, each | Extended fees, each | Setup + stencil, each | Hand-fit parts, each | Electronics, each (no bare board, no shipping) |
|---|---|---|---|---|---|
| 5 | $39.41 | $20.40 | $1.90 | $14.33 | **$76.04** |
| 45 | $39.41 | $2.27 | $0.21 | $14.33 | **$56.22** |

## Extended parts (each adds a one-time fee per order, about $3)

| LCSC | Part | Qty | Used at |
|---|---|---|---|
| C2844473 | DL-RFM95-915M | 1 | U19 |
| C2678753 | PCA9685PW,118 | 1 | U20 |
| C2913194 | ESP32-S3R8 | 1 | U7 |
| C32843 | W5500 | 1 | U9 |
| C48227730 | MSM261DGT003 | 2 | U16 U17 |
| C2913085 | SLS0563DBA1GD | 1 | DISP1 |
| C3036461 | AXP2101 | 1 | U18 |
| C465732 | TCA9555PWR | 2 | U21 U22 |
| C910544 | MAX98357AETE+T | 1 | U15 |
| C111829 | SY6288AAAC | 7 | Q2 Q3 Q4 Q5 Q6 Q7 Q8 |
| C33099 | LM75BDP,118 | 1 | U12 |
| C5370061 | H2U646MHLQ0200 | 1 | ANT3 |
| C82584 | MB6S | 2 | D5 D6 |
| C435392 | DFE252012F-1R0M=P2 | 5 | L5 L6 L7 L8 L9 |
| C18584 | H1102NLT | 1 | T1 |
| C707223 | PJ-316C-6A | 1 | CN1 |
| C3000211 | HC-RJ45-055-4 | 1 | J9 |
| C5337160 | TM1637(TA2007) | 1 | U11 |
| C177225 | 532610271 | 1 | J20 |
| C262276 | AFC01-S24FCC-00 | 1 | FPC1 |
| C9010 | X322540MPB4SI | 1 | Y1 |
| C163219 | TLV62568DBVR | 1 | U1 |
| C2765186 | TYPE-C 16PIN 2MD(073) | 1 | J1 |
| C393941 | TF PUSH | 1 | CARD1 |
| C5349954 | XL-1615RGBC-2812B | 1 | D9 |
| C2925417 | KH-3216-H0209 | 1 | ANT1 |
| C135262 | SMNR4020-2.2UH | 1 | L1 |
| C131280 | IR26-21C/L110/CT | 1 | D13 |
| C3018545 | B57230V2103F260 | 1 | NTC1 |
| C41424780 | XC6206P282MR-G | 1 | U6 |
| C2827654 | USBLC6-2SC6 | 1 | U3 |
| C29682 | SDCL1608C2N2STDF | 1 | L2 |
| C2984869 | XC6206-1.5NR | 1 | U5 |
| C2293 | KT-0805B | 1 | D14 |

## Printed parts

**Material: ASA** (FDM), chosen because it does not yellow or turn brittle with age as ABS does. JLC3DP lists ASA in black and white, 250 x 250 x 250 mm largest part, +/-0.3 mm; the clear lockdown lid is laser-cut acrylic, not printed. Prototypes: PETG.

Total 154 cm3 per room unit (at most 165 g in ASA, printed solid); the two case halves are most of it. **ASA price (JLC3DP live quote, 28 Nov 2026, black, no finish, 35 of each):** front $34.01, back $21.96, so $55.97 per unit for the two halves ($1,958.95 for 35, no quantity discount), plus $127.92 UPS Express Saver DDP for 11.95 kg; about $60 per unit delivered. Whether the 40% US duty that JLC3DP pre-charges on plastic prints is inside that figure was not shown on the quote page: check at checkout. A US print service or the school's own enclosed printer is likely cheaper (see Docs/case_and_cost_notes.md).

**JLC3DP live quotes, 7 Dec 2026, one of each part, 3-day build, before shipping and tax** (room case: all eight part files uploaded; desk case: back, both covers and the QUIET cap uploaded, nylon figures for the desk case worked out from the same price per cm3): 9600 resin (SLA, white) $15.95 per room unit, $13.31 office, $12.97 mobile; SLS nylon 3201PA-F (grey-black) $44.73 room, about $38 office, about $37 mobile; MJF nylon PA12 (dyed black) $63.85 room. Shipping for one room set (0.48 kg): $13.70, 8 to 10 business days. JLC3DP marks the cover and the inner plate 'thin walls detected' (it wants walls over 1.2 mm); its FDM plastics refuse the small parts (smallest part 30 x 30 x 10 mm), so buttons, clips and paddle need resin or nylon there. Resin is cheap but brittle: the cover's snap tongues, hooks and screw pilots are safer in nylon or FDM.

**ASA (FDM, black, no finish), same day, one of each:** room back $21.98, room cover $35.44 ($57.42 for the two halves); desk back $16.01, office cover $23.38 ($39.39). ASA is refused for the button caps and the inner plate (smallest part 30 x 30 x 10 mm), so those go in SLS nylon (+$9.97 room, +$11.02 office) or resin (+$3.46 room, +$3.78 office): ASA room unit $67.39 with nylon small parts or $60.88 with resin ones; ASA office unit $50.41 or $43.17. White ASA was not priced.

## Check these turns in JLCPCB's placement preview

ANT1 ANT3 BOOT1 CARD1 CN1 D1 D10 D11 D12 D13 D14 D15 D16 D17 D18 D3 D4 D5 D6 D7 D8 D9 DISP1 FPC1 J1 J20 J9 PB1 PB10 PB11 PB12 PB13 PB14 PB2 PB3 PB4 PB5 PB7 Q1 Q2 Q3 Q4 Q5 Q6 Q7 Q8 T1 U1 U11 U12 U13 U15 U16 U17 U18 U19 U20 U21 U22 U3 U5 U6 U7 U9 X1 Y1
