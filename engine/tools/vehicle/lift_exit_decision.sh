#!/usr/bin/env bash
# Native164fa10 exit decision; entry-owned common queries and canonical control-history body reused.
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=data/engine/vehicles/exec
vehicle_decision_out=$(mktemp data/scratch/vehicle-runtime/exit-decision.XXXXXX)
trap 'command rm -f "$vehicle_decision_out"' EXIT
args=(164fa10 exitDecision 'rcx:ptr,rdx:ptr->eax' --export 164fa10 --export 6d74d0 --follow --open-sites --rsp-arg --gs gTeb --vtables-global
      --extern 1b806f0 --extern 4f0c30 --extern 6d6340 --extern 133ced0 --extern e89bb0
      --call '701cb0=tse::traffic::CallTrafficService(c,G(0x701cb0),{entry_rsp});'
      --executed "$T/drv_exit_decision_exit-history-1003.txt"
      --executed "$T/drv_exit_decision_exit-device-history-1003.txt"
      --executed "$T/drv_exit_decision_exit-device-history-1003_nested.txt"
      --executed "$T/drv_exit_decision_vehicle-contact-inputs-1004.txt")
args+=($(python3 engine/tools/traffic/icall_sites.py "$T/drv_exit_decision_exit-history-1003.txt.icalls" "$T/drv_exit_decision_exit-device-history-1003.txt.icalls" "$T/drv_exit_decision_exit-device-history-1003_nested.txt.icalls" "$T/drv_exit_decision_vehicle-contact-inputs-1004.txt.icalls"))
python3 engine/tools/lift.py "${args[@]}" > "$vehicle_decision_out"
mv "$vehicle_decision_out" engine/src/vehicle/exit_decision.inc
