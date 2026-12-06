<div align="center">

# ESP32-S3 PoE Classroom Intercom

**A hardwired school intercom you can build yourself: one PoE cable per room, two-way audio
with echo cancellation, an office page with the floor plan, emergency lockdown, and a camera
that stays behind a cover until an emergency.**

[![Status](https://img.shields.io/badge/status-pre--hardware-orange.svg)](#state)
[![License](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

<img src="enclosure/out_clam/preview_front.png" width="560" alt="The room unit in its case: red LOCKDOWN button under a clear lid, TALK and OFFICE buttons, room number display, volume buttons and the instruction card">

</div>

## What it is

An open design for a classroom intercom: the board (KiCad 10), the firmware, a PC simulator
that runs the same firmware, three 3D-printed cases and the guides for teachers, the office
and installers. It is being built for a small three-floor school of about 35 rooms, to
replace handheld radios whose batteries are always flat.

Each room gets one unit on one network cable. Power and audio travel over that cable (PoE),
so there are no batteries to charge and nothing to jam. A few portable units run on a battery
and Wi-Fi for the car park and switch back to the cable when plugged in. A LoRa radio in each
unit keeps calls and the lockdown button working in a room whose cable is cut.

## Overview video

<a href="Docs/office-page-demo/people-sensors.mp4"><img src="Docs/images/office-page.gif" width="720" alt="The office page: three floors with one dot per unit, people seen by the sensors, and the talk and emergency buttons"></a>

The office page as the firmware serves it, fed by 35 simulated units on a made-up floor plan
([people-sensors.mp4](Docs/office-page-demo/people-sensors.mp4),
[normal-idle.mp4](Docs/office-page-demo/normal-idle.mp4)). Thirteen short walkthroughs
recorded from the simulator are listed in [Docs/videos](Docs/videos/README.md).

## Features

| | |
|---|---|
| <img src="firmware/sim/docs/sim-portable-unit.png" width="260" alt="Two simulated units"> | **Talk.** Hold TALK and the whole school hears you; several talkers at once are mixed. The office calls one room, a floor or a group, and the room answers the office only. A teacher calls the office with one button, or asks for help silently with two. |
| <img src="firmware/sim/docs/sim-autotune-gym.png" width="260" alt="Auto-tune in the simulated gym"> | **Clear audio in real rooms.** Echo cancellation on every unit with a 6-second auto-tune, Opus compression at 16 kHz, and room groups for a gym with several units so they do not play each other back. School-wide volume limits, and VOL+ / VOL- buttons on each unit. |
| <img src="enclosure/out_clam/preview_red_open.png" width="260" alt="The red lockdown button under its clear lid"> | **Emergencies.** Lift the lid and press the red button: every unit sounds a tone and says "Lockdown. Lockdown." for two minutes, then goes silent with its display and lights on. The office can also start lockdown, shelter in place or evacuate (two presses each), and only the office can give the all clear. The sound, camera and light steps of each sequence can be switched on or off. |
| | **Office page.** A web page served by the office unit: the floor plan of each floor with a dot per unit, calls and faults as they happen, hold a room to talk to it, a head count per floor, and a numbered Setup window. It needs a browser on the office PC and nothing else. |
| | **Camera with a cover.** The camera is powered but a servo-driven cover blocks the lens. The cover opens only in an emergency, and it carries the room number, so a snapshot of the closed cover proves the camera works without showing the room. |
| | **People sensor.** An mmWave radar (HLK-LD2410C on the board, or an LD2450 on a cable) tells the office how many people each unit sees, with no picture and no sound. |
| | **Wired first, Wi-Fi and LoRa behind it.** PoE and Ethernet when the cable is there, Wi-Fi on battery, and LoRa (915 MHz) for calls and lockdown from a cut-off room through one building repeater. The LoRa side also relays other people's [Reticulum](https://reticulum.network/) traffic after school traffic, and never during an emergency. |
| | **Radio messages to staff.** The office has an LXMF address. Staff with a T-Deck or Sideband get a text when a lockdown starts or a room calls for help, and can write back to the office. A message is only text: it can never start or clear an emergency. |
| | **Looked after from the office.** The room number is the unit's address (room 214 is 10.42.2.14), two units on one number both show `dUP`, faults show on the office page, updates go over the network, USB or SD card, and a stand-in unit takes over if the office unit fails. |

## State

Pre-hardware (30 Nov 2026). No board has been made yet, so nothing here has run on real
hardware.

- **Firmware 0.5.8:** builds for the ESP32-S3, and the simulator self-test passes (534 checks). The radio
  messages also pass a test against the reference Python LXMF, both ways.
- **Board:** every assembled part is placed on the top side of a 4-layer board, and every net is
  routed (6 Dec 2026). The design-rule check still lists placement items and a few loose scraps of ground
  fill ([Docs/single_sided_layout.md](Docs/single_sided_layout.md)). Not yet reviewed for an order.
- **Cases:** three versions (room, office, mobile) are modelled for an earlier layout and need updating to
  the current board; none has been printed and test fitted.
- **Not yet tested:** audio on a real speaker and microphones, the lockdown voice, LoRa range and
  interop with other Reticulum radios, and the 1500 V isolation test on the PoE side.

The plan by release is in [Docs/roadmap.md](Docs/roadmap.md).

## Hardware

<img src="Docs/images/board_top.png" width="420" align="right" alt="The board, top side">

- **Processor:** ESP32-S3 with 8 MB PSRAM and 16 MB flash, Wi-Fi with chip antennas.
- **Network and power:** W5500 Ethernet, isolated 802.3af PoE module, USB-C, optional 18650
  cell with an AXP2101 charger.
- **Audio:** two MEMS microphones, MAX98357A amplifier and a speaker connector.
- **Front panel:** three-digit display for the room number, TALK, OFFICE, volume and
  setup buttons, the red emergency button.
- **Camera:** OV2640 / OV5640 on a 24-pin flex cable, microSD card.
- **Radio:** RFM95 LoRa module, 915 MHz.
- **Outputs:** seven current-limited switched outputs for lamps, servo headers for the
  camera cover, PCA9685 PWM and two TCA9555 port expanders.
- **Sensors:** mmWave radar connector, board temperature.

All assembled parts sit on one side so the board can be assembled in one pass at JLCPCB.
The layout is described in [Docs/single_sided_layout.md](Docs/single_sided_layout.md).
The cases are generated with CadQuery from the board file; the scripts, STEP and STL files
are in [`enclosure/`](enclosure/).

<br clear="right">

## Install

Open the board in KiCad 10 (10.0.8 or later; the files do not open in KiCad 9). Clone with
the JLCPCB library submodule, which the symbol and footprint tables point to:

```bash
git clone --recurse-submodules https://github.com/jharvey/ESP32S3_Audio_Cam_POE.git
```

On Windows, if the submodule fails with "Filename too long", run
`git config --global core.longpaths true` first or clone to a shorter folder.

Once boards exist, one command sets up a unit over USB-C (firmware, room number, keys and a
self-test), as described in [Docs/quick_start.md](Docs/quick_start.md):

```bat
firmware\tools\update-unit.bat setup --flash --unit 214 --webpass <web password> --netkey <network key> --selftest
```

## Documents

| | |
|---|---|
| [Docs/README.md](Docs/README.md) | The index of all documents |
| [Docs/quick_start.md](Docs/quick_start.md) | One page: one unit from the box to talking |
| [Docs/teacher_guide.md](Docs/teacher_guide.md) | Teachers: talking, what the display shows |
| [Docs/office_guide.md](Docs/office_guide.md) | The office: calls, faults, planned calls and chimes |
| [Docs/install_guide.md](Docs/install_guide.md) | Installers: network, mounting, first setup, echo tuning |
| [Docs/maintenance_guide.md](Docs/maintenance_guide.md) | Upkeep: updates, replacing a unit, faults |
| [firmware/README.md](firmware/README.md) | The firmware in detail: every feature, command and setting |
| [Docs/dev_architecture.md](Docs/dev_architecture.md), [dev_protocol.md](Docs/dev_protocol.md) | How the firmware is put together; network packets and signing |
| [Docs/single_sided_layout.md](Docs/single_sided_layout.md) | The board: parts, regions, what to check before ordering |
| [Docs/bring-up.md](Docs/bring-up.md) | First-board checklist |
| [Docs/roadmap.md](Docs/roadmap.md) | Every feature, built or planned, with its status |

The guides do not yet cover the volume buttons, the new office page layout or the lockdown voice.

## Build and test

- **Firmware:** PlatformIO, in `firmware/` (`pio run`). Arduino-ESP32 3.2 on ESP-IDF 5.4.
- **Simulator:** `firmware/sim` builds with CMake and Qt. It runs the unchanged intercom code
  as several units in windows, with an office console and a whole-school network load test.
- **Tests:** `ic-selftest` must print `ALL PASS`; `ic-stress` and `ic-netsim` cover load.
  Details in [Docs/dev_build_test.md](Docs/dev_build_test.md).
- **Videos:** the walkthroughs are recorded from the simulator
  (`firmware/sim/record-walkthroughs.ps1`), the office page videos with the scripts in
  [Docs/office-page-demo](Docs/office-page-demo/README.md).

## Branches

`main` holds the current board, firmware, cases and documents. The older branches
(`single-sided`, `kicad10-port`, `fw/r1-intercom`, `fw/r2-room-calls`, `fw/r3-net-update`)
are kept for their history.

## License

MIT. See [LICENSE](LICENSE). The spoken clips are made with [Piper](https://github.com/rhasspy/piper)
from a voice trained on public-domain recordings.
