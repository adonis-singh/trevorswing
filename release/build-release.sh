#!/usr/bin/env bash
# Builds all binaries required for a Linux (Proton + Controller) TrevorSwing release
# and packages a clean, asset-free distribution bundle in dist/trevorswing-linux/.
#
# No game files, extracted assets, or development recordings are bundled.
# Players run trevorswing.py build + install against their own local GTA V Enhanced
# and Marvel's Spider-Man 2 PC installations.
set -euo pipefail

REPO="$(cd "$(dirname "$0")/.." && pwd)"
DIST="$REPO/dist/trevorswing-linux"
TARBALL="$REPO/dist/trevorswing-linux.tar.gz"

echo "[release] 1/5 Building GTA V Enhanced plugin (mingw-w64)..."
cmake -S "$REPO" -B "$REPO/gta/plugin/build" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$REPO/cmake/mingw.cmake"
cmake --build "$REPO/gta/plugin/build" --target TrevorSwing TrevorSwingCore TrevorSwingExeTls -- -j "$(nproc)"

echo "[release] 2/5 Building RageOpenV.asi (mingw-w64)..."
if [ ! -f "$REPO/data/anim/build/RageOpenV.asi" ]; then
    bash "$REPO/anim/loader/build_rageopenv.sh"
fi

echo "[release] 3/5 Building Linux native helpers (msm2_defaults, tse_msm2_extract)..."
mkdir -p "$REPO/release/build"
g++ -std=c++20 -O2 -I"$REPO/tests/swing" \
    "$REPO/release/msm2_defaults.cpp" "$REPO/tests/swing/pe.cpp" \
    -o "$REPO/release/build/msm2_defaults" -lm

if [ ! -x "$REPO/build/engine/tse_msm2_extract" ] && [ ! -x "$REPO/data/build-head/latest/build/engine/tse_msm2_extract" ]; then
    cmake -S "$REPO" -B "$REPO/build" -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build "$REPO/build" --target tse_msm2_extract -j "$(nproc)"
fi
MSM2_EXTRACT="$REPO/build/engine/tse_msm2_extract"
[ -x "$MSM2_EXTRACT" ] || MSM2_EXTRACT="$REPO/data/build-head/latest/build/engine/tse_msm2_extract"

echo "[release] 4/5 Building .NET 10 helper tools (ycdtool, tsimport, cwextract)..."
DOTNET="${DOTNET:-$([ -x "$REPO/data/tools/dotnet10/dotnet" ] && echo "$REPO/data/tools/dotnet10/dotnet" || command -v dotnet)}"
CW_DIR="${CODEWALKER_DIR:-$HOME/Games/tools/CodeWalker}"
if [ ! -f "$REPO/data/gta/ycdtool/ycdtool.dll" ]; then
    CODEWALKER_DIR="$CW_DIR" "$DOTNET" build "$REPO/gta/ycdtool" -c Release -o "$REPO/data/gta/ycdtool"
fi
if [ ! -f "$REPO/data/engine/bin/tsimport/tsimport.dll" ]; then
    CODEWALKER_DIR="$CW_DIR" "$DOTNET" build "$REPO/engine/importer" -c Release -o "$REPO/data/engine/bin/tsimport"
fi
if [ ! -f "$REPO/volumes/cwextract/bin/Release/net10.0/cwextract.dll" ]; then
    CODEWALKER_DIR="$CW_DIR" "$DOTNET" build "$REPO/volumes/cwextract" -c Release
fi

echo "[release] 5/5 Staging clean Linux bundle -> $DIST"
rm -rf "$DIST"
mkdir -p "$DIST/bin/ycdtool" "$DIST/bin/tsimport" "$DIST/bin/cwextract"

# Compiled plugin & Linux native helpers
cp -a "$REPO/gta/plugin/build/TrevorSwing.asi"       "$DIST/bin/"
cp -a "$REPO/gta/plugin/build/TrevorSwingCore.dll"   "$DIST/bin/"
cp -a "$REPO/gta/plugin/build/TrevorSwingExeTls.dll" "$DIST/bin/"
cp -a "$REPO/data/anim/build/RageOpenV.asi"          "$DIST/bin/"
cp -a "$REPO/release/build/msm2_defaults"            "$DIST/bin/"
cp -a "$MSM2_EXTRACT"                                "$DIST/bin/tse_msm2_extract"

# .NET helper assemblies
cp -a "$REPO/data/gta/ycdtool/."                       "$DIST/bin/ycdtool/"
cp -a "$REPO/data/engine/bin/tsimport/."               "$DIST/bin/tsimport/"
cp -a "$REPO/volumes/cwextract/bin/Release/net10.0/."  "$DIST/bin/cwextract/"

# Asset-generation & installer scripts (pure code, zero game assets)
mkdir -p "$DIST/release" "$DIST/anim" "$DIST/assets" "$DIST/re" "$DIST/gta/plugin/tools" "$DIST/volumes"
cp -a "$REPO/release/trevorswing.py"   "$DIST/release/"
cp -a "$REPO/release/launch.sh"        "$DIST/release/"
cp -a "$REPO/release/build_tuning.py"  "$DIST/release/"
cp -a "$REPO/release/ddl_loader.py"    "$DIST/release/"
ln -sfn release/trevorswing.py         "$DIST/trevorswing.py"
ln -sfn release/launch.sh              "$DIST/launch.sh"

for f in pack.py graph_data.py swing_anim_list.py animset_nodes.py bake_classes.py bake_fire.py \
         bake_swing.py retarget.py ycdxml.py bonemap.tsv bonemap_hunter.tsv; do
    cp -a "$REPO/anim/$f" "$DIST/anim/"
done
cp -a "$REPO/assets/msm2lib" "$DIST/assets/"
cp -a "$REPO/assets/extract_skeleton.py" "$REPO/assets/extract_anims.py" "$DIST/assets/"
cp -a "$REPO/re/msm2.py" "$REPO/re/reflect.py" "$REPO/re/enums.py" "$DIST/re/"
cp -a "$REPO/gta/plugin/tools/wam_graph.py" "$REPO/gta/plugin/tools/camera_shakes.py" \
      "$REPO/gta/plugin/tools/webwings.py" "$REPO/gta/plugin/tools/spidersense_fx.py" \
      "$REPO/gta/plugin/tools/web_fx.py" "$DIST/gta/plugin/tools/"
cp -a "$REPO/volumes/run_world.sh" "$REPO/volumes/merge_world.py" "$REPO/volumes/gta_collision.py" \
      "$REPO/volumes/render.py" "$REPO/volumes/features.py" "$REPO/volumes/gen_volumes_v1.py" \
      "$REPO/volumes/candidates.py" "$REPO/volumes/gen_ledgepaths.py" "$REPO/volumes/runtime.py" \
      "$REPO/volumes/ledge_format.py" "$DIST/volumes/" 2>/dev/null || true
# Copy any remaining Python modules imported by volumes/
for py in "$REPO"/volumes/*.py; do
    cp -a "$py" "$DIST/volumes/"
done
cp -a "$REPO/README.md" "$REPO/LICENSE" "$DIST/"

tar -C "$REPO/dist" -czf "$TARBALL" "trevorswing-linux"
echo "[release] Done: $TARBALL ($(du -h "$TARBALL" | cut -f1))"
