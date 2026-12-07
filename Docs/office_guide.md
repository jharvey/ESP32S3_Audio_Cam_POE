# Office guide

For the office: talking to the school, watching the units, and (later) room calls, chimes and emergencies.
Features marked *(planned)* are on the roadmap but not in the units yet.

## Office console

Today: the PC office console (`firmware/sim/console`), a Windows program. *(Planned: the web console, below.)*

- **Room grid:** every unit with its link (Ethernet / Wi-Fi), power (PoE / battery and level), uptime and any
  problem. Red = needs someone now (offline, duplicate number, TALK held, battery low); orange = working but degraded
  (on Wi-Fi with PoE power, muted). Units listed in the rooms file but never heard are shown too. The line above
  the grid counts the units that need attention.
- **All-call:** hold the button to talk to every room with the PC microphone.
- **Call selected room:** select a room and hold the button; only that room hears you (all units of a room group,
  such as the gym). The room hears a two-note chime and shows `CAL`; start speaking after the chime (about half a
  second). When the room holds TALK within 10 s, only the office hears the answer ("214 answers the office" in
  the log).
- **Call its floor:** every room on the selected room's floor (214 -> all 2xx rooms).
- **Rooms calling the office:** a room that holds DOWN 2 s shows blue, "CALLING THE OFFICE", with a beep. Call
  it back to answer; that clears it.
- **Calls list:** every call, newest first: rooms calling the office ("answered by the office after 12 s", or
  **MISSED** in red if the room stopped calling before anyone called back) and the office's calls ("answered by
  214" or "no answer"). The line above the room grid counts missed calls. Every call is also added to
  `intercom-calls.csv` next to the console program, for a record you can open in Excel.
- **Commands:** send a console command to one unit, a room or all units (signed with the network key), for example
  `get`, `set volume_db -6`, `save`, `cal`, `selftest result`.
- **Open web page** of the selected unit.
- **Mute TALK 15 min / Unmute:** stops the selected unit's TALK (a stuck button, misuse). The room still hears
  all-calls and other rooms. The mute ends by itself after 15 minutes.
- **Coupling test: doors closed / ... doors open:** run both once after installation (and after moving units),
  with the school quiet: every unit plays a short sweep in turn and works out which rooms hear each other. The two
  results are kept apart; rooms are played quieter by the louder of the two, and units that hear each other like
  their own speaker (the gym) are grouped from the doors-closed run.

**Installer tests on the school page:** the **Installer tests** panel starts the same coupling tests (doors closed
or open) on every unit, and **Auto-tune the selected room** on one room (click its card first). They can be
protected with a tests password, set on the office unit's USB console: `testpass <password>` (`testpass off`
removes it). No password is set at first, so anyone with the web login can run them.

## School status page (web console, step 1)

