#!/usr/bin/env bash
# Builds RageOpenV.asi (open-source mods-folder loader for GTA V Legacy/Enhanced, GPLv3,
# github.com/Chiheb-Bacha/RageOpenV) with mingw into data/anim/build/. Source pinned to f742117 plus
# rageopenv-mingw.patch (GCC vtable layout for the fiDevice destructor slot, set_call template, a wide printf).
# Not redistributed: source and binary stay under data/.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$ROOT/data/anim/src/RageOpenV"
OUT="$ROOT/data/anim/build"
OBJ="$OUT/rageopenv-obj"
if [ ! -d "$SRC" ]; then
  git clone -q https://github.com/Chiheb-Bacha/RageOpenV "$SRC"
  git -C "$SRC" checkout -q f742117
  git -C "$SRC" submodule update -q --init
  git -C "$SRC" apply "$ROOT/anim/loader/rageopenv-mingw.patch"
fi
mkdir -p "$OBJ/inc"
echo '#include <windows.h>' > "$OBJ/inc/Windows.h"
M="$SRC/src/vendor/minhook/src"
for f in "$M/hook.c" "$M/buffer.c" "$M/trampoline.c" "$M/hde/hde64.c"; do
  x86_64-w64-mingw32-gcc -O2 -c "$f" -o "$OBJ/$(basename "$f" .c).o"
done
for f in "$SRC"/src/main.cpp "$SRC"/src/hooks/*.cpp "$SRC"/src/gtav/rage/fiDevice.cpp "$SRC"/src/utils/log.cpp; do
  x86_64-w64-mingw32-g++ -std=c++20 -O2 -w -I"$SRC/src" -I"$OBJ/inc" -include fstream -include unordered_map \
    -include mutex -include shared_mutex -c "$f" -o "$OBJ/$(basename "$f" .cpp).o"
done
x86_64-w64-mingw32-g++ -shared -static -s "$OBJ"/*.o -o "$OUT/RageOpenV.asi" -lversion
echo "built $OUT/RageOpenV.asi"
