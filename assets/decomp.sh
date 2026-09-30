#!/usr/bin/env bash
# Decompile functions by RVA into data/msm2/decomp/<rva>.c using a private Ghidra project
# (data/msm2/ghidra, separate from the RE workstream's project) and re/ghidra/Decompile.java.
# Usage: assets/decomp.sh <rva> [<rva> ...]
# One-time setup: analyzeHeadless data/msm2/ghidra msm2a -import ~/Games/MSM2/Spider-Man2.exe -noanalysis
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$REPO/data/msm2/decomp"
mkdir -p "$OUT"
GHIDRA_HEADLESS_MAXMEM=16G /opt/ghidra/support/analyzeHeadless "$REPO/data/msm2/ghidra" msm2a \
  -process Spider-Man2.exe -noanalysis \
  -scriptPath "$REPO/re/ghidra" -postScript Decompile.java "$OUT" "$REPO/re/names.tsv" "$@" \
  2>&1 | grep -E "decompiled|could not|ERROR|Exception" || true
