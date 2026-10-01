#!/usr/bin/env bash
# Run one memory-heavy command (difftest, oracle, replay over recordings) at a time on this machine.
# Usage: tools/heavy.sh <command> [args...]
# Waits for the machine-wide lock data/locks/heavy.lock, then until swarm.slice has HEAVY_MIN_GB (default 12)
# of headroom (memory.high minus the slice's anonymous memory; page cache is reclaimable), then runs the command
# while holding the lock. The slice is capped (MemoryHigh 32G, MemoryMax 36G); the kernel OOM-kills inside it.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
MIN_GB="${HEAVY_MIN_GB:-12}"
SLICE=/sys/fs/cgroup/user.slice/user-$(id -u).slice/user@$(id -u).service/swarm.slice
mkdir -p "$ROOT/data/locks"
exec 9>"$ROOT/data/locks/heavy.lock"
if ! flock -n 9; then
    echo "heavy.sh: waiting for data/locks/heavy.lock (held by: $(cat "$ROOT/data/locks/heavy.owner" 2>/dev/null))" >&2
    flock 9
fi
while :; do
    high=$(cat "$SLICE/memory.high")
    anon=$(awk '$1 == "anon" {print $2}' "$SLICE/memory.stat")
    room=$(( (high - anon) / 1073741824 ))
    [ "$room" -ge "$MIN_GB" ] && break
    echo "heavy.sh: swarm.slice headroom ${room} GB < ${MIN_GB} GB, waiting" >&2
    sleep 10
done
echo "$$ $(date +%H:%M:%S) $*" > "$ROOT/data/locks/heavy.owner"
"$@"
