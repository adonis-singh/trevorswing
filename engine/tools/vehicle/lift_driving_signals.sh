#!/usr/bin/env bash
# typeaa/ad vf+118 paths in repaired DRIVING1, original task callbacks without MoVE answer stubs.
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=data/engine/vehicles/exec
vehicle_signals_out=$(mktemp data/scratch/vehicle-runtime/driving-signals.XXXXXX)
trap 'command rm -f "$vehicle_signals_out"' EXIT
args=(16e0140 drivingAASignals 'rcx:ptr->al' --entry '16d5c20=drivingADSignals=rcx:ptr->al'
    --export 16156b0 --export 16157e0
    --export 16e0140 --export 16d5c20 --extern e8de40 --extern 1b806f0 --follow --open-sites --rsp-arg --gs gTeb --vtables-global
    --call '701cb0=tse::traffic::CallTrafficService(c,G(0x701cb0),{entry_rsp});'
    --executed "$T/exec_16e0140.txt" --executed "$T/exec_16d5c20.txt" --executed "$T/exec_16e0140_exit-history-1003.txt")
traces=("$T/exec_16e0140.txt.icalls" "$T/exec_16d5c20.txt.icalls" "$T/exec_16e0140_exit-history-1003.txt.icalls")
for branch in drv_aa_vf118 drv_aa_vf118-following drv_aa_vf118-growth drv_aa_vf118-var-62 drv_aa_vf118-tail-778; do
    args+=(--executed "$T/${branch}_vehicle-player-inputs-1004.txt")
    traces+=("$T/${branch}_vehicle-player-inputs-1004.txt.icalls")
done
args+=($(python3 engine/tools/traffic/icall_sites.py "${traces[@]}"))
python3 engine/tools/lift.py "${args[@]}" > "$vehicle_signals_out"
mv "$vehicle_signals_out" engine/src/vehicle/driving_signals.inc