Open `http://<office unit's address>/school` in Chrome, Edge or Firefox on the office PC (same login as the
unit's own page; the office unit is room 105: `http://10.42.1.5/school`). It shows every unit, floor by floor,
updated every 2 seconds:
- green OK; yellow talking; blue calling the office; orange degraded (on Wi-Fi with PoE power, muted);
- red: offline (with when it was last heard), duplicate number, TALK held, battery low, output shorted (`oL`);
- the line at the top counts units online, offline, calling, talking and needing attention.

Any unit can show this page, so it still works if the office unit is the one that failed.

**Four-part screen:** once a floor plan is loaded, the page is split in four: one part per floor (three floors), and a
fourth part with **Hold to talk to ALL rooms**, the rooms waiting for the office, the emergency buttons and **Setup**.
Setup (devices, highlight areas and backup, the rooms list, features, timed events, commands, installer tests and the log) opens below the four parts when
the unit's web password is typed, and **Lock setup** closes it again. On a narrow screen the parts stack.

**Where the dots sit:** each intercom's dot is put just inside its room's door, the door nearest the middle of the building. Use **Move dots** where the real spot differs. Intercoms that share a room (give them that room's number as their `group`, for example the gym's four with `group 208`) go to doors far apart, and the room gets an **Entire ...** button in its middle: hold it to talk to all of them; hold one dot to talk to that intercom alone.

**Floor plan:** press **Load a DXF floor plan…** and pick the school's DXF drawing. Each layer that has room
numbers in its labels (like `ART 101`) becomes a floor, and all floors are shown side by side with every unit as a
coloured dot on its room (same colours as above); a floor's title gets a red or blue dot when something on that floor
needs attention or is calling. **Hold to talk to the whole building** on the plan talks to every room while it is held.
Calling a room takes two steps, so a slip of the mouse calls nobody. First click an intercom's dot, or its room: a
little window opens beside it and asks **Call intercom N?** Then press **Place call** (the room rings for 10 seconds
and the teacher answers with TALK), hold **Hold to talk** to speak to the room at once, or press **Cancel**. Nothing is
sent to the room until a button in that window is pressed. A click in a closet, storage room or corridor with no
intercom of its own picks the nearest intercom, if one is close.

**A room calls the office:** the room is listed under **Waiting for the office** with a **Hold to answer** button.
Hold it and speak: the room hears the office, the call is taken off the list, and the teacher replies with TALK.
A silent call for help has no such button.

**People on the plan:** the blue wedge at each intercom is what its sensor sees: 60 degrees either side of where it
faces, out to 6 m (20 ft), as far as the room's walls. The badge in the wedge is the number of people it sees: **0**,
**1**, **2** or **3+**. A sensor follows three people at most. With one or two, a black dot shows where each one is;
with three or more only the badge is shown.
Units whose number isn't a room on the drawing (the gym units 299, 298, ...) are listed above the map: click one,
then click where it hangs (one per corner of the gym). **Move dots** rearranges them. The drawing and the positions
are kept in this browser only (they are not stored on the unit and are not part of the firmware), so load the DXF
once on each office PC; positions clicked on one PC have to be clicked again on another.

On the map, a room is anywhere inside its walls (or just outside them):
- **Click** a room: picks it, like clicking its card (for calls, commands and auto-tune).
- **Hold** a room: talk to it from the PC microphone while you hold; release to stop. It hears a chime first.
- **Double-click** a room: ring it. Its unit chimes every 2 seconds and blinks its lights for 10 seconds; the
  teacher answers with TALK and you hear them on the office unit. Nobody answering leaves a missed-call blink
  on the unit. Double-clicking the gym rings all the gym units.

**Talking from the PC:** hold **Hold to talk to everyone** (or the space bar) and speak into the PC's microphone
or headset: the unit sends it to every room as an office all-call, and the meter shows your voice level. Rooms
that answer are heard on the office unit's own speaker. Use a headset if the PC is next to the office unit.

**Calling one room or a floor (R2):** click the room's card (it gets a blue outline), choose **The selected room**
or **The selected room's floor** in the list, and hold **Hold to call room 214**. Only that room (all units of a
room group, e.g. the gym) or that floor hears you, after a chime; the room's answer comes back to the office unit.

The first time, the browser asks to use the microphone: allow it. Browsers only allow the microphone on secure
pages, and the unit's page is plain `http://` on the intercom network, so set this once on the office PC:
- **Chrome / Edge:** open `chrome://flags/#unsafely-treat-insecure-origin-as-secure` (Edge:
  `edge://flags/#unsafely-treat-insecure-origin-as-secure`), enable it, enter the office unit's address (for
  example `http://10.42.1.5`, the office unit, room 105) and restart the browser.
- **Firefox:** in `about:config` set `media.devices.insecure.enabled` and `media.getusermedia.insecure.enabled`
  to `true`.

*(Planned: HTTPS on the units, so no setting is needed.)*

## Watching for problems

| Shown | Meaning |
|---|---|
| Unit offline (red) | No network or no power |
| On Wi-Fi with PoE power (`E1` on the unit) | The network cable or switch port is faulty |
| Battery and low | A portable unit away from its cable |
| `oL` output shorted (red) | A lamp, MISC or servo cable is shorted or overloaded; the unit switched that output off and keeps working. Check the cable |
| Duplicate (`dUP`) | Two units on one room number |
| TALK held over 2 minutes (red) | A button may be stuck: **Mute TALK 15 min**, then have the button checked |
| Muted (orange) | The office muted the unit's TALK; it ends by itself or with **Unmute** |

## Planned

- **Timed events (R2.1, in code, not yet in the units):** each unit keeps the schedule and plays its own chimes.
  Easiest from the school page's **Timed events** panel: pick the time, days, sound and who hears it
  (everyone, the selected room or its floor) and press Add; Delete number, Skip today / Resume today and
  days off work the same way. Every change is sent to all units, so their schedules stay identical. Set the
  time zone once first, in the Commands panel: `tz -300 us` to all units (US Eastern with daylight saving).
  The same commands work from the PC console: `sched add 11:30 mon-fri lunch`, `sched add 8:00 mon-fri bell
  floor 2`, `sched`, `sched del 2`, `dayoff add 2026-12-24`, `skip today`. Units get the time from the school's
  time server (`ntp`), or from the PC console every 10 minutes.
