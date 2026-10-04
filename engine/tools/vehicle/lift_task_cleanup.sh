#!/usr/bin/env bash
# Vehicle task teardown; reuse existing traffic clip/task bases and boot reference/physics services.
set -euo pipefail
cd "$(dirname "$0")/../../.."
mkdir -p data/scratch/vehicle-runtime
vehicle_cleanup_out=$(mktemp data/scratch/vehicle-runtime/task-cleanup.XXXXXX)
trap 'command rm -f "$vehicle_cleanup_out"' EXIT
python3 engine/tools/lift.py 165c0a0 destroyEnterTask 'rcx:ptr->void' --export 165c0a0 --export 16f7b50 --export 16d6ea0 --export 16d4200 --follow --rsp-arg --vtables-global \
    --entry '16f7b50=destroyExitTask=rcx:ptr,rdx:u32->rax' \
    --entry '16d6ea0=destroyDrivingAATask=rcx:ptr->void' \
    --entry '16d4200=destroyDrivingADTask=rcx:ptr->void' \
    --call '33580=tse::traffic::CallTrafficService(c,G(0x33580),{entry_rsp});' \
    --call '139650=tse::traffic::CallTrafficService(c,G(0x139650),{entry_rsp});' \
    --call '162b9d0=callTaskRelease(c,G(0x162b9d0),{entry_rsp});' \
    --call 'cd3dc0=callTaskRelease(c,G(0xcd3dc0),{entry_rsp});' \
    --call '1642ab0=callTaskRelease(c,G(0x1642ab0),{entry_rsp});' \
    --call '15d5590=callTaskRelease(c,G(0x15d5590),{entry_rsp});' \
    --call '18d0=tse::traffic::CallTrafficService(c,G(0x18d0),{entry_rsp});' \
    --call '1024490=tse::traffic::CallTrafficService(c,G(0x1024490),{entry_rsp});' \
    --call '1053e30=tse::traffic::CallTrafficService(c,G(0x1053e30),{entry_rsp});' \
    --call 'e8710=tse::traffic::CallTrafficService(c,G(0xe8710),{entry_rsp});' \
    --site '165c18f=wr<uint64_t>(g[4]-8,G(0x165c191)); tse::traffic::CallTrafficService(c,rd<uint64_t>(g[0]),g[4]-8);' \
    --site '165c238=wr<uint64_t>(g[4]-8,G(0x165c23b)); tse::traffic::CallTrafficService(c,rd<uint64_t>(g[0]+0x30),g[4]-8);' \
    --site '165c251=wr<uint64_t>(g[4]-8,G(0x165c254)); tse::traffic::CallTrafficService(c,rd<uint64_t>(g[0]+0x30),g[4]-8);' \
    --site '16f7bc7=wr<uint64_t>(g[4]-8,G(0x16f7bc9)); tse::traffic::CallTrafficService(c,rd<uint64_t>(g[0]),g[4]-8);' \
    --site '16d42a9=wr<uint64_t>(g[4]-8,G(0x16d42ab)); tse::traffic::CallTrafficService(c,rd<uint64_t>(g[0]),g[4]-8);' \
    > "$vehicle_cleanup_out"
mv "$vehicle_cleanup_out" engine/src/vehicle/task_cleanup.inc
