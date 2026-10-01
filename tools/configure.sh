#!/usr/bin/env bash
# Configures <source>/build (clang) or <source>/build-mingw (the Windows plugin toolchain) for a checkout of
# this repo, the way tools/headcheck.sh builds. Every worktree under the repo shares one ccache
# (data/ccache): paths under the repo are hashed relative to the build dir and the build dir itself is not
# hashed, so the same file in two worktrees at the same depth is one cache entry.
# Usage: tools/configure.sh <source dir> [mingw]
set -eu
SRC=$(realpath "$1")
REPO=$(dirname "$(git -C "$SRC" rev-parse --path-format=absolute --git-common-dir)")
CC_DIR="$REPO/data/ccache"
mkdir -p "$CC_DIR"
[ -f "$CC_DIR/ccache.conf" ] || printf 'max_size = 40G\n' > "$CC_DIR/ccache.conf"
L="env;CCACHE_DIR=$CC_DIR;CCACHE_BASEDIR=$REPO;CCACHE_NOHASHDIR=1;ccache"
if [ "${2:-}" = mingw ]; then
  exec cmake -S "$SRC" -B "$SRC/build-mingw" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$SRC/cmake/mingw.cmake" \
    -DCMAKE_CXX_SCAN_FOR_MODULES=OFF -DCMAKE_C_COMPILER_LAUNCHER="$L" -DCMAKE_CXX_COMPILER_LAUNCHER="$L"
fi
exec cmake -S "$SRC" -B "$SRC/build" -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang \
  -DCMAKE_CXX_SCAN_FOR_MODULES=OFF -DCMAKE_C_COMPILER_LAUNCHER="$L" -DCMAKE_CXX_COMPILER_LAUNCHER="$L"
