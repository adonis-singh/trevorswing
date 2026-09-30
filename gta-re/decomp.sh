#!/usr/bin/env bash
# Decompile functions by RVA with Ghidra headless into data/gta-re/decomp/<rva>.c
# Usage: gta-re/decomp.sh <rva> [<rva> ...]      (hex, function start RVAs of the runtime dump)
# One-time setup: gta-re/decomp.sh --import   (imports data/gta-re/GTA5_Enhanced.dump.exe without analysis)
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$REPO/data/gta-re/decomp"
PROJ="$REPO/data/gta-re/ghidra"
mkdir -p "$OUT" "$PROJ"
exec 9>"$REPO/data/gta-re/ghidra.lock"
flock 9
if [ "${1:-}" = "--import" ]; then
  GHIDRA_HEADLESS_MAXMEM=24G /opt/ghidra/support/analyzeHeadless "$PROJ" gta5 \
    -import "$REPO/data/gta-re/GTA5_Enhanced.dump.exe" -noanalysis -overwrite 2>&1 | tail -3
  exit 0
fi
GHIDRA_HEADLESS_MAXMEM=24G /opt/ghidra/support/analyzeHeadless "$PROJ" gta5 \
  -process GTA5_Enhanced.dump.exe -noanalysis \
  -scriptPath "$REPO/gta-re/ghidra" -postScript Decompile.java "$OUT" "$REPO/gta-re/names.tsv" "$@" \
  2>&1 | grep -E "decompiled|could not|ERROR|Exception" || true
