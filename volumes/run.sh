#!/usr/bin/env bash
# Full pipeline: extract downtown collision, verification renders + landmark report, features, feature renders,
# v1 swing volumes + runtime file (+ C++ query check), launch/corner candidates, MSM2 comparison statistics.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(dirname "$HERE")"
GTA="${GTA_DIR:-$HOME/Games/GTAV}"
REGION=(-1100 700 -1500 100)   # xmin xmax ymin ymax, GTA world metres
MIN_PROP_HEIGHT=3.0

dotnet "$HERE/cwextract/bin/Release/net10.0/cwextract.dll" "$GTA" "$REPO/data/gta/collision" "${REGION[@]}" "$MIN_PROP_HEIGHT"
cd "$HERE"
.venv/bin/python render.py
.venv/bin/python features.py
.venv/bin/python render_features.py
.venv/bin/python gen_volumes_v1.py
g++ -std=c++17 -O2 -o /tmp/tsvol_check runtime/tsvol_check.cpp
/tmp/tsvol_check "$REPO/data/gta/volumes/gta_swing_volumes_v1.tsvol"
.venv/bin/python candidates.py
.venv/bin/python compare_stats.py
