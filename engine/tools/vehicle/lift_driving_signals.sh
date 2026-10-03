#!/usr/bin/env bash
# typeaa/ad vf+118 paths in repaired DRIVING1, original task callbacks without MoVE answer stubs.
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=data/engine/vehicles/exec
vehicle_signals_out=$(mktemp data/scratch/engine-vehicle/driving-signals.XXXXXX)
trap 'command rm -f "$vehicle_signals_out"' EXIT
args=(16e0140 drivingAASignals 'rcx:ptr->al' --entry '16d5c20=drivingADSignals=rcx:ptr->al'
    --follow --open-sites --rsp-arg --gs gTeb --vtables-global
    # Same external-module query as lift_physics.sh/gta_dump.h: standalone/replay has no external control module.
    --call '701cb0=g[0]=0;'
    --executed "$T/exec_16e0140.txt" --executed "$T/exec_16d5c20.txt")
args+=($(python3 engine/tools/traffic/icall_sites.py "$T/exec_16e0140.txt.icalls" "$T/exec_16d5c20.txt.icalls"))
python3 engine/tools/lift.py "${args[@]}" > "$vehicle_signals_out"
mv "$vehicle_signals_out" engine/src/vehicle/driving_signals.inc
