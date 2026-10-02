#!/usr/bin/env bash
# Run one memory-heavy command (difftest, oracle, replay over recordings) with at most HEAVY_SLOTS (default 4)
# of them running on this machine at once.
# Usage: tools/heavy.sh <command> [args...]
# Waiters queue first come, first served in data/locks/heavy.queue (one PID per line, dead PIDs pruned); the
# oldest waits for a free slot data/locks/heavy.<n>.lock, then until swarm.slice has HEAVY_MIN_GB (default 12) of
# headroom (memory.high minus the slice's anonymous memory; page cache is reclaimable), then leaves the queue and
# runs the command while holding the slot, in its own systemd scope capped at HEAVY_MAX_GB (default 20, no swap): a
# job past it is killed alone (exit 137) instead of starving the machine. The slice is capped too (MemoryHigh 40G).
# A job that needs more than 20 GB says so on the board and sets HEAVY_MAX_GB.
# While data/locks/quiet exists (a quiet window for a measured game take) no waiter takes a slot, and running jobs
# hold still (tools/quiet.sh stops the job's process group until the lock is gone).
# Builds do not belong here: ccache and ninja already bound them.
set -euo pipefail
MAIN="$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")"
# A worktree copy may be stale: the main checkout's copy is the one that runs.
[ "$0" -ef "$MAIN/tools/heavy.sh" ] || exec "$MAIN/tools/heavy.sh" "$@"
ROOT="$MAIN"
MIN_GB="${HEAVY_MIN_GB:-12}"
SLOTS="${HEAVY_SLOTS:-4}"
MAX_GB="${HEAVY_MAX_GB:-20}"
SLICE=/sys/fs/cgroup/user.slice/user-$(id -u).slice/user@$(id -u).service/swarm.slice
Q="$ROOT/data/locks/heavy.queue"
mkdir -p "$ROOT/data/locks"
touch "$Q"
exec 7>"$Q.lock"
first() {
    flock 7
    local p live=()
    while read -r p; do kill -0 "$p" 2>/dev/null && live+=("$p"); done < "$Q"
    printf '%s\n' "${live[@]}" > "$Q"
    flock -u 7
    echo "${live[0]:-}"
}
leave() {
    flock 7
    sed -i "/^$$\$/d" "$Q"
    flock -u 7
}
flock 7
echo $$ >> "$Q"
flock -u 7
trap leave EXIT
waited=0
while :; do
    if [ ! -e "$ROOT/data/locks/quiet" ] && [ "$(first)" = "$$" ]; then
        for ((i = 0; i < SLOTS; i++)); do
            exec 9>"$ROOT/data/locks/heavy.$i.lock"
            flock -n 9 && break 2
            exec 9>&-
        done
    fi
    [ "$waited" -eq 0 ] && [ -e "$ROOT/data/locks/quiet" ] && echo "heavy.sh: data/locks/quiet exists, waiting" >&2
    [ "$waited" -eq 0 ] && echo "heavy.sh: queued behind $(($(grep -c . "$Q") - 1)); slots: $(cat "$ROOT"/data/locks/heavy.*.owner 2>/dev/null | cut -c1-120 | tr '\n' ';')" >&2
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
leave
exec 7>&-
echo "$$ $(date +%H:%M:%S) $*" > "$ROOT/data/locks/heavy.$i.owner"
trap 'rm -f "$ROOT/data/locks/heavy.$i.owner"' EXIT
status=0
systemd-run --user --scope --quiet --slice=swarm.slice -p MemoryMax="${MAX_GB}G" -p MemorySwapMax=0 \
    "$ROOT/tools/quiet.sh" "$@" || status=$?
[ "$status" -eq 137 ] && echo "heavy.sh: killed (exit 137), most likely past HEAVY_MAX_GB=${MAX_GB}: $*" >&2
exit "$status"
