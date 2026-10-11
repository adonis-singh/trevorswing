#!/usr/bin/env bash
# Run one command under a hard memory cap in its own scope of swarm.slice, outside the cgroup of the Claude app (or
# whatever started it). Every test, oracle, replay or mutant run an agent starts goes through this: a runaway
# allocation then kills only that command (exit 137). Without it the command lives in the app's scope, fills RAM and
# swap, and systemd-oomd kills the whole app with every agent in it (2026-10-11, twice: a replay under development
# allocated 3 GB a second; docs/log/claude-phase1.md "(19)").
# Usage: tools/capped.sh <command> [args...]      cap: CAPPED_GB (default 8), no swap.
# A job that needs more, or that runs for minutes on big recordings, belongs in tools/heavy.sh (queued, 20 GB).
set -euo pipefail
[ $# -gt 0 ] || { echo "usage: tools/capped.sh <command> [args...]" >&2; exit 2; }
exec systemd-run --user --scope --quiet --collect --slice=swarm.slice \
    -p MemoryMax="${CAPPED_GB:-8}G" -p MemorySwapMax=0 -- "$@"
