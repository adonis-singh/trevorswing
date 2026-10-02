// The motion-tree compose command handlers of GTA5_Enhanced, translated by engine/tools/lift.py (the .inc files;
// regenerate with the command on their second line).
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "tse/anim.h"
#include "tse/compose.h"
#include "tse/simd.h"

#include "crt.h"

namespace tse::compose {

namespace lifted {

// Frames carry invalid lanes (0xffffffff) that meet invalid-operation NaNs (0xffc00000); only the portable path keeps
// x86's NaN operand order, the intrinsics let the compiler swap and fold the operations.
namespace simd {
using namespace tse::simd::portable;
using tse::simd::Flags;
}  // namespace simd
#include "runtime.h"

#include "22d5b70.inc"
#include "22d56b0.inc"
#include "22d5800.inc"
#include "22d6a10.inc"
#include "22d4780.inc"
#include "22d34a0.inc"
#include "22d5000.inc"
#include "22d4580.inc"
#include "22d6c00.inc"
#include "22d5b90.inc"

}  // namespace lifted

void invalidate(const uint8_t* cmd) { lifted::f22d5b70::liftedFrameInvalidate(cmd); }
void copy(const uint8_t* cmd) { lifted::f22d56b0::liftedFrameCopy(cmd); }
void fromSkeleton(const uint8_t* cmd) { lifted::f22d5800::liftedFrameFromSkeleton(cmd); }
void fillInvalid(const uint8_t* cmd) { lifted::f22d6a10::liftedFrameFillInvalid(cmd); }
void blend(const uint8_t* cmd) { lifted::f22d4780::liftedFrameBlend(cmd); }
void add(const uint8_t* cmd) { lifted::f22d34a0::liftedFrameAdd(cmd); }
void addFill(const uint8_t* cmd) { lifted::f22d5000::liftedFrameAddFill(cmd); }
void sample(const uint8_t* cmd) { lifted::f22d4580::liftedFrameSample(cmd); }
void toSkeleton(const uint8_t* cmd) { lifted::f22d6c00::liftedFrameToSkeleton(cmd); }
void fromMatrices(const uint8_t* cmd) { lifted::f22d5b90::liftedFrameFromMatrices(cmd); }

}  // namespace tse::compose
