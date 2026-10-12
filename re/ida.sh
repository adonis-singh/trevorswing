#!/usr/bin/env bash
# Questions to the IDA database of Spider-Man2.exe (data/re/ida/msm2.i64: full auto-analysis, so it has the
# cross-references the Ghidra project, imported without analysis, lacks). One IDA process at a time, memory-capped.
# Usage: re/ida.sh xrefs <rva> ...          every reference to each address: the instruction's or the vtable slot's
#        re/ida.sh callers <rva> [depth]    the references, then the references to each referencing function (default 2)
#        re/ida.sh decomp <rva> ...         Hex-Rays pseudocode into data/re/ida/decomp/<function rva>.c
#        re/ida.sh data <rva> [qwords]      qwords from an address, each resolved to a function or a name (default 2)
#        re/ida.sh strings <text> ...       strings containing a text, with their references
# RVAs in hex without 0x. The database is never modified.
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
DB="$REPO/data/re/ida/msm2.i64"
[ -f "$DB" ] || { echo "re/ida.sh: $DB is missing (the analysis: docs/log/claude-phase1.md \"(25)\")" >&2; exit 1; }
cmd="$1"; shift
tmp="$(mktemp -d "$REPO/data/re/ida/q.XXXXXX")"
trap 'command rm -rf "$tmp"' EXIT
depth=2
if { [ "$cmd" = callers ] || [ "$cmd" = data ]; } && [ $# -ge 2 ]; then depth="$2"; set -- "$1"; fi
python3 - "$cmd" "$depth" "$REPO" "$@" > "$tmp/job.json" <<'PY'
import json, sys
print(json.dumps({"cmd": sys.argv[1], "depth": int(sys.argv[2]), "repo": sys.argv[3], "args": sys.argv[4:]}))
PY
exec 9>"$REPO/data/re/ida.lock"
flock 9
TERM=xterm CAPPED_GB="${CAPPED_GB:-12}" "$REPO/tools/capped.sh" idat -A -S"$REPO/re/ida/query.py $tmp/job.json $tmp/out.txt" \
    -L"$tmp/ida.log" "$DB" > /dev/null 2>&1 || { tail -5 "$tmp/ida.log" >&2; exit 1; }
cat "$tmp/out.txt"
