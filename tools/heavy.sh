#!/usr/bin/env bash
# Run one memory-heavy command (difftest, oracle, replay over recordings) with at most HEAVY_SLOTS (default 4)
# of them running on this machine at once.
# Usage: tools/heavy.sh <command> [args...]
# Waits for a free slot data/locks/heavy.<n>.lock, then until swarm.slice has HEAVY_MIN_GB (default 12) of
# headroom (memory.high minus the slice's anonymous memory; page cache is reclaimable), then runs the command
# while holding the slot. The slice is capped (MemoryHigh 40G); the kernel OOM-kills inside it.
# Builds do not belong here: ccache and ninja already bound them.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
MIN_GB="${HEAVY_MIN_GB:-12}"
SLOTS="${HEAVY_SLOTS:-4}"
SLICE=/sys/fs/cgroup/user.slice/user-$(id -u).slice/user@$(id -u).service/swarm.slice
mkdir -p "$ROOT/data/locks"
waited=0
while :; do
    for ((i = 0; i < SLOTS; i++)); do
        exec 9>"$ROOT/data/locks/heavy.$i.lock"
        flock -n 9 && break 2
        exec 9>&-
    done
    [ "$waited" -eq 0 ] && echo "heavy.sh: all $SLOTS slots busy: $(cat "$ROOT"/data/locks/heavy.*.owner 2>/dev/null | cut -c1-120 | tr '\n' ';')" >&2
    waited=1
    sleep 5
done
while :; do
    high=$(cat "$SLICE/memory.high")
    anon=$(awk '$1 == "anon" {print $2}' "$SLICE/memory.stat")
    room=$(( (high - anon) / 1073741824 ))
    [ "$room" -ge "$MIN_GB" ] && break
    echo "heavy.sh: swarm.slice headroom ${room} GB < ${MIN_GB} GB, waiting" >&2
    sleep 10
done
echo "$$ $(date +%H:%M:%S) $*" > "$ROOT/data/locks/heavy.$i.owner"
trap 'rm -f "$ROOT/data/locks/heavy.$i.owner"' EXIT
"$@"
