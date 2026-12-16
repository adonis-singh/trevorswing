#!/usr/bin/env bash
# Whole-map swing volumes and ledge paths for the Phase 1 host (GTA plugin): run.sh's pipeline (extract, heightmap,
# features, v1 volumes, candidates, ledge paths) on 1.5 km tiles of the map, each over its tile plus a 150 m margin, in
# data/gta/world/<x>_<y>/ (TS_GTA_DATA), then merge_world.py. A tile with no collision (open sea) fails and is listed
# in data/gta/world/failed.txt. Resumable: a tile with data/gta/world/<x>_<y>/done is skipped.
# Usage: volumes/run_world.sh [parallel tiles, default 3]   (each tile on 3 cores)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(dirname "$HERE")"
export GTA="${GTA_DIR:-$HOME/Games/GTAV}" HERE REPO
if [ -z "${DOTNET:-}" ]; then
    if [ -x "$REPO/data/tools/dotnet10/dotnet" ]; then
        DOTNET="$REPO/data/tools/dotnet10/dotnet"
    else
        DOTNET="$(command -v dotnet)"
    fi
fi
export DOTNET
export CWEXTRACT_DLL="${CWEXTRACT_DLL:-$HERE/cwextract/bin/Release/net10.0/cwextract.dll}"
export VOL_PYTHON="${VOL_PYTHON:-$([ -x "$HERE/.venv/bin/python" ] && echo "$HERE/.venv/bin/python" || command -v python3)}"
JOBS="${1:-3}"
export TS_GTA_ROOT="${TS_GTA_ROOT:-$REPO/data/gta}"
W="$TS_GTA_ROOT/world"
mkdir -p "$W"
: > "$W/failed.txt"
tile() {  # tile <x> <y>: the tile [x, x + 1500) x [y, y + 1500), on the 3 cores of a free slot
    local x=$1 y=$2 d="$W/${1}_${2}" slot
    [ -f "$d/done" ] && return 0
    mkdir -p "$d"
    local r=($((x - 150)) $((x + 1650)) $((y - 150)) $((y + 1650)))
    for slot in $(seq 0 9); do exec {fd}>"$W/slot.$slot"; flock -n "$fd" && break; exec {fd}>&-; done
    local cpus="$((slot * 3))-$((slot * 3 + 2))"
    (
        export TS_GTA_DATA="$d" OMP_NUM_THREADS=3 OPENBLAS_NUM_THREADS=3
        run() { taskset -c "$cpus" nice -n 10 "$@" >> "$d/log" 2>&1 || exit 1; }
        cd "$HERE"
        run "$DOTNET" "$CWEXTRACT_DLL" "$GTA" "$d/collision" "${r[@]}" 3.0
        run "$DOTNET" "$CWEXTRACT_DLL" "$GTA" "$d/collision_props" "${r[@]}" 0.3
        run "$VOL_PYTHON" render.py heightmap
        run "$VOL_PYTHON" features.py
        run "$VOL_PYTHON" gen_volumes_v1.py npz
        run "$VOL_PYTHON" candidates.py
        run "$VOL_PYTHON" gen_ledgepaths.py npz
        command rm -rf "$d/collision" "$d/collision_props" "$d/features"
        touch "$d/done"
    ) || echo "${x}_${y}" >> "$W/failed.txt"
    echo "$(date +%T) tile ${x}_${y} $([ -f "$d/done" ] && echo done || echo failed)"
}
export -f tile
export W
# The map: the static bounds of data/engine/cache_host_world span x -4004..5146, y -4542..8360.
for y in $(seq -4500 1500 7500); do
    for x in $(seq -4500 1500 4500); do
        echo "$x $y"
    done
done | xargs -P "$JOBS" -L 1 bash -c 'tile "$@"' _
"$VOL_PYTHON" "$HERE/merge_world.py"
