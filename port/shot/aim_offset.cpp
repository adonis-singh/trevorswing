// ShotMotionWebShooter::vf60 0x1666be0 (msm2/shot_motion.h), from the disassembly (the function is in six chunks; Ghidra's decompile was not used).
#include <utility>

#include "msm2/shot_motion.h"

namespace msm2::shot {

namespace {
const Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};  // .data 0xa019980 (set at startup)
}

void UpdateAimOffset(AimOffsetMotion& m, AimOffsetEnv& env) {
  const uint64_t actor = env.LookupTarget();
  if (!actor) return;
  if (m.joint != 0) {
    const uint64_t obj = env.ActorObject(actor);
    if (obj && env.ObjectFlag5f(obj) == 0) {
      if (env.IsSkinned(obj)) {
        m.offset = env.JointSkinned(obj, m.joint);
        return;
      }
      if (env.IsRigid(obj)) {
        m.offset = env.JointRigid(obj, m.joint);
        return;
      }
    }
  }
  Vec3 pt = env.ActorPoint(actor, m.pointHash);
  if (m.flags & 2) {
    if (const uint64_t comp = env.PointComponent(actor)) {
      if (env.ComponentId(comp, 1) == m.pointHash) pt.y = float(sf(pt.y) + sf(m.pointYOffset));
    }
  }
  const Mat4* mat = env.ActorMatrix(actor);
  if (!mat) mat = &kIdentity;
  // the three rows packed at a 12-byte stride (0x1666d4c..0x1666d8c), then 0x3b4cd0
  Mat3 rot;
  rot.r[0] = {mat->r[0].x, mat->r[0].y, mat->r[0].z};
  rot.r[1] = {mat->r[1].x, mat->r[1].y, mat->r[1].z};
  rot.r[2] = {mat->r[2].x, mat->r[2].y, mat->r[2].z};
  const Mat3 inv = Inverse(rot);
  const sf x = sf(pt.x) - sf(mat->r[3].x);
  const sf y = sf(pt.y) - sf(mat->r[3].y);
  const sf z = sf(pt.z) - sf(mat->r[3].z);
  const float* e = &inv.r[0].x;
  m.offset.x = float((x * sf(e[0]) + y * sf(e[3])) + z * sf(e[6]));
  m.offset.y = float((x * sf(e[1]) + y * sf(e[4])) + z * sf(e[7]));
  m.offset.z = float((x * sf(e[2]) + y * sf(e[5])) + z * sf(e[8]));
}

}  // namespace msm2::shot
