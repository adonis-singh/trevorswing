#!/usr/bin/env bash
# Decompile functions by RVA with Ghidra headless into data/re/decomp/<rva>.c
# Usage: re/decomp.sh <rva> [<rva> ...]      (hex, function start RVAs)
# One-time setup (done): analyzeHeadless data/re/ghidra msm2 -import Spider-Man2.exe -noanalysis
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$REPO/data/re/decomp"
mkdir -p "$OUT"
exec 9>"$REPO/data/re/ghidra.lock"
flock 9
GHIDRA_HEADLESS_MAXMEM=16G /opt/ghidra/support/analyzeHeadless "$REPO/data/re/ghidra" msm2 \
  -process Spider-Man2.exe -noanalysis \
  -scriptPath "$REPO/re/ghidra" -postScript Decompile.java "$OUT" "$REPO/re/names.tsv" "$@" \
  2>&1 | grep -E "decompiled|could not|ERROR|Exception" || true
