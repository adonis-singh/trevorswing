// Slerp 0x3129a20, SlerpDir 0x3129880, BasisFromDirection 0x311d2f0. Port in progress.
#include "msm2/math.h"

namespace msm2 {

Vec3 Slerp(const Vec3&, const Vec3&, float) { __builtin_trap(); }
Vec3 SlerpDir(const Vec3&, const Vec3&, float) { __builtin_trap(); }
Mat3 BasisFromDir(const Vec3&, const Vec3&) { __builtin_trap(); }

}  // namespace msm2
