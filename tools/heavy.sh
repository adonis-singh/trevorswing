#!/usr/bin/env bash
# Run one memory-heavy command (difftest, oracle, replay over recordings) at a time on this machine.
# Usage: tools/heavy.sh <command> [args...]
# Waits for the machine-wide lock data/locks/heavy.lock, then until MemAvailable >= HEAVY_MIN_GB (default 16),
# then runs the command while holding the lock. earlyoom kills PipeWire first when memory + swap fall below 10%.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
MIN_GB="${HEAVY_MIN_GB:-16}"
mkdir -p "$ROOT/data/locks"
exec 9>"$ROOT/data/locks/heavy.lock"
if ! flock -n 9; then
    echo "heavy.sh: waiting for data/locks/heavy.lock (held by: $(cat "$ROOT/data/locks/heavy.owner" 2>/dev/null))" >&2
    flock 9
fi
while :; do
    avail=$(awk '/^MemAvailable:/ {print int($2 / 1048576)}' /proc/meminfo)
    [ "$avail" -ge "$MIN_GB" ] && break
    echo "heavy.sh: MemAvailable ${avail} GB < ${MIN_GB} GB, waiting" >&2
    sleep 10
done
echo "$$ $(date +%H:%M:%S) $*" > "$ROOT/data/locks/heavy.owner"
"$@"
