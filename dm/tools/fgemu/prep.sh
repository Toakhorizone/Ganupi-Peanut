#!/bin/bash
# GANUPI: prep.sh <folder>: a DM_FG_CHECK recording's PNGs as raw RGB at the generated frame's size, which is what fgemu reads (the size: main.cpp W, H)
cd "$1" || exit 1; wh=$(ffprobe -v error -show_entries stream=width,height -of csv=p=0 "$(ls lsfg-*-in.png | head -1)"); w=${wh%%,*}; h=${wh##*,}
[ -n "$w" ] && [ -n "$h" ] || { echo "no lsfg-*-in.png in $1"; exit 1; }
for f in lsfg-*-in.png lsfg-*-truth.png lsfg-*-gen0.png; do o=${f%.png}.rgb; [ -s "$o" ] || ffmpeg -v error -y -i "$f" -vf scale=$w:$h:flags=bilinear -f rawvideo -pix_fmt rgb24 "$o"; done
echo "$w $h" > size.txt
