# Intercom firmware

Firmware for the ESP32S3_Audio_Cam_POE classroom intercom, plus a PC simulator that runs
the same code. The plan is in [Docs/firmware_plan.md](../Docs/firmware_plan.md).

![simulator](sim/docs/sim-portable-unit.png)

## Layout

| Path | What |
|---|---|
| `src/core/` | The intercom itself, plain C++17 with no Arduino calls: packets, jitter buffer, multi-talker mixer, NLMS echo canceller, link failover, room-number setup. Built unchanged into both the firmware and the simulator. |
| `src/core/LoraLink.*`, `IntercomLora.cpp` | LoRa side channel (draft): radio messages, signing, who sends what when. |
| `src/core/rns/`, `LoraRelay.*`, `IntercomLxmf.cpp` | Our own Reticulum code (MIT): the relay for other people's traffic, and the office's LXMF address (text messages to and from staff radios). |
| `src/board/Pins.h` | ESP32-S3 pin map from the schematic netlist. |
| `src/board/Tm1637.*`, `Panel.h` | Front-panel display and buttons (TM1637 through the TCA9555), plain C++ so the PC tests check it. |
| `src/main.cpp` | ESP32-S3 drivers behind the core's interfaces. **Compiles; not tested on hardware yet.** |
| `tools/` | `update-unit.bat` / `unit_tool.py`: USB firmware updates and first-time setup. |
| `sim/` | Qt desktop simulator and the `ic-selftest` checks. |
| `sim/console/` | `intercom-console`: the office console (room grid, all-call, talk to a room, signed commands). |
| `sim/netsim/` | `ic-netsim`: a whole-school network load simulation (switches, uplinks, QoS, Wi-Fi, emergency video). Results are in [Docs/network_sim_results.md](../Docs/network_sim_results.md). |

## What works today (in the simulator)

- Push-to-talk all-call: every unit hears whoever holds TALK, and several talkers at once are mixed (loudest 4).
- Room groups: several units in one room (the gym: 299, 298, ...) set to one group with `group 299` don't play each other back.
- Echo cancellation on every unit, tested against simulated echo. With residual-echo suppression:
  - Classroom: about 16 dB, 20 dB with suppression.
  - Gym (2 s reverb): about 8 dB, 20 dB with suppression.
  - People talking in the room still come through while the far end plays.
- PoE / Wi-Fi failover: unplugging a battery unit moves it to Wi-Fi in one 20 ms frame. Plugging in moves it back after 200 ms.
- Room number = IP address, set on the unit's buttons: room 214 → 10.42.2.14 (10.42.<floor>.<room>). Two units on one number both show `dUP`.
- Status beacons: every unit lists the others with link, power and battery.

## Echo canceller tuning: auto-tune plus manual override

The simulator's numbers are starting points. Real rooms, cases and speakers will differ, so every
unit can measure itself, and every setting can be changed by hand.

![auto-tune](sim/docs/sim-autotune-gym.png)

### Auto-tune

Start it by holding **UP for 5 s** on the panel, or with the console command `cal` (or the web page).
It takes about 6 s and needs a quiet room. TALK cancels it. The display shows `c42` (progress) while it runs.

> Every button has its own input on the U22 port expander (since board 75d75fb), so the board sees several
> buttons held at once: two-button holds such as MODE + UP work on the hardware as in the simulator.

On the ESP32 the analysis after the measurement runs in a low-priority task, so audio keeps
playing while it works (it takes a few seconds on the S3).

1. It measures the room noise.
2. It plays a 2 s noise burst and records the mic, then records 1 s of silence.
3. From the recording it works out:

   | Measurement | How | Used for |
   |---|---|---|
   | Speaker → mic delay | cross-correlation | `delay_ms` |
   | Reverb time (RT60) | how fast the room goes quiet after the burst | `taps`, gym ducking |
   | Case coupling | mic level vs speaker drive | warnings |
   | Noise floor | the quiet recording | warnings |

4. It replays the recording through the echo canceller with the old settings and several new filter lengths, and keeps the best.
5. It sets the residual echo suppression depth (`nlp_db`) and turns ducking on for long reverb.
6. It saves the result. `undo` brings back the previous settings.

Afterwards the display shows `e17` (17 dB of echo reduction) or `err`.

