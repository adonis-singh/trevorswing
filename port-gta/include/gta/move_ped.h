// CMovePed: the ped's root network ped.mrf and the task networks it plays (docs/re-gta/locomotion.md, Move network).
#pragma once
#include <cstdint>

#include "gta/mv_network.h"

namespace gta {

// 0x11707d0: `net` becomes ped.mrf's motiontasks SubNetwork, crossfaded in over `duration`; flags bit 0 tag-syncs
// the crossfade.
void setMotionTaskNetwork(mv::Instance& ped, mv::Instance* net, float duration, uint32_t flags);

// 0x1171d60: `net` (null clears the slot) plays in ped.mrf's task slot b9fcbe75 over the motion tasks, blended over
// `duration`; flags bit 0 picks the merged state (else the blended one), bit 1 tag-syncs the blend, bits 2-4 set
// flags 75e32e59 / 7c41cb1d / 69eff817. The filter (0c0a4a24) only shapes the pose and is not sent.
void setTaskNetwork(mv::Instance& ped, mv::Instance* net, float duration, uint32_t flags);

// 0x1172cc0: the same for the secondary slot c9b4499c over the task slot, blended by weight 4ec37db1; its filter
// (21e7299e) is not sent either.
void setSecondaryTaskNetwork(mv::Instance& ped, mv::Instance* net, float duration, uint32_t flags);

}  // namespace gta
