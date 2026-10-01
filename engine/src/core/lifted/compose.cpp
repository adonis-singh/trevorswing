// The motion-tree compose command handlers of GTA5_Enhanced, translated by engine/tools/lift.py (the .inc files;
// regenerate with the command on their second line).
#include <cmath>
#include <cstdint>
#include <cstring>

#include "tse/compose.h"

#include "runtime.h"

namespace tse::compose {

namespace {

#include "22d5b70.inc"
#include "22d56b0.inc"
#include "22d5800.inc"
#include "22d6a10.inc"

}  // namespace

void invalidate(const uint8_t* cmd) { f22d5b70::liftedFrameInvalidate(cmd); }
void copy(const uint8_t* cmd) { f22d56b0::liftedFrameCopy(cmd); }
void fromSkeleton(const uint8_t* cmd) { f22d5800::liftedFrameFromSkeleton(cmd); }
void fillInvalid(const uint8_t* cmd) { f22d6a10::liftedFrameFillInvalid(cmd); }

}  // namespace tse::compose
