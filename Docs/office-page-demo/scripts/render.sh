#!/bin/bash
# render.sh <scene> <seconds> <out.mp4> "<t0>|<t1>|caption" ...   frames -> 30 fps H.264 with a caption bar underneath
set -e
cd ~/r3src/video/demo
scene=$1; secs=$2; out=$3; shift 3
rm -rf "frames-$scene" && venv/bin/python record.py "$scene" "$secs" "frames-$scene"
font=/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
vf="fps=30,scale=1920:1000:flags=lanczos,pad=1920:1080:0:0:color=0x1d2330"
i=0
for c in "$@"; do
  IFS='|' read -r a b t <<<"$c"
  printf '%s' "$t" > "frames-$scene/cap$i.txt"
  vf="$vf,drawtext=fontfile=$font:textfile=frames-$scene/cap$i.txt:x=28:y=1022:fontsize=28:fontcolor=white:enable='between(t,$a,$b)'"
  i=$((i+1))
done
ffmpeg -y -loglevel error -f concat -safe 0 -i "frames-$scene/list.txt" -vf "$vf" -t "$secs" \
  -c:v libx264 -preset slow -crf 18 -pix_fmt yuv420p -movflags +faststart "$out"
ffprobe -v error -show_entries format=duration -of csv=p=0 "$out"
