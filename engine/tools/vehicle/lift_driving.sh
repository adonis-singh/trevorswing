#!/usr/bin/env bash
# Native task vtables26b05e0/26b0210, vf+b0; no executed-path filter on these post callbacks.
set -euo pipefail
cd "$(dirname "$0")/../../.."
vehicle_driving_out=$(mktemp data/scratch/vehicle-runtime/driving.XXXXXX)
trap 'command rm -f "$vehicle_driving_out"' EXIT
python3 engine/tools/lift.py 16df240 drivingAAPost 'rcx:ptr->eax' \
    --entry '16d5ba0=drivingADPost=rcx:ptr->eax' --export 16df240 --export 16d5ba0 --export 133ced0 --follow --open-sites --rsp-arg > "$vehicle_driving_out"
mv "$vehicle_driving_out" engine/src/vehicle/driving.inc
