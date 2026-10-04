#!/usr/bin/env bash
# Native typeaa vf+f0 and typead pre-frame paths in driving-task-clock-1003 and driving-task-tls-1003.
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=data/engine/vehicles/exec
vehicle_frames_out=$(mktemp data/scratch/vehicle-runtime/driving-frames.XXXXXX)
vehicle_ad_frame_out=$(mktemp data/scratch/vehicle-runtime/driving-ad-frame.XXXXXX)
trap 'command rm -f "$vehicle_frames_out" "$vehicle_ad_frame_out"' EXIT
args=(16df820 drivingAAFrame 'rcx:ptr->eax' --entry '16d43c0=drivingADPre=rcx:ptr->eax'
    --export 16df820 --export 16d43c0 --extern 1634bd0 --extern 133ced0 --extern e8de40 --extern e89bb0 --extern 1b806f0 --follow --open-sites --rsp-arg --gs gTeb --vtables-global
    # Native runtime services; controlled recording substitutes live only in tests/traffic_fixture.h.
    --call '33e90=tse::traffic::CallTrafficService(c,G(0x33e90),{entry_rsp});'
    --call '8ba40=tse::traffic::CallTrafficService(c,G(0x8ba40),{entry_rsp});'
    --call '33580=tse::traffic::CallTrafficService(c,G(0x33580),{entry_rsp});'
    --call '33f90=tse::traffic::CallTrafficService(c,G(0x33f90),{entry_rsp});'
    --call '701cb0=tse::traffic::CallTrafficService(c,G(0x701cb0),{entry_rsp});'
    --executed "$T/exec_16df820.txt" --executed "$T/exec_16d43c0.txt"
    --executed "$T/exec_16df820_tls.txt" --executed "$T/exec_16d43c0_tls.txt"
    --executed "$T/drv_ad_16d5bf0_exit-device-history-1003.txt"
    --executed "$T/drv_ad_16d43c0_vehicle-contact-inputs-1004.txt")
args+=($(python3 engine/tools/traffic/icall_sites.py "$T/exec_16df820.txt.icalls" "$T/exec_16d43c0.txt.icalls" "$T/exec_16df820_tls.txt.icalls" "$T/exec_16d43c0_tls.txt.icalls" "$T/drv_ad_16d5bf0_exit-device-history-1003.txt.icalls" "$T/drv_ad_16d43c0_vehicle-contact-inputs-1004.txt.icalls"))
python3 engine/tools/lift.py "${args[@]}" > "$vehicle_frames_out"
# This twelve-instruction wrapper is translated whole, including the other ped modes;
# its existing1634bd0 body stays canonical in entry_callbacks.inc, not copied here.
python3 engine/tools/lift.py 16d5bf0 drivingADFrame 'rcx:ptr->eax' --export 16d5bf0 \
    --extern 1634bd0 --follow --rsp-arg --gs gTeb --vtables-global > "$vehicle_ad_frame_out"
mv "$vehicle_frames_out" engine/src/vehicle/driving_frames.inc
mv "$vehicle_ad_frame_out" engine/src/vehicle/driving_ad_frame.inc
