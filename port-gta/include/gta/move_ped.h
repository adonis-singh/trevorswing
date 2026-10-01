// CMovePed: the ped's root network ped.mrf and the task networks it plays (docs/re-gta/locomotion.md, Move network).
#pragma once
#include <cstdint>

#include "gta/mv_network.h"

namespace gta {

// 0x11707d0: `net` becomes ped.mrf's motiontasks SubNetwork, crossfaded in over `duration`; flags bit 0 tag-syncs
// the crossfade.
void setMotionTaskNetwork(mv::Instance& ped, mv::Instance* net, float duration, uint32_t flags);

// 0x1172cc0: `net` (null clears the slot) plays in ped.mrf's task slot over the motion tasks, blended over
// `duration`; flags bit 0 merges it over the whole body (else blends it by weight 4ec37db1), bit 1 tag-syncs the
// blend. The slot's frame filter (21e7299e) only shapes the pose and is not sent.
void setTaskNetwork(mv::Instance& ped, mv::Instance* net, float duration, uint32_t flags);

}  // namespace gta
