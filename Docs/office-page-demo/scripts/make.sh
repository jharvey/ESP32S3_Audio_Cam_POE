#!/bin/bash
# Make both made-up-plan demo videos: start the fake office unit, record and render each scene, stop it.
set -e
cd ~/r3src/video/demo
python3 server.py ../core 8104 > server.log 2>&1 &
SRV=$!
trap 'kill $SRV' EXIT
sleep 1
./render.sh people 33 people-sensors.mp4  "0|7|The office page fed by 35 simulated units. A made-up demo plan, not the school."  "7|14|Black dots: people seen by each unit's mmWave sensor. Two walk the floor 1 hall; one goes into the office (104)."  "14|24|A pupil leaves room 110, walks down the hall and goes into room 109. The person in the office comes back out."  "24|33|Under each plan: how many people that floor's sensors see. The page reads the office unit every 2 s."
./render.sh idle 27 normal-idle.mp4  "0|9|A normal school day: every unit green, no calls, no faults, no emergency."  "9|18|The page reads the office unit every 2 s: the people dots follow the sensors."  "18|27|Bottom right: speak to all rooms, record a message, or start an emergency with two presses."
for t in 3 12 20 31; do ffmpeg -y -loglevel error -ss $t -i people-sensors.mp4 -frames:v 1 -q:v 3 chk$t.jpg; done
ffmpeg -y -loglevel error -ss 20 -i normal-idle.mp4 -frames:v 1 -q:v 3 chkidle.jpg
