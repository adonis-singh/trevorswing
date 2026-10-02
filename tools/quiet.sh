#!/usr/bin/env bash
# Run a command in its own process group that holds still while data/locks/quiet exists (a quiet window for a
# measured game take): it starts after the lock is gone, and the whole group is SIGSTOPped while the lock exists
# and SIGCONTed after. TERM/INT go to the group. Exits with the command's status (128 + signal if it died on one).
# Usage: tools/quiet.sh <command> [args...]
set -uo pipefail
QUIET="$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")/data/locks/quiet"
while [ -e "$QUIET" ]; do sleep 5; done
setsid "$@" &
pid=$!
trap 'kill -TERM -- -$pid 2>/dev/null' TERM
trap 'kill -INT -- -$pid 2>/dev/null' INT
held=0
while :; do
    if [ -e "$QUIET" ]; then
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
