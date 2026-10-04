#!/usr/bin/env bash
# Regenerates engine/src/traffic/lifted/{dd2140,f7a350,f03890,d6a9d0,f02a30,94ec30,1b64bf0}.inc, translated by engine/tools/lift.py
# along the instructions tse_traffic_replay --trace saw execute (TRACES, default: ai_trace from traffic_3 and
# traffic_4 and every recording's t<n>_trace_<hook> in data/scratch/engine-traffic, and engine-vehicle's
# ProcessControl 0xdbbf90 trace with the player car's AI step) and
# the indirect call targets they saw (<trace>.icalls, through icall_sites.py):
#   0xdd2140 vehicle AI update(vehicle, dl full update, xmm2 dt), from the vehicle ProcessControl 0xdbbf90.
#   0xf7a350 deferred-work drain of the four AI queues (serial, worker counts 0), from the world control pass; its
#     second entry 0xf79a50 is the driving controls step of one queued 0x1cb task (on a job worker in the game).
#   0xf03890 vehicle population process, 0xd6a9d0 ped population process (population.spec).
#   0xed0680 vehicle factory(factory, model id, r8d, r9d, [rsp+0x28] matrix) -> the vehicle, which the vehicle
#     population calls: a second entry of 0xf03890's translation.
#   0x1b64bf0 ped AI update(ped, dl full update, xmm2 dt): intelligence update 0xd65400 and the task tree 0xcd46e0.
#   0xf02a30 the vehicle population job and 0x94ec30 a ped population job, exposed on the native register file.
#     Enqueue0x141f70 belongs to the bound native service; only recording fixtures run its worker inline.
# Globals and .rdata are read at their GTA addresses (the mapped image, tse::mapGtaImage; the replay maps the dump
# there; --rdata-global: the AI stores vtables in its objects, ped creation stores type-name strings such as 0x27fa11d).
# Allocation, references, jobs, locks and clock/rand imports are mandatory full-register native services.
# The {entry_rsp} placeholder preserves normal CALL's pushed slot versus a tail JMP's existing slot.
set -euo pipefail
cd "$(dirname "$0")/../../.."
S=data/scratch/world-population
T=data/scratch/engine-traffic # preserved source traces; generated output belongs to the current owner
mkdir -p "$S"
TRACES=(${TRACES:-$T/ai_trace $(ls $T/t*_trace_* | grep -v "\.icalls$")
  data/engine/vehicles/exec/exec_dbbf90.txt})
EXECUTED=()
for t in "${TRACES[@]}"; do EXECUTED+=(--executed "$t"); done
LOCKS=(--icall '5121374=CallTrafficService(c,G(0x5121374),{entry_rsp},true);'
  --icall '51215ac=CallTrafficService(c,G(0x51215ac),{entry_rsp},true);'
  --call '138250=CallTrafficService(c,G(0x138250),{entry_rsp});'
  --call '1382a0=CallTrafficService(c,G(0x1382a0),{entry_rsp});')
HOST=(--icall '512292c=CallTrafficService(c,G(0x512292c),{entry_rsp},true);'
  --icall '512162c=CallTrafficService(c,G(0x512162c),{entry_rsp},true);'
  --site '941604=CallTrafficService(c,G(0x141f70),g[4]-8);')
for routine in 701cb0 1392b0 139650 33e90 8ba40 33580 33f90 141f70; do
  HOST+=(--call "$routine=CallTrafficService(c,G(0x$routine),{entry_rsp});")