Auto-tune refuses to run in a noisy room. It also reports "no clear echo" when the speaker or mics aren't working, so it doubles as a hardware check.

Simulator results:

| Case | Result |
|---|---|
| 12 ms hardware latency | found 12.1 ms |
| 40 ms hardware latency | found 40.0 ms; echo reduction 14.4 → 19.2 dB |
| 150 ms latency (beyond the default filter) | echo reduction −0.3 → 19 dB |
| Classroom | RT60 measured 0.5 s |
| Gym | RT60 measured 1.3 s, ducking switched on |

The thresholds behind these decisions are tuned in the simulator, so treat them as first guesses until real rooms confirm them.

### Manual override: the console

The same text commands work in three places:
- **USB serial:** 115200 baud, native USB port.
- **Network:** from the office console or `intercom-sim --send`, signed with the network key.
- **Simulator:** the command box in the window.

| Command | What it does |
|---|---|
| `help` | list commands and parameters with their ranges |
| `get [key ...]` | show parameters |
| `set key value [key value ...]` | apply now; not saved until `save` |
| `save`, `load`, `defaults`, `undo` | keep, revert, factory reset, restore previous |
| `cal`, `cal result` | auto-tune, and the last measurements |
| `stats` | live ERLE, double-talk, link, levels |
| `unit 214` | set the room number (and IP) without using the buttons |
| `group 299` | put this unit in room group 299 (`group off` = its own room) |
| `wifi <ssid> <pass>` | Wi-Fi for failover and portable units (USB only; `wifi off`) |
| `tone [seconds]` | play a 1 kHz test tone on the unit's speaker |
| `talk [seconds\|off]` | transmit as if TALK were held (default 5 s). For bring-up before the panel works. **USB only.** |
| `selftest`, `selftest result` | board check: which chips answer, Ethernet link, PSRAM, and a tone the mic must hear |
| `version` | firmware version |
| `webpass <password>` | set the web interface password; `webpass off` turns the web interface off. **USB only.** |
| `netkey <key>` | set the network command key (16+ characters); `netkey off` refuses all network commands. **USB only.** |

Parameters:

| Parameter | Meaning |
|---|---|
| `aec` | echo canceller on/off |
| `taps` | echo canceller filter length |
| `delay_ms` | speaker → mic delay |
| `mu` | adaptation step |
| `dt_db` | double-talk threshold |
| `nlp`, `nlp_db` | residual echo suppression on/off and depth |
| `duck`, `duck_db` | speaker ducking while TALK is held, on/off and depth |
| `volume_db` | speaker volume |
| `mic_gain_db` | gain on the sent audio |
| `cal_level_db` | auto-tune noise burst level |

Over the network, from the simulator build (or the office console):

```bat
intercom-sim --send "214 get" --key <network key>
intercom-sim --send "214 set mu 0.1 nlp_db -18" --key <network key>
intercom-sim --send "all cal result" --key <network key>
```

The target is `all` or a room number (`214`).

**Network key.** Units refuse network commands until a key is set over USB (`netkey`).
- Every command is signed with the key (HMAC-SHA256), including its target, so it can't be changed or re-addressed.
- Each command carries the sender's clock in ms. A unit only accepts a number higher than the last one it took, and remembers it across restarts, so a recorded command can't be replayed.
  - Office PCs need a correct clock: one running behind is refused with "old or repeated command".
- `talk`, `webpass` and `netkey` are refused over the network even when signed.
- Commands and replies aren't encrypted, so keep the intercom on its own VLAN.

## Web interface

Each unit serves its own page at its IP address, for example `http://10.42.2.14` for room 214.

![web interface](sim/docs/sim-web.jpg)

The page shows and does:

| Section | Contents |
|---|---|
| Header | room, IP, Ethernet / Wi-Fi, PoE / battery, firmware version |
| Echo canceller | live echo reduction, double talk, mic / sent / speaker levels |
| Audio | talkers playing, dropouts filled in, late packets, uptime |
| Tools | auto-tune with a progress bar, test tone, set room number |
| Settings | every parameter with its range; apply, save, undo, reload, factory defaults |
| Last auto-tune | the measurements from `cal result` |
| Other units heard | every unit's link, power and battery: a quick health check of the school from any unit |
| Console | the same commands as USB |

