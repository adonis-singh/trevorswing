#!/usr/bin/env bash
# Regenerates the lifted MSM2 programs engine/shaders/msm2_<name>.comp from the install's Spider-Man2.exe
# (msm2_decompile.py lift); each is checked against MSM2's DXIL by its tests/render test.
set -euo pipefail
cd "$(dirname "$0")/../../.."
for name in CS_ApplyGBufferLighting_{DualAniso,Skin,Hair,Std} CS_SkinSSSBlur; do
  data/venv/bin/python engine/tools/shaders/msm2_decompile.py lift "$name" "engine/shaders/msm2_$name.comp"
done
