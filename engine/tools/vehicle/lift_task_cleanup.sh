#!/usr/bin/env bash
# Enter-task165c0a0/165c1b0 teardown; reuse the existing traffic clip/task bases and boot reference registry.
set -euo pipefail
cd "$(dirname "$0")/../../.."
mkdir -p data/scratch/vehicle-runtime
vehicle_cleanup_out=$(mktemp data/scratch/vehicle-runtime/task-cleanup.XXXXXX)
trap 'command rm -f "$vehicle_cleanup_out"' EXIT
python3 engine/tools/lift.py 165c0a0 destroyEnterTask 'rcx:ptr->void' --export 165c0a0 --export 16f7b50 --follow --rsp-arg --vtables-global \
    --entry '16f7b50=destroyExitTask=rcx:ptr,rdx:u32->rax' \
    --call '33580=tse::traffic::CallTrafficService(c,G(0x33580),{entry_rsp});' \
    --call '139650=tse::traffic::CallTrafficService(c,G(0x139650),{entry_rsp});' \
    --call '162b9d0=callTaskRelease(c,G(0x162b9d0),{entry_rsp});' \
    --call 'cd3dc0=callTaskRelease(c,G(0xcd3dc0),{entry_rsp});' \
    --site '165c18f=wr<uint64_t>(g[4]-8,G(0x165c191)); tse::traffic::CallTrafficService(c,rd<uint64_t>(g[0]),g[4]-8);' \
    --site '165c238=wr<uint64_t>(g[4]-8,G(0x165c23b)); tse::traffic::CallTrafficService(c,rd<uint64_t>(g[0]+0x30),g[4]-8);' \
    --site '165c251=wr<uint64_t>(g[4]-8,G(0x165c254)); tse::traffic::CallTrafficService(c,rd<uint64_t>(g[0]+0x30),g[4]-8);' \
    --site '16f7bc7=wr<uint64_t>(g[4]-8,G(0x16f7bc9)); tse::traffic::CallTrafficService(c,rd<uint64_t>(g[0]),g[4]-8);' \
    > "$vehicle_cleanup_out"
mv "$vehicle_cleanup_out" engine/src/vehicle/task_cleanup.inc
