#include "msm2/zip_stick_lock.h"

namespace msm2::zip {

void StickLockSet(StickLock& l, const Vec3& dir, float weight, float mag, float angle) {
  l.weight = 0.01f < mag ? weight : 0.0f;
  l.dir = dir;
  l.angle = angle;
}

bool StickLockRead(const StickLock& l, Vec3& dir) {
  if (0.0f >= l.weight) return false;
  dir = l.dir;
  return true;
}

bool StickLockUpdate(StickLock& l, float dt, float mag, float angle) {
  l.weight = l.weight - dt;
  if (0.0f >= l.weight || !(mag > 0.01f)) return false;
  return !(fabs_bits(WrapPi(angle - l.angle) * FloatFromBits(0x42652ee0)) > 10.0f);
}

}  // namespace msm2::zip