- **Commands panel (school page, R2):** send any console command to all units or the selected room (for
  example `stats`, `version`, `group 299`); the replies appear underneath. The page's unit signs them with its
  network key, so set `netkey` on it (USB) first; it also needs the clock.
- **Emergency mode (R3):** an alarm button opens the camera covers, starts the video to the NVR and flashes the
  alarm light in every room.

## A room calls the office

- **A short press of OFFICE:** the room's intercom rings (two short warbles every 2 seconds) and shows `oFC`. The office unit, its stand-in and any unit that shares the office's room (`group`) ring too, blink the calling room's number and flash their lights. The school page highlights the room and rings on the PC if the browser allows sound.
- **Nobody answers in 10 seconds:** the ringing stops and every device goes back to normal. The log keeps "called the office: no answer".
- **OFFICE pressed again while it rings, or held 1.5 seconds (feature "Help needed", on at first):** the room shows `HLP`. This call does not give up after 10 seconds: it stays in the waiting list for 5 minutes or until the office answers, and the office units ring again every 30 seconds.
- **TALK and OFFICE held together for 1 second (feature "Silent help call", on at first):** a silent help call. Nothing sounds in the room; the third dot on its display is the only sign. The office unit plays what the room's microphone hears for 2 minutes. Pressing OFFICE alone in the room cancels it. The two fingers need not land together: each button waits a moment before it acts.
- **On the school page** a call for help fills the screen: which room, **Hold to talk to room N** (not for a silent call), **Lockdown now** and **Help is on the way: close this call**. **Show the plan** folds it into a bar at the top.

## The office unit beeps: the office page is not open

With `consolewatch N` set (Setup, Options on the school page; N = 1 to 60 minutes), the acting office unit gives two
short beeps every 30 seconds once no PC has had the school page open for N minutes. A closed browser or a PC that
is off is noticed this way. It is silent in quiet hours and during an emergency.

- **To stop it:** open the school page on a PC. The beeps stop in a few seconds.
- **The PC cannot be used right now:** hold **OFFICE** on the office unit for 3 seconds, until it chimes. The beeps
  stay quiet for 1 hour and then start again. Rooms calling the office, calls for help and alarms sound as always.
  The log keeps a line. The quiet ends at once when the page is open again, so the next time is heard.
  `consolewatch quiet [MIN]` does the same from the command line (60 minutes if left out, up to 240).
- While the unit beeps for its page, OFFICE on that unit does nothing else.
- **The office version of the case has a QUIET button** (small and round, above TALK). One press on an
  office unit does the same without holding: the beep for the page is quiet for 1 hour. While the unit rings for a room,
  QUIET stops the ringing at that unit; the call still waits on the page, and a call for help rings again after 5 minutes.
  A new call rings as always. QUIET does nothing to an emergency and nothing on a classroom unit.
- **Which switch is which (6 Dec 2026):** TALK is PB11, OFFICE PB7, the red button PB4 and QUIET PB10; SETUP (PB2),
  MODE, UP and DOWN are under the cover. The board names each switch.

**Cards for the office** (in the board repository, folder `enclosure`): `office_card.html` prints the small card
for the holder on the office unit (buttons on the front, what the sounds mean on the back), and
`office_wall_card.html` prints one Letter sheet to laminate and pin up next to it. Write the school page's address
on both before laminating.

## Emergency: how to start it and how to clear it

- **Start, from any intercom:** lift the clear lid and press the **red button**. Every unit goes to lockdown at once: no holding, no counting. (Feature "Red button", on at first.)
- **Start, from the office:** on the school page press **Lockdown**, **Evacuate** or **Shelter**. Every unit shows `LoC`, `EUA` or `SHE`, flashes its alarm light and plays the signal (one minute; evacuate five minutes). Talking from the page or the office unit still gets through.
- **What the office sees:** the school page fills with a red panel: which room's red button was pressed and when, and what to do (call 911, speak to the school, follow the school's plan). The operator does not have to start or decide anything.
- **Clear:** on the school page only, with the web password: **False alarm: all clear** on the red panel, or **All clear** in the Emergency box. No intercom can clear an emergency, not even the office unit.
- An emergency nobody clears ends by itself after 4 hours.
- **What the operator is told:** each alarm panel lists numbered steps (who to call, what to announce, when to clear). They start as a draft for lockdown, evacuate, shelter, help needed and the silent help call. Change them in Setup, **What the operator is told**, to match the school's own emergency plan, and fill in the parts in [CAPITALS]. They are kept in the browser and in the backup file.