Security:
- **Off until a password is set over USB** with `webpass <password>` (8 characters or more). It can't be set or changed from the network or the web page.
- **Login:** the browser asks for a password (any user name).
  - The password is stored as a salted, slow hash, never as text.
  - 5 wrong passwords lock the page for 30 s.
- **Firmware upload is a separate switch.** It is off until `netupdate on` is typed on the USB console, and
  then still needs the web password. See "Updates over the network" below.
- **Cross-site protection:** commands need a header that other websites can't send.
- **Not encrypted (plain HTTP).** Keep the intercom on its own VLAN.

In the simulator, `run-sim.bat` starts each unit with its page on localhost:

| Unit | Address |
|---|---|
| 101 | http://localhost:8101 |
| 214 | http://localhost:8214 |
| 150a | http://localhost:8150 |
| 150b | http://localhost:8151 |
| 999 | http://localhost:8999 |

Log in with any user name and the demo password `intercom-demo`. That password exists only in the simulator: real units get theirs over USB.
For a single unit: `intercom-sim --name 214 --web-port 8214 --web-pass <password>`.

## Office console

`intercom-console` is the office PC app. It works the same with simulated units and real ones.

![office console](sim/docs/office-console.png)

- **Room grid:** every unit's link, power, battery and uptime.
  - Talking units are highlighted.
  - Units on battery are yellow; red below 25 %.
  - Units not heard for 3.5 s are red **OFFLINE**.
  - With `--rooms` or `--rooms-file`, units that were never heard show up too, so a dead unit is noticed before an emergency.
- **All-call** and **Talk to selected room**: hold the button. Uses the PC microphone, or a test voice. Only the chosen room hears a room call.
- **Hears every unit** that talks, mixed on the PC speakers.
- **Commands:** to the selected unit, its room, or all units, signed with the network key. Replies show in the log.
- **Open web page** for the selected unit.

```bat
intercom-console --key <network key> --rooms-file rooms.txt
```

Not built yet: emergency mode (no alarm button) and listen-in.

## Simulator

Build (Windows, the same Qt MinGW kit as the T-Deck Pro simulator; no extra Qt modules needed):

```bat
firmware\sim\build-sim.bat
```

This also runs `ic-selftest`, which must print `ALL PASS`.

Run:

```bat
firmware\sim\run-sim.bat
```

This starts a demo set: rooms 101 and 214, gym units 150a/150b, and portable unit 999. They use the demo network key
`intercom-demo-key`, so the office console can talk to them:

```bat
firmware\sim\build\intercom-console.exe --key intercom-demo-key --rooms 101,150a,150b,214,999
```

To start a single unit, pass a name and options:

```bat
firmware\sim\run-sim.bat 305 --echo gym
```

- **Keys:** Space = TALK, M = MODE, arrow keys = UP/DOWN.
- **Hardware switches:** the right-hand panel has PoE, Wi-Fi range, battery, the mic source (synthetic talker or the PC mic) and the room echo.
- **Hearing a unit:** tick "Play this unit's speaker on the PC" on one unit.
- **Network:** units talk over real UDP multicast (239.255.42.1:5004), so simulators on other PCs on the LAN join in. Windows may ask to allow network access the first time.
- **Echo canceller code:** the simulator uses the portable NLMS canceller. On the ESP32 the plan is the ESP-SR audio front end, so final tuning happens on hardware.

Scripted run (no window), prints a `SUMMARY` line:

```bat
intercom-sim --name 101 --headless --auto-talk 3,2 --quit-after 8
```

## Firmware build

Compiles with no errors or warnings (Arduino-ESP32 3.2.0 on ESP-IDF 5.4, via the pioarduino platform in `platformio.ini`).
Not run on hardware yet. The first-board checklist is in [Docs/bring-up.md](../Docs/bring-up.md).

```bat
cd firmware
pio run
```

