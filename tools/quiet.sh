#!/usr/bin/env bash
# Run a command in its own process group that holds still while data/locks/quiet exists (a quiet window for a
# measured game take): it starts after the lock is gone, and the whole group is SIGSTOPped while the lock exists
# and SIGCONTed after. The quiet holder's own jobs run on: the lock's first line names its owner, and a command
# run with MSM2_OWNER set to that name is not held (the owner rule of harness/msm2.py). TERM/INT go to the group.
# Exits with the command's status (128 + signal if it died on one).
# Usage: tools/quiet.sh <command> [args...]
set -uo pipefail
QUIET="$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")/data/locks/quiet"
quiet() {
    [ -e "$QUIET" ] || return 1
    local owner=""
    [ -f "$QUIET" ] && read -r owner < "$QUIET"
    [ -z "${MSM2_OWNER:-}" ] || [ "$owner" != "$MSM2_OWNER" ]
}
while quiet; do sleep 5; done
setsid "$@" &
pid=$!
trap 'kill -TERM -- -$pid 2>/dev/null' TERM
trap 'kill -INT -- -$pid 2>/dev/null' INT
held=0
while :; do
    if quiet; then
        [ $held = 0 ] && kill -STOP -- -$pid 2>/dev/null && held=1
    elif [ $held = 1 ]; then
        kill -CONT -- -$pid 2>/dev/null
        held=0
    fi
    sleep 2 &
    tick=$!
    wait -n -p ended $pid $tick 2>/dev/null
    rc=$?
    [ "${ended:-}" = "$pid" ] && break
done
kill $tick 2>/dev/null
exit $rc
