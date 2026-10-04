#!/usr/bin/env bash
# Native player entry/exit callbacks; retained observed traces, shared query bodies and required services.
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=data/engine/vehicles/exec
vehicle_callbacks_out=$(mktemp data/scratch/vehicle-runtime/entry-callbacks.XXXXXX)
trap 'command rm -f "$vehicle_callbacks_out"' EXIT
args=(165d590 enterPre 'rcx:ptr->eax'
      --entry '166e2f0=enterPost=rcx:ptr->eax'
      --entry '1670b10=enterFrame=rcx:ptr->eax'
      --entry '1670bd0=enterSignals=rcx:ptr->eax'
      --entry '168e950=exitPre=rcx:ptr->eax'
      --entry '16952f0=exitPost=rcx:ptr->eax'
      --entry '1695d20=exitSignals=rcx:ptr->eax'
      --extern 1b806f0 --extern 4f0c30 --extern 5b7a60 --export 1634bd0
      --export 165d590 --export 166e2f0 --export 1670b10 --export 1670bd0
      --export 168e950 --export 16952f0 --export 1695d20 --follow --open-sites --rsp-arg --gs gTeb --vtables-global --extern 16156b0 --extern 16157e0 --extern 6d6340 --extern 6d74d0)
for routine in 1392b0 139650 33580 33f90 33e90 8ba40 701cb0 138150 1381b0; do
    args+=(--call "$routine=tse::traffic::CallTrafficService(c,G(0x$routine),{entry_rsp});")
done
for slot in 512292c 5121374 51215ac; do
    args+=(--icall "$slot=tse::traffic::CallTrafficService(c,G(0x$slot),{entry_rsp},true);")
done
traces=()
for name in drv_enter_pre drv_enter_post drv_enter_frame drv_enter_signals; do
    args+=(--executed "$T/${name}_exit-history-1003.txt")
    traces+=("$T/${name}_exit-history-1003.txt.icalls")
done
for name in drv_enter_pre drv_enter_post drv_enter_frame drv_enter_signals drv_exit_pre drv_exit_post drv_exit_signals; do
    args+=(--executed "$T/${name}_exit-device-history-1003.txt")
    traces+=("$T/${name}_exit-device-history-1003.txt.icalls")
done
args+=(--executed "$T/drv_exit_decision_exit-history-1003.txt"
       --executed "$T/drv_exit_decision_exit-device-history-1003.txt"
       --executed "$T/drv_exit_decision_exit-device-history-1003_nested.txt")
traces+=("$T/drv_exit_decision_exit-device-history-1003_nested.txt.icalls")
args+=(--executed "$T/drv_enter_frame_vehicle-player-inputs-1004.txt")
traces+=("$T/drv_enter_frame_vehicle-player-inputs-1004.txt.icalls")
args+=($(python3 engine/tools/traffic/icall_sites.py "${traces[@]}"))
python3 engine/tools/lift.py "${args[@]}" > "$vehicle_callbacks_out"
mv "$vehicle_callbacks_out" engine/src/vehicle/entry_callbacks.inc
