#!/usr/bin/env bash
# Runs a test binary inside gamescope --backend headless (1920x1080, 60 Hz, as tools run the shipped game) as
# `<binary> x11 <result file>` and passes when the binary wrote "pass" there: gamescope's own exit status is not the child's.
# NVIDIA cannot present to a VK_EXT_headless_surface, so DXGI swapchain tests need this compositor when headless.
# Usage: gamescope_test.sh <binary>
set -eu
export XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/$(id -u)}
result=$1.result
command rm -f "$result"
gamescope --backend headless -W 1920 -H 1080 -r 60 -- "$1" x11 "$result" || true
[ "$(cat "$result" 2>/dev/null)" = pass ] || { echo "$1 did not pass"; exit 1; }
command rm -f "$result"
