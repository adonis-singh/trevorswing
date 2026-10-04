#!/usr/bin/env bash
# FragmentStore callback 0x4dac40 -> fragType 0x103c880 / 0x10069f0, GTA Enhanced 1.0.1158.13.
# Placement brackets, locks and stack probing use bounds/lift.sh's required native services; absent callbacks, CRT exceptions and the asset-error dialog 0x100480 fail.
# Bound placement callback [.data 0x2945eb8] = 0x1f119c0 in veh-drive-19/memory.bin.
set -euo pipefail
cd "$(dirname "$0")/../../.."
mkdir -p data/scratch/engine-vehicle
fragment_output=$(mktemp data/scratch/engine-vehicle/fragment.XXXXXX.inc)
trap 'command rm -f "$fragment_output"' EXIT
args=()
if [[ -f data/engine/vehicles/exec/exec_fragment.txt.icalls ]]; then
  args+=(--executed data/engine/vehicles/exec/exec_fragment.txt)
  args+=($(python3 engine/tools/traffic/icall_sites.py data/engine/vehicles/exec/exec_fragment.txt.icalls))
fi
python3 engine/tools/lift.py 4dac40 liftedPlaceFragment 'rcx:ptr,rdx:ptr,r8:u64,r9:u64->rax' \
  --follow --open-sites --gs gTeb --rsp-arg --vtables-global \
  --call '241aa30=tse::traffic::CallTrafficService(c,G(0x241aa30),{entry_rsp});' --call '241a7bc=liftUnreached(0x241a7bc);' \
  --icall '28de4e8=tse::traffic::CallTrafficService(c,rd<uint64_t>(G(0x28de4e8)),{entry_rsp});' \
  --icall '28de4f0=tse::traffic::CallTrafficService(c,rd<uint64_t>(G(0x28de4f0)),{entry_rsp});' \
  --icall '481fb40=liftUnreached(0x1cbb1a2);' --icall '4454748=liftUnreached(0x100745e);' \
  --site '1edc499=@1f119c0' --site '1edc689=@1f119c0' \
  --icall '51215ac=tse::traffic::CallTrafficService(c,G(0x51215ac),{entry_rsp},true);' \
  --icall '5121374=tse::traffic::CallTrafficService(c,G(0x5121374),{entry_rsp},true);' \
  --icall '5121c3c=liftUnreached(0x2479850);' \
  --call '100480=liftUnreached(0x100480);' \
  "${args[@]}" --site '1e88742=g[0]=fragmentBuffers->gpuAddress(g[1]);' \
  "$@" > "$fragment_output"
[[ ! -s "$fragment_output" ]] || mv "$fragment_output" engine/src/vehicle/4dac40.inc
