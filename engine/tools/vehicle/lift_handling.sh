#!/usr/bin/env bash
# Model stream-in setup 1337d50 and derived handling speed 134b400 (GTA5_Enhanced 1.0.1158.13).
set -euo pipefail
cd "$(dirname "$0")/../../.."
mkdir -p data/scratch/vehicle-runtime
handling_out=$(mktemp data/scratch/vehicle-runtime/handling.XXXXXX)
trap 'command rm -f "$handling_out"' EXIT
python3 engine/tools/lift.py 1337d50 setupModelHandling 'rcx:ptr->void' \
    --entry '134b400=handlingTopSpeed=rcx:ptr,rdx:ptr->void' --export 1337d50 --export 134b400 --follow --rsp-arg \
    --site 'e1eb28=g[0]=static_cast<uint32_t>(subHandlingType(g[1]));' \
    --icall '51226fc=x[0]=simd::set_ss(crtSqrtf(lane0(x[0])));' > "$handling_out"
mv "$handling_out" engine/src/vehicle/handling.inc