## The camera shutter

A paddle on a small servo covers the camera lens. It has three places:

- **Closed:** the paddle is over the lens. This is the normal state; the camera cannot see.
- **Open:** a silent help call. The paddle creeps aside over about 5 seconds, quietly, and stays inside the case, so nothing in the room shows that the camera is on.
- **Flag out:** any emergency (lockdown, evacuate, shelter). The paddle swings out of the slot in the side of the case in about a second, so everyone in the room sees that the camera is on.

When the call or the emergency ends, the paddle closes again slowly. The servo gets power only while it moves.

To set it up (USB or the unit's own web page): `shutter closed`, `shutter open`, `shutter flag` move it by hand and `shutter auto` gives it back; `shutterus 600 1500 2400` sets the servo's pulse width in microseconds for the three places and saves it. The servo plugs into header J8 (the fourth servo output).

## Radio messages to staff

Not tested on real radios yet (firmware 0.5.8).

Staff who carry a T-Deck or a phone with Sideband and a LoRa radio can get text messages from the office by
radio, and write back. It works without the network and without phones or the internet.

- **Switch it on:** Setup, **S.7 Radio messages**, **Switch on**. The page shows the office's address. Staff add
  that address as a contact on their radio.
- **Add the people who must hear about alarms:** type the address their radio shows and a name, press **Add**.
  Up to 8. Each of them gets a message when a lockdown, shelter in place or evacuation starts, at the all clear,
  and when a room calls for help.
- **Write to them:** choose a name or **All contacts**, type up to 200 characters, press **Send**. The radio is
  slow: allow a few seconds per person. The page says when the message arrived, or that it did not after three
  tries (out of range or switched off).
- **What they write back** is listed under **Messages received**, and the office unit chimes once.
- A message is only text. Nobody can start or clear an emergency, or change anything, by writing to the office.
  **NOT VERIFIED** beside a message means that radio had not been heard before, so the sender could not be checked.
- A radio must have been switched on near the building once before a message can reach it. **NOT HEARD YET**
  beside a contact means that has not happened.
- If the school's network key is ever changed, the office gets a new address and staff must add it again.

## Setup: devices, highlight areas and backup

Open Setup with the web password. The first panel is **Devices, highlight areas and backup**.

- **A new device:** set its number on the device itself (hold SETUP for 3 seconds; UP and DOWN change the blinking digit; MODE goes to the next digit and saves on the last). It then appears in the Device list marked **NEW**. Pick it, press **Put it on the plan** and click the spot on the wall where it hangs.
- **A highlight area:** for a device that watches a hall or another place without a room number, press **Draw its highlight area**, click the corners of what its camera sees, then **Finish**. The area is drawn faintly, lights up when that device calls or talks, and a click anywhere inside it picks the device. **Remove its area** takes it away.
- **Room and device areas:** a room's area is what lights up on the plan for that room and where a click picks it; it is worked out from the walls. A device without a room (a hall monitor) can be given an area of its own. Press **Edit room and device areas** to open a window of its own, with one floor shown large:
  - Choose the floor, then a room or a device in the lists (or click a room on the plan). Ones already set by hand are green.
  - **Fill** (rooms): click inside the room and the space fills up to its walls. Click more spaces to add them: each part of a gym floor, a closet.
  - **Outline** (rooms and devices): click each corner in turn and press Enter. Then drag a corner to move it, click on a line to add a corner there, and double-click or right-click a corner to remove it. Use this for hallways and wherever a fill runs out through a gap in the walls.
  - The mouse wheel zooms and the right button drags the plan. Ctrl+Z undoes, Esc lets go of the room or device, **Done** closes the window. Everything is saved as you go, in the browser and in the backup file.
- **Changing the plan needs Setup open:** Move dots, Load another DXF, Remove and the area editor are only there after the web password.
- **An existing device:** pick it, press **Read its settings**, change a line (`unit=` is its number, `group=` the room it shares with other devices) and press **Send the changed lines**. Only the changed lines are sent, signed with the network key. Passwords and keys are never read or sent this way: those are set over USB.
- **Backup:** **Save a backup file** asks every device for its settings and saves one file with the plan, the dots, the areas and all device settings. The file holds the floor plan, so keep it private.
- **Restore:** **Restore from a backup file** puts the plan, dots and areas back in this browser (for a new office PC). Device settings are not sent by themselves. For a replaced or reset device, set its number on the device, pick it on the line below and press **Send it its saved settings**.
