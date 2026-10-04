#!/usr/bin/env bash
# Actual d8c8c0 guard entry; controlled source audits retain cold/warm stack/time paths.
set -euo pipefail
cd "$(dirname "$0")/../../.."
python3 engine/tools/lift.py d8c8c0 liftedCycleGuard '->void' \
  --follow --open-sites --return-rewrites --guard-stack --text-pool \
  --rdata-global --rsp-arg --export d8c8c0 --extern 5906b63 \
  --dispatch-fallback 'cycleContinuation(c,target)' \
  --executed engine/tools/boot/protection.executed \
  --root 13fd6a --root 734679 --root cd02c9 --root d6efe9 --root d751f9 \
  --root 11d513a --root 12e51ba --root 1774c2a --root 1c5fa49 \
  --root 1ce6229 --root 1da9039 > engine/src/boot/protection.inc
