#!/bin/bash
# Renders every retargeted clip (data/anim/retarget/*.npz) in headless Blender and assembles one contact sheet per clip:
# rows = frames, columns = front and side views; in each tile the MSM2 source is left, the GTA retarget right.
# Usage: anim/render_retarget.sh [frames per clip, default 5]  ->  data/anim/renders/<clip>.png
set -euo pipefail
cd "$(dirname "$0")/.."
n=${1:-5}
frames=data/anim/renders/frames
rm -rf "$frames" && mkdir -p "$frames"
blender -b --factory-startup --python anim/render_retarget.py -- "$frames" "$n" data/anim/retarget/*.npz >/dev/null
for npz in data/anim/retarget/*.npz; do
  clip=$(basename "$npz" .npz)
  tiles=()
  for f in "$frames/${clip}"_f*_front.png; do
    fr=${f%_front.png}; fr=${fr##*_f}
    tiles+=(-label "frame $fr front" "$f" -label "frame $fr side" "${f%_front.png}_side.png")
  done
  magick montage -font DejaVu-Sans -pointsize 18 "${tiles[@]}" -tile 2x -geometry 600x467+4+4 \
    -title "$clip: MSM2 source (left) vs GTA retarget (right)" "data/anim/renders/$clip.png"
  echo "data/anim/renders/$clip.png"
done
