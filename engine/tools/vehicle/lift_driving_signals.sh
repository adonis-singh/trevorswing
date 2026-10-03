#!/usr/bin/env bash
# typeaa/ad vf+118 paths in repaired DRIVING1, original task callbacks without MoVE answer stubs.
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=data/engine/vehicles/exec
vehicle_signals_out=$(mktemp data/scratch/vehicle-runtime/driving-signals.XXXXXX)
trap 'command rm -f "$vehicle_signals_out"' EXIT
args=(16e0140 drivingAASignals 'rcx:ptr->al' --entry '16d5c20=drivingADSignals=rcx:ptr->al'
    --export 16156b0 --export 16157e0
    --export 16e0140 --export 16d5c20 --follow --open-sites --rsp-arg --gs gTeb --vtables-global
    --call '701cb0=tse::traffic::CallTrafficService(c,G(0x701cb0),{entry_rsp});'
    --executed "$T/exec_16e0140.txt" --executed "$T/exec_16d5c20.txt" --executed "$T/exec_16e0140_exit-history-1003.txt")
args+=($(python3 engine/tools/traffic/icall_sites.py "$T/exec_16e0140.txt.icalls" "$T/exec_16d5c20.txt.icalls" "$T/exec_16e0140_exit-history-1003.txt.icalls"))
python3 engine/tools/lift.py "${args[@]}" > "$vehicle_signals_out"
mv "$vehicle_signals_out" engine/src/vehicle/driving_signals.inc
