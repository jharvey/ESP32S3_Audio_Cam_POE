# Office page demo videos

Two short videos of the office page (`/school`) as the firmware serves it, fed by 35 simulated units on a
made-up floor plan. Nothing in them is a real building.

| Video | Length | What it shows |
|---|---|---|
| `people-sensors.mp4` | 33 s | Two people walk the floor 1 hall and one goes into the office (104). A pupil leaves room 110 and goes into 109. Black dots are the people each unit's mmWave sensor sees; the count under each plan is that floor's total. |
| `normal-idle.mp4` | 27 s | A normal school day: every unit green, no calls, no faults, no emergency. |

The videos were recorded on 2026-11-29 from the page sources in `firmware/src/core/SchoolPage.cpp` and
`FloorPlanJs.cpp` as they were in the working tree that day.

## How they are made

The scripts are in `scripts/`. They ran on a Debian machine with `chromium`, `ffmpeg`, DejaVu fonts and a Python
venv holding `playwright`.

- `server.py <core-dir> [port]` is a fake office unit. It serves the real page and `/floorplan.js`, taken verbatim
  from the two source files, and answers `/api/school` with a scripted set of units and the people their sensors
  see. `POST /api/_scene?name=people|idle` restarts a scene.
- `record.py <scene> <seconds> <outdir>` opens the page in headless Chromium, loads a made-up plan (a DXF built in
  the script, read by the page's own DXF reader), starts the scene and saves screenshots with their times.
- `render.sh <scene> <seconds> <out.mp4> "<t0>|<t1>|caption" ...` records a scene and turns the frames into a
  30 fps H.264 video with a caption bar underneath.
- `make.sh` starts the server, makes both videos with their captions and stops the server.

The paths in `render.sh` and `make.sh` (`~/r3src/video/demo`, `../core`, `venv`) are the ones used on that machine;
change them to suit. `../core` is a copy of `firmware/src/core` (the server needs `SchoolPage.cpp`,
`FloorPlanJs.cpp` and `Config.h`).