done
SITES=($(python3 engine/tools/traffic/icall_sites.py "${TRACES[@]/%/.icalls}"))
lift() {  # rva name signature [lift.py args]
  local rva=$1 name=$2 sig=$3
  [[ -z "${TRAFFIC_LIFT_ROOTS:-}" || " $TRAFFIC_LIFT_ROOTS " == *" $rva "* ]] || return 0
  local output=$S/lift.$rva.inc
  shift 3
  local complete=()
  local factory=()
  local vehicle_clip_coverage_fd
  if [[ "$rva" == f7a350 ]]; then
    # Native162b9d0/162ca90 timing, three clip slots and deferred release: vehicle_entry_oracle.
    exec {vehicle_clip_coverage_fd}< <(python3 - <<'PY'
import sys
sys.path.insert(0, 'gta-re')
import capstone
from gta5 import BASE, img
im = img()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
for routine in (0x162b9d0, 0x162ca90):
    begin, end = im.func_of(routine, root=False)
    for ins in md.disasm(im.bytes(begin, end - begin), BASE + begin):
        print(f'{ins.address - BASE:x}')
PY
)
    complete=(--executed "/dev/fd/$vehicle_clip_coverage_fd")
  fi
  if [[ "$rva" == dd2140 ]]; then
    # Native seated task state/startup and16e3610/16e36a0 animation helpers: canonical bodies, required calls.
    exec {vehicle_clip_coverage_fd}< <(python3 - <<'PY'
import sys
sys.path.insert(0, 'gta-re')
import capstone
from gta5 import BASE, img
im = img()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
for routine in (0x16d5790, 0x16d5b00, 0xcd45e0, 0x16d8e20, 0x16d9240, 0x16e3610, 0x16e36a0, 0x16e7d50, 0x16e3310, 0x16e40e0, 0x15d1e30, 0x15f0a0, 0x164e20, 0x16e64a0, 0x162d430, 0x162d380, 0xde87f0, 0xdf5670, 0xe8de40, 0xe89bb0, 0x16d3980, 0x135c1a0, 0xe7b0b0, 0x16d3750, 0xe2c940, 0xbaa430, 0x1b806f0, 0x6d80e0, 0x4f0c30, 0x5b7a60):
    # Native leaves without unwind records: exact RET-ended bytes read from the installed binary.
    sizes = {0x15f0a0:8, 0xe89bb0:43, 0x16d3980:101, 0x135c1a0:58, 0xe7b0b0:32, 0xe2c940:221, 0x1b806f0:23, 0x6d80e0:206, 0x5b7a60:50}
    begin, end = (routine,routine+sizes[routine]) if routine in sizes else im.func_of(routine, root=False)
    for ins in md.disasm(im.bytes(begin, end - begin), BASE + begin):
        print(f'{ins.address - BASE:x}')
PY
)
    complete=(--executed "/dev/fd/$vehicle_clip_coverage_fd")
    factory=(--export 16d5790 --export cd45e0 --export 16d8e20
             --export 16d9b20 --export 16db300 --export 16db600
             --entry '16d9240=initializeSeatedTask=rcx:ptr->eax' --export 16d9240
             --entry '16e3610=controlSeatedAnimation=rcx:ptr,rdx:u32->void' --export 16e3610
             --entry '16e36a0=synchronizeSeatedAnimation=rcx:ptr->void' --export 16e36a0
             --export 16e7d50
             --entry '16e3310=initializeSeatedGraph=rcx:ptr,rdx:ptr->eax' --export 16e3310
             --entry '16e40e0=seatedVehicleGate=rcx:ptr,rdx:u32->eax' --export 16e40e0
             --export 15d1e30 --export 15f0a0 --export 164e20 --export 16e64a0
             --export 162d430 --export 162d380
             --export e8de40 --export e89bb0 --export 16d3980 --export 16d3750 --export de87f0
             --export df5670 --root df5670 --export e2c940 --root e2c940 --export baa430 --export 1b806f0 --export 6d80e0 --export 4f0c30 --export 5b7a60
             --call '13662f0=CallTrafficService(c,G(0x13662f0),{entry_rsp});'
             --site 'e8de4f=wr<uint64_t>(g[4]-8,G(0xe8de54)); CallTrafficService(c,G(0x133ced0),g[4]-8);'
             --export 1b60c10 --export 1bb0
             --root 1fc2c70 --root de87f0)  # Retain the existing allocation tree after its callers acquire required services.
    local factory_sites=()
    mapfile -t factory_sites < <(python3 - <<'PY'
import sys
sys.path.insert(0, 'gta-re')
import capstone
from gta5 import BASE, img
im = img()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
md.detail = True
for routine in (0x16d5790, 0x16d5b00, 0xcd45e0, 0x16d8e20, 0x16d9240, 0x16e3610, 0x16e36a0, 0x16e7d50, 0x16e3310, 0x16e40e0, 0x15d1e30, 0x15f0a0, 0x164e20, 0x16e64a0, 0x162d430, 0x162d380, 0x16d3750):
    begin, end = (routine,routine+8) if routine==0x15f0a0 else im.func_of(routine, root=False)  #Two native instructions, no unwind record.
    for ins in md.disasm(im.bytes(begin, end - begin), BASE + begin):
        if ins.address - BASE == 0x16e3691:
            print('16e3691=CallTrafficService(c,G(0x162d430),g[4]);')
            continue  # Native tail JMP keeps the caller's existing return slot.
        if ins.mnemonic != 'call' or ins.address - BASE in (0x16d5a71, 0x16d5b1d, 0x16e3340, 0x16e651e, 0x16d37a6):
            continue  # Retain the existing helper,168cca0 query and12280 group-query bodies.
        if ins.address - BASE in (0x16e34cd, 0x16e35d1, 0x16e4147, 0x16e666a, 0x164e58, 0x164e7b, 0x164ea7, 0x164ec0):
            site = ins.address - BASE
            field = '' if site == 0x16e34cd else '+0x28' if site == 0x16e4147 else '+0x118'
            if site in (0x164e58,0x164e7b,0x164ec0):field='+0x8'
            elif site==0x164ea7:field='+0x38'
            elif site==0x16e666a:field='+0x480'
            print(f'{site:x}=wr<uint64_t>(g[4]-8,G(0x{ins.address+ins.size-BASE:x})); '
                  f'CallTrafficService(c,rd<uint64_t>(g[0]{field}),g[4]-8);')
            continue
        if ins.address - BASE == 0xcd4601:
            print('cd4601=wr<uint64_t>(g[4]-8,G(0xcd4604)); '
                  'CallTrafficService(c,rd<uint64_t>(g[0]+0x30),g[4]-8);')
            continue
        if ins.operands[0].type == capstone.x86.X86_OP_MEM and ins.operands[0].mem.base == capstone.x86.X86_REG_RIP:
            slot = ins.address + ins.size + ins.operands[0].mem.disp - BASE
            print(f'{ins.address-BASE:x}=wr<uint64_t>(g[4]-8,G(0x{ins.address+ins.size-BASE:x})); '
                  f'CallTrafficService(c,G(0x{slot:x}),g[4]-8,true);')
            continue
        if ins.operands[0].type != capstone.x86.X86_OP_IMM:
            raise RuntimeError('unexpected indirect factory call')
        target, after = ins.operands[0].imm - BASE, ins.address + ins.size - BASE
        print(f'{ins.address-BASE:x}=wr<uint64_t>(g[4]-8,G(0x{after:x})); '
              f'CallTrafficService(c,G(0x{target:x}),g[4]-8);')
PY
)
    for site in "${factory_sites[@]}"; do factory+=(--site "$site"); done
    # The completed native16e64a0 vf480 call replaces this trace's single observed target.
    local vehicle_sites=()
    local n
    for ((n=0;n<${#SITES[@]};n+=2)); do
      [[ "${SITES[n+1]}" == 16e666a=* ]] || vehicle_sites+=("${SITES[n]}" "${SITES[n+1]}")
    done
    local SITES=("${vehicle_sites[@]}")
  elif [[ "$rva" == f03890 || "$rva" == 1b64bf0 ]]; then
    factory=(--extern 16d5790 --extern 16d8e20)
  fi
  if [[ "$rva" == 1b64bf0 || "$rva" == f03890 ]]; then factory+=(--extern baa430 --extern 1b806f0 --extern 6d80e0 --extern 4f0c30 --extern 5b7a60); fi
  if [[ "$rva" == 1b64bf0 ]]; then factory+=(--extern 16e64a0 --extern de87f0 --extern e8de40 --extern e89bb0 --extern 16d3980 --extern 16d3750); fi
  if [[ "$rva" == f03890 ]]; then factory+=(--extern e89bb0); fi
  if [[ "$rva" == f03890 ]]; then
    # Originalff1b00 tables and c1ea30/70 gates; active type5 reuses canonical1109390.
    exec {vehicle_clip_coverage_fd}< <(python3 - <<'FF_NATIVE'
import sys
sys.path.insert(0, 'gta-re')
import capstone
from gta5 import BASE, img
im = img()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
for routine, size in ((0xff1b00,105),(0xc1ea30,52),(0xc1ea70,58),(0x975500,176)):
    for ins in md.disasm(im.bytes(routine, size), BASE + routine):
        print(f'{ins.address - BASE:x}')
FF_NATIVE
)
    complete=(--executed "/dev/fd/$vehicle_clip_coverage_fd")
    factory+=(--call '1109390=CallTrafficService(c,G(0x1109390),{entry_rsp});')
    factory+=(--site '97553a=wr<uint64_t>(g[4]-8,G(0x975540)); CallTrafficService(c,rd<uint64_t>(g[0]+0xb8),g[4]-8);'
              --site '975572=wr<uint64_t>(g[4]-8,G(0x975577)); CallTrafficService(c,G(0x1dc1b70),g[4]-8);'
              --site '9755a1=wr<uint64_t>(g[4]-8,G(0x9755a6)); CallTrafficService(c,G(0x1dd2c10),g[4]-8);')
  fi
  if [[ "$rva" == f7a350 || "$rva" == d6a9d0 || "$rva" == f03890 ]]; then
    # Complete base teardown is exported once by world_helpers; historical guarded copies retire here.
    factory+=(--extern 20e7a30)
  fi
  if [[ "$rva" == f7a350 || "$rva" == f03890 ]]; then
    # Complete native registry/handle lifetime helpers share the same canonical World translation.
    factory+=(--extern a84250 --extern a9c120)
  fi
  python3 engine/tools/lift.py "$rva" "$name" "$sig" --follow --open-sites --rdata-global --gs gTeb --rsp-arg \
    "${EXECUTED[@]}" "${complete[@]}" "${factory[@]}" "${LOCKS[@]}" "${HOST[@]}" "${SITES[@]}" "$@" > "$output"
  [[ -z "${vehicle_clip_coverage_fd:-}" ]] || exec {vehicle_clip_coverage_fd}<&-
  mv "$output" engine/src/traffic/lifted/$rva.inc
}
lift dd2140 liftedVehicleAI 'rcx:ptr,rdx:u64,xmm2:f32->void' --export dd2140
lift f7a350 liftedDeferredDrain '->void' --entry 'f79a50=liftedVehicleControls=rcx:ptr,rdx:ptr->void'
lift f03890 liftedVehiclePopulation '->void' --qsort 12e1cc0 --qsort d8dc30 --qsort d8dbd0 --qsort 1d41ac0 \
  --entry 'ed0680=liftedVehicleCreate=rcx:ptr,rdx:ptr,r8:u64,r9:u64->rax'
lift f02a30 liftedPopulationJob 'rcx:ptr->al' --export f02a30
lift 94ec30 liftedPedJob 'rcx:ptr->al' --export 94ec30
lift 1b64bf0 liftedPedAI 'rcx:ptr,rdx:u64,xmm2:f32->void'
lift d6a9d0 liftedPedPopulation '->void' --qsort 4d4c90 --qsort 10e0da0 --qsort 10e0de0 --qsort 10f82f0 --qsort 1d41ac0 --qsort 1d456e0
