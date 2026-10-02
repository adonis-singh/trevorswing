// CWanted::Update 0x12c8eb0 (docs/re-gta/wanted.md), translated by engine/tools/ambient/lift_wanted.sh into
// lifted/12c8eb0.inc along the instructions tse_wanted_step_replay --trace saw execute (data/recordings/gta/wanted_*);
// any other path stops in liftUnreached. It works on GTA-layout memory: the CWanted, its ped and the globals at
// GTA's offsets.
#pragma once

#include <cstdint>

namespace tse::ambient {

// 0x12c8eb0(wanted, pos, vehicle, local) at entry rsp `rsp` (the return address slot) on a stack the caller owns.
// gs is core/lifted/teb.h: useTls first.
void cwantedUpdate(uint64_t rsp, uint64_t wanted, uint64_t pos, uint64_t vehicle, uint32_t local);

}  // namespace tse::ambient
