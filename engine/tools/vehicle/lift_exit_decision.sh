#!/usr/bin/env bash
# Native164fa10 in-vehicle exit decision on exit-history-1003; shared control/held query bodies are entry-owned.
set -euo pipefail
cd "$(dirname "$0")/../../.."
T=data/scratch/vehicle-runtime/entry/exit-decision
vehicle_decision_out=$(mktemp data/scratch/vehicle-runtime/exit-decision.XXXXXX)
trap 'command rm -f "$vehicle_decision_out"' EXIT
args=(164fa10 exitDecision 'rcx:ptr,rdx:ptr->eax' --export 164fa10 --follow --open-sites --rsp-arg --gs gTeb --vtables-global
      --extern 1b806f0 --extern 4f0c30 --extern 6d6340
      --call '701cb0=tse::traffic::CallTrafficService(c,G(0x701cb0),{entry_rsp});'
      --executed "$T/native.trace")
args+=($(python3 engine/tools/traffic/icall_sites.py "$T/native.trace.icalls"))
python3 engine/tools/lift.py "${args[@]}" > "$vehicle_decision_out"
mv "$vehicle_decision_out" engine/src/vehicle/exit_decision.inc
