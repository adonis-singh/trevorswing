#!/usr/bin/env bash
# Runs d3d12_provider_test inside gamescope --backend headless (1920x1080, 60 Hz, as tools run the shipped game) and passes
# when the test wrote its result file: gamescope's own exit status is not the child's.
# Usage: d3d12_provider_test.sh <d3d12_provider_test binary>
set -eu
export XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/$(id -u)}
result=$1.result
command rm -f "$result"
gamescope --backend headless -W 1920 -H 1080 -r 60 -- "$1" x11 "$result" || true
[ "$(cat "$result" 2>/dev/null)" = pass ] || { echo "d3d12_provider_test did not pass"; exit 1; }
command rm -f "$result"