Where the files live:
- **Espressif framework and libraries (~1.5 GB):** on the NAS at `M:\pio` (`core_dir`).
- **Compiler (1.3 GB):** a local copy at `C:\pio-tc`. Windows won't run programs from the NAS share ("Access is denied"), so `platform_packages` links it in.
  - To set up on another PC, copy `M:\pio\packages\toolchain-xtensa-esp-elf` to `C:\pio-tc\`.
- **Build output:** local, in `firmware\.pio`.

The NAS is slow, so a clean build takes about 50 minutes. Rebuilds after small changes are much faster.
If that's too slow, move `core_dir` to a local short path such as `C:/pio`.

## Updates over the network (R3.0)

Status: tested in the simulator's self-test and fuzzer, and the ESP32 build compiles. Not yet run on a board.

A unit that has a web password and `netupdate on` (both set once over USB; `unit_tool.py setup --netupdate`)
takes new firmware from its own web page ("Firmware update") or from a PC:

    python tools/net_update.py firmware.bin --rooms 214
    python tools/net_update.py firmware.bin --rooms 101-112,201-212
    python tools/net_update.py --rooms 101-112 --info

The file goes up in 4 KB pieces into the spare firmware slot. The running firmware is not touched until the
whole image has arrived and checked out, then the unit restarts into it with its settings kept.

- **Calls come first.** While the unit talks, plays a call or a sound, the transfer waits and then carries on.
- **What is refused:** a wrong size, a damaged image (SHA-256), a file that is not an ESP32 image, and
  firmware of another project (the image must carry this firmware's tag). A transfer that stalls for 30 s
  is dropped. On battery below 30 % it does not start.
- **One unit at a time.** `net_update.py` stops at the first unit that fails or does not come back, so a bad
  image reaches one room, not the school.
- **Recovery** if a unit does not come back and did not fall back: USB (`update-unit.bat`) or `/firmware.bin` on an SD card.
- **Fall-back (R3.1):** new firmware is on trial for its first minute. See the next section.

## Fall-back, event log, emergency messages, self-check, backup, camera (R3.1)

Status: 39 checks in the simulator's self-test, with the fuzzer and chaos test run over the new commands,
and the ESP32 build compiles. Nothing here has run on a board yet; the camera and SD card parts cannot be
tested without one.

- **Fall-back after a bad update.** Firmware that came from an update is on trial until it has run for a
  minute with a network link. If it crashes or hangs before that, the bootloader starts the old firmware
  again at the next restart. If it runs but has no network link for 5 minutes, it goes back by itself.
  A power cut in that first minute also puts the old firmware back. `net_update.py` waits for the unit to
  confirm before it goes on to the next one. Firmware flashed over USB is not on trial.
- **Event log.** Every unit keeps the last 200 faults and calls it saw, for the whole school: rooms going
  offline and coming back, restarts, battery power, fault codes, failed self-checks, calls to the office,
  missed calls, and who talked to whom for how long. `log`, `log faults`, `log calls` on the console; the
  school page has a "Log" panel. The log is kept in memory, so a restart of that unit clears it.
- **Firmware version per room.** Status packets carry the version; the school page names a room whose
  firmware differs from the unit you are looking at.
- **Emergency messages.** `emergency lockdown|evacuate|shelter|clear`, with `all` to tell every unit (USB or
  web page; the school page has the four buttons). Needs the network key and a set clock, like `send`.
  - Each kind has its own signal. It sounds for 1 minute (evacuate: 5), then the room is left quiet.
  - The display shows `LoC`, `EUA` or `SHE`, the alarm light (J11) flashes and the RGB LED is red until
    `emergency clear`. An emergency nobody clears ends by itself after 4 hours.
  - A live voice comes first: the office can still talk to every room. Timed bells are off meanwhile.
  - The command goes out ten times, 2 s apart, then every 30 s, so a lost packet or a unit that starts
    late does not leave a room out.
  - Recorded messages: put `/msg/lockdown.wav`, `/msg/evacuate.wav`, `/msg/shelter.wav` on the unit's SD
    card (16 kHz, mono, 16-bit WAV, up to 30 s). The message plays after each signal. Loaded at start.
- **Nightly self-check.** `selfcheck 02:30` (or the school page: "Set on all units"). At that time each
  idle unit plays the 1 s test tone and listens for it; rooms start a few seconds apart. A failure is
  tried once more 30 s later, then shows as "SELF-CHECK FAILED" on the school page and in the log.
  `selfcheck off` stops it, `selfcheck now` runs one.
- **Settings backup.** The unit page saves room number, group, tuning, timed events, self-check time and
  coupling results to a text file and restores them on a replacement unit (`backup` / `restore key=value`
  on the console). Passwords and keys are never in the file.
- **Camera, emergencies only.** `/api/cam.jpg` gives a picture only while an emergency is on at that unit,
  and each viewing goes into the event log. The camera is powered only then. The unit page shows it.

## Optional features (R3.2)

Status: 32 checks in the simulator's self-test, fuzzer and chaos test run over the new commands, ESP32
build compiles. Not yet run on a board; the page controls have not been tried in a browser.

Every feature here is **off** until it is switched on: `feature NAME on` on the USB console, the tick
boxes under "Features" on the school page (they set this unit and send to all), or a signed network
command (`send all feature dnd on`). `feature` lists them; `feature all on|off` sets all seven.

| Feature | What it does | Commands |
|---|---|---|
| `reason` | OFFICE held 1.5 s calls the office as "help needed" (display `HLP`); a short press stays a question. | `callofc help` |
| `queue` | Rooms calling the office wait in order: silent help, then help, then longest wait. The school page lists them; the office unit shows the first room's number (third dot lit) and its TALK answers that room. | |
| `zones` | Up to 8 named sets of rooms to page. | `zone 1 east 101-112,201`, `zone 1 off`, `talk 5 zone 1` |
| `dnd` | Do not disturb for 1 to 240 minutes (exams): calls from rooms and timed bells are not played; the office and emergencies still are. Display `dnd`. | `dnd 45`, `dnd off` |
| `quiet` | Quieter between two times of day (over midnight too). Calls, chimes and bells are turned down; emergency signals never are. | `quiet 18:00 07:00 -12`, `quiet off` |
| `silent` | TALK and OFFICE held together 1 s: a silent help call. Nothing sounds or shows in the room except the small "sending" dot; its microphone goes to the office unit for 2 minutes; no call is played in that room meanwhile. Ends on OFFICE, when the office clears it (`callofc off`), or after 30 minutes. This is a live microphone: decide on it as school policy before switching it on. | `callofc silent` |
| `failover` | While the office unit is offline, the stand-in acts as the office: it gets the queue and the silent calls. | `office 105 104` |

`office ROOM [STAND-IN]` names the office unit and its stand-in on every unit (send it to all). Zones,
the office, quiet hours and the switches are part of the settings backup.

## People sensor (mmWave radar, 0.5.1)

A unit with a Hi-Link radar tells the office how many people its sensor sees. Nothing is set up: the unit
finds the sensor by itself, and a unit without one sends nothing.

| Sensor | Where | What it gives |
|---|---|---|
| HLK-LD2410C | J21 on the board (0 ohm links R113 and R114 fitted) | someone is there or not, how far away, moving or still |
| HLK-LD2450 | J22 on a cable (remove R113 and R114) | up to three people, each with a position and speed |

Pins: the sensor's serial line is on GPIO10 (256000 baud, read only). The LD2410C's OUT pin is on U22 P13.
LoRa DIO0 moved to U22 P14 to free GPIO10.

- **Count.** The count is the most people seen at once in the last 3 s, so a person the sensor loses for a
  moment still counts. The LD2450 follows three people at most, so 3 is shown as "3 or more". The LD2410C
  cannot count: it shows "someone here".
- **Empty for how long.** Each unit keeps the time since its sensor last saw anyone, in minutes (up to 4 hours).
- **OUT pin.** If no serial data comes, the unit uses the LD2410C's OUT pin (high = someone there). The pin
  counts as a sensor only after it has been low once, because a pin with nothing on it stays high.
- **Office page.** Each room's tile shows "2 people", "someone here" or "empty 12 min". The top line shows the
  total, for example "at least 14 people in 9 of 20 rooms with a sensor". The red alarm box lists the rooms
  with people in them. On the plan the people are small black dots, as before.
- **Several units in one room** (a group, such as the gym): the room's count is that of the unit that sees
  most, not the sum, because the sensors see the same people.
- **Commands.** `radar` shows what this unit's sensor sees. `people` lists every room with a sensor.
- **PC console.** The room table has a People column.

The count is a help, not a head count: a sensor sees only part of a room, and rooms without a sensor are not counted.

Not tested on a real sensor yet. The PC console change is not compiled (the build machine has no Qt).

## LoRa side channel (draft)

**Draft. It compiles and passes its PC checks. Nothing here has run on a radio or a board.**

The board has an RFM95 radio (SX1276, 915 MHz, U19). This is a slow, long-range link beside the network.
It is for the day the network or the building's power is in trouble: a person outside (parking lot,
playground, a few hundred metres) with a battery-powered mobile unit is told about alarms.
Later any 915 MHz LoRa receiver with the same settings and the key could listen too.
It is far too slow for voice.

It is off until `lora on`. A unit without the radio says "no LoRa radio fitted" and works as before.

**Who sends.** Only the acting office unit sends the alarms and the heartbeat, so 35 units do not talk over
each other. If the office unit is offline, its stand-in sends (feature `failover`). A stand-in that has no
network link itself only listens: it cannot know whether it is the acting office. The main office unit sends
even when it is cut off from the network. With no office set (`office ROOM`), nobody sends.

**When.** A new emergency or call for help goes out at once, then every 10 s for the first minute, then once
a minute while it lasts. A people list follows each of the first three emergency messages. "All clear" goes out
3 times. A heartbeat goes out every 5 minutes. Each send waits a small random time first (up to 0.3 s).
Airtime budget: 10 s in hand, and 1 % of the time comes back. Alarms may overdraw it by another 10 s;
everything else waits.

**Messages.** All are small (60 bytes at most; about 90 ms on the air with the default settings).
Each has a type, the sender's room, a counter and, when a network key is set, a signature.

| Message | Bytes (signed) | What it says |
|---|---|---|
| EMERGENCY | 21 | lockdown, evacuate, shelter or all clear; the room whose red button started it (0 = the office); seconds since it started |
| HELP | 17 to 57 | up to 8 rooms waiting for help: room, help needed or silent call, seconds waiting. An empty list = no call waiting any more |
| PEOPLE | 17 to 57 | rooms with a people sensor, 20 per message: room, count (empty, 1, 2, 3 or more, or "someone" from a sensor that cannot count), and roughly how long the room has been empty |
| STATUS | 24 | the heartbeat: units online and offline, any emergency, calls for help waiting, the sender's power source and battery, minutes running |
| ACK | 24 | from a receiver: "I got it", with the signal strength it heard. The office log then shows that someone outside got the alarm |
| QUERY | 17 | from a receiver: "send the people list now" (answered at most every 30 s) |
| TEST | 20 | `lora test`: for range tests |

The byte layout is at the top of `src/core/LoraLink.h`.

**Signing.** Messages are signed with the network key (`netkey`): 8 bytes of the same HMAC-SHA256 that signs
network commands. The counter goes up with every message; a receiver refuses a signed message whose counter
is not higher than the last one from that sender, so a recorded message cannot be sent again. Without a key,
messages go out not signed and receivers show them as "NOT SIGNED". The messages are not secret: anyone with
a LoRa receiver can read them.

**What a radio message can do.** It can be shown, logged and acknowledged. It cannot change a setting.
On a unit with a network link it cannot start, change or clear an emergency, even when it is signed.
One case goes further: a unit with **no** network link for 10 s or more (the mobile unit outside) that hears
an EMERGENCY message signed with the key, from a room in its office list, shows and sounds that emergency as
if it had come over the network. The radio's "all clear" ends only an emergency that came by radio. When the
unit is back on the network for 90 s, the office's state over the network decides. A call for help heard
outside goes into the log with one chime.

**Settings and commands.**

| Command | What |
|---|---|
| `lora` | State: fitted or not, settings, this unit's role, counters, the last message sent and received with its signal |
| `lora on` / `lora off` | Off by default |
| `lora freq MHZ` | 903 to 927, default 915.0 |
| `lora sf N` | Spreading factor 7 to 12, default 9. Higher = more range, longer on the air (SF12: about 0.6 s for 60 bytes) |
| `lora power N` | 2 to 17 dBm, default 17 |
| `lora test` | Send one test message. Every unit that hears it logs it with the signal strength |
| `lora people` | Send the people list now |
| `lora query` / `lora heard` | On a unit outside: ask the office for the people list / show the last one heard |
| `lora forget` | Forget the other units' counters (after a unit's flash was erased, its low counter is refused until this) |

Fixed: 500 kHz bandwidth, coding rate 4/5, CRC on, 8-symbol preamble, sync word 0x12, PA_BOOST output.
Every unit must use the same frequency and spreading factor; set them on all units (`send all lora sf 9`).
They are not part of the school-wide settings or the backup yet.

**Hardware.** The radio shares the SPI bus with the W5500 Ethernet chip (MOSI GPIO6, MISO GPIO5, SCLK GPIO4);
its chip select is GPIO11, its reset is U21 P05. Its DIO0 line is on U22 P14, not on a GPIO, so there is no
interrupt: the driver reads the radio's interrupt flags over SPI once per 20 ms audio frame. Ethernet sets the
bus up with ESP-IDF's SPI driver; the radio is added to the same bus as a second device, and that driver lets
one device use the bus at a time. The radio's chip select is held high from power-up, whether LoRa is on or not.

**Not tested** (everything on hardware):

- The SX1276 driver in `main.cpp`: register values are from the datasheet and errata, never run on a chip.
- Sharing the SPI bus with Ethernet while both are busy. It is built the way ESP-IDF means it to be used, but it has not been seen working.
- Range, antenna, and whether transmitting disturbs the microphones or the audio.
- Timing: a radio access from the audio loop should take well under 1 ms. `lora on` resets the radio, which takes about 11 ms once.
- Battery drain on a mobile unit (the radio listens all the time while LoRa is on).
- Two units sending at once (the PC checks have no collisions), and a unit that has to keep its counters for years.

**FCC note (our understanding, to be checked before use).** In the US the 902-928 MHz band is used under
47 CFR 15.247. A system with a bandwidth of at least 500 kHz counts as "digital modulation" and may stay on one
frequency; narrower LoRa settings (125 or 250 kHz) would need frequency hopping. That is why the bandwidth is
fixed at 500 kHz. The limits as we read them: 1 W conducted power (we use 50 mW, +17 dBm) and 8 dBm in any
3 kHz. There is no duty-cycle limit, the airtime budget is good manners. The unit as a whole still needs FCC
authorization as an intentional radiator, with its antenna; a bare RFM95 module does not bring that with it
as far as we know.

**What is worth sending, and why.**

- *The emergency and its kind.* The one thing a person outside must know: do not walk back in, or where to go.
- *Who started it and when.* Tells responders where to look first, and whether the alarm is new.
- *Calls for help, with the room.* A silent call is the most urgent thing the system knows.
- *The people list.* Which rooms have people in them, for the people who search the building. It is rough: a sensor sees part of a room and counts 3 at most.
- *The heartbeat.* Shows the link is alive. "Sender on battery" means the building lost power; many units offline means the network is in trouble.
- *The answer from outside.* The office learns that the alarm reached someone.

Not sent: voice, pictures, positions of people, plain calls to the office, bells, settings. They are too big, or
not worth airtime in an emergency. Ideas for later: which rooms are offline, a repeater on the top floor, and a
linkless classroom whose own red button was pressed sending its alarm itself.

## The office's LXMF address (0.5.8, draft)

Staff who carry a T-Deck (RatSpeak) or a phone with Sideband and a LoRa radio can get text messages from the
office over LoRa, and write back. [LXMF](https://github.com/markqvist/lxmf) is the message format those devices
speak on top of Reticulum. Nothing here has run on a radio yet.

**What the school gets**

- One address for the office. `lxmf on` on an office unit switches it on, `lxmf` shows it. Staff add it as a contact.
- Up to 8 contacts (`lxmf add ADDRESS Robin`). Every contact gets a message when a lockdown, shelter in place or
  evacuation starts, at the all clear, and when a room calls for help: `LOCKDOWN at 10:32. Red button, room 214.`
- The office writes to one contact or all of them: `lxmf send robin Lunch is 10 minutes late`, or the office page
  (Setup, **S.7 Radio messages**). The event log says when it arrived, or that it did not after three tries.
- What staff write back shows on the office units: in the event log, with `lxmf inbox`, and on the office page.
  The acting office unit chimes once.

**A message is text to read.** Nothing written to the office's address can start, change or clear an emergency,
change a setting or make a unit do anything. The self-test sends `emergency clear all` as a message during a
lockdown and checks that the lockdown stays.

| Command | What |
|---|---|
| `lxmf` | The address, who speaks for it, the contacts and whether each has been heard, counts |
| `lxmf on` / `lxmf off` | Switch it on or off for the school (office unit) |
| `lxmf name TEXT` | The name staff see (default "School office") |
| `lxmf add ADDRESS [NAME]`, `lxmf remove ADDRESS\|NAME` | The contacts, up to 8. The address is the 32 characters the radio shows, with or without `<>` |
| `lxmf send NAME\|ADDRESS\|all TEXT` | A message of up to 200 characters |
| `lxmf test`, `lxmf announce`, `lxmf inbox` | A test message to all contacts; announce the address now; the last 20 messages received |

**How it works**

- *One address, whichever unit has the radio.* The building's radio (`lora repeater`) speaks for the office,
  because it sits where the radio reaches furthest. The address's keys are worked out from the school's network
  key, so every unit has the same address and a backup radio takes over without anyone noticing. A new network
  key means a new address, and staff must add the office again.
- *The office unit is usually not the building's radio.* It hands its messages to it over the network (signed),
  and the building's radio hands what it hears to the office units. With the network down, the building's radio
  still sends the alarms it knows about.
- *The school's own traffic.* These messages go before anything relayed for other people, and they go during an
  emergency, when the relay is silent. They have airtime of their own: 30 s in hand, 2 % coming back, and as
  much again on credit while an alarm is on. The school's short signed alarm messages still go first.
- *Small messages only.* Each message is one encrypted Reticulum packet, answered with a proof ("opportunistic"
  delivery). An alarm of up to about 48 characters fits one LoRa frame, about 2 s on the air at the RatSpeak
  preset; longer ones take two frames. With 8 contacts an alarm takes about 20 s to reach them all.
- *A contact must have been heard once.* A message is encrypted to the receiver's announce. For a contact not
  heard yet the building's radio asks for its path (again every 10 minutes); a message for it waits up to
  10 minutes.

**Limits.** No long messages, attachments, links or propagation nodes; an address that demands a stamp will
not take our messages; the address announces a ratchet key (Sideband needs one for single-packet messages)
that never changes, so there is no forward secrecy. Messages need the time of day: a unit without a clock
announces and sends nothing. The list of received messages is kept in memory only. The network key also signs
the school's commands, and the address's public key is derived from it, so the key must be long and random
(it already had to be: signed messages give the same opening).

**Tests.** `sim/rns_test/lxmf-test` (the crypto against published test vectors, messages, two addresses on a
pretend radio: delivery, lost proofs, out of range, a forged sender), `lxmf_interop.py` against the reference
Python LXMF 1.3.1 on RNS 1.6.1 (announce with ratchet and name, a message each way, both proved), and
`ic-selftest` (office, building's radio, classroom and a staff radio: settings reach every unit, alarms go out
during a lockdown, a message that reads like a command does nothing).

## USB updates and first-time setup

`tools/update-unit.bat` makes each room visit one command.
It uses PlatformIO's own Python, so nothing extra needs installing.

1. **Build and publish a release:**
   ```bat
   cd firmware
   pio run
   tools\update-unit.bat release
   ```
   This copies the four flash images and a `manifest.json` into `M:\ESP32S3_Audio_Cam_POE\releases\<version>`.
   Bump `kFirmwareVersion` in `src/core/Config.h` for each release.
2. **Update a unit:** plug the laptop into the unit's USB-C port and run `tools\update-unit.bat`.
   - It reads the unit's room and version first.
   - It flashes the newest release.
   - It checks the unit comes back with the new version **and the same room number**.
   - It never erases flash, so the room number, tuning, web password and network key are kept.
3. **New unit:**
   ```bat
   tools\update-unit.bat setup --flash --unit 214 --webpass <password> --netkey <key> --selftest
   ```
   Add `--burn-efuse` on boards with the camera on GPIO45, to fix the flash voltage permanently (see [bring-up](../Docs/bring-up.md)).

Every update and setup is logged to `updates.csv` in the releases folder.
If more than one Espressif device is plugged in, the tool won't guess: pass `--port COMx`.
