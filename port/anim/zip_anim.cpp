// Web-zip animation driver 0x139caf0. docs/re/anim.md section 3.
#include <cstring>

#include "../math/sse.h"
#include "msm2/anim_zip.h"

namespace msm2::anim {
namespace {

using namespace detail;

template <class T>
T at(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

}  // namespace

ZipAnimProc ZipAnimProcAt(const uint8_t* proc) {
  ZipAnimProc p;
  p.f2e8 = at<uint32_t>(proc, 0x2e8);
  p.speed = at<float>(proc, 0x424);
  p.intercept = at<float>(proc, 0x434);
  p.phase = at<uint32_t>(proc, 0x480);
  p.phase48c = at<uint32_t>(proc, 0x48c);
  p.phase494 = at<uint32_t>(proc, 0x494);
  p.phase4a0 = at<uint32_t>(proc, 0x4a0);
  p.phase4b8 = at<uint32_t>(proc, 0x4b8);
  p.mirrorYaw = at<uint8_t>(proc, 0x508);
  p.faceTargetForward = at<uint8_t>(proc, 0x510);
  return p;
}

void ZipAnimVars(const ZipAnimProc& p, const Mat4& target, const Mat4& actor, uint32_t phase, AnimGraph& g) {
  const Vec4 &a0 = actor.r[0], &a1 = actor.r[1], &a2 = actor.r[2], &a3 = actor.r[3], &t3 = target.r[3];
  sf chestY = sf(a3.y) + 1.25f;
  sf dx = sf(t3.x) - a3.x, dy = sf(t3.y) - chestY, dz = sf(t3.z) - a3.z;
  sf lx = (dy * a0.y + dx * a0.x) + dz * a0.z;
  sf ly = (dy * a1.y + dx * a1.x) + dz * a1.z;
  sf lz = (dy * a2.y + dx * a2.x) + dz * a2.z;

  sf yaw = Sat(sf(Atan2(lx.v, lz.v)) * F(0x3e22f983) - -0.5f);
  sf m = fmax_sse(fabs_bits(lz), fabs_bits(lx));
  sf inv = sf(1.0f) / m;
  sf sx = lx * inv, sz = lz * inv;
  sf h = sf(0.0f) < m ? sqrt_ss(sz * sz + sx * sx) * m : sf(0.0f);
  sf pitch = Sat(sf(Atan2(ly.v, h.v)) * F(0xbea2f983) - -0.5f);
  sf y = p.mirrorYaw == 0 ? yaw : sf(1.0f) - yaw;

  if (p.faceTargetForward) {
    if (!(y >= sf(0.25f))) {
      sf s = Sat(y * 4.0f);
      y = ((sf(1.0f) - s) + 1.0f) * 0.25f;
      pitch = s * pitch;
    } else if (y > sf(0.75f)) {
      sf r = Ramp(y.v, 0.75f, 1.0f);
      y = sf(0.75f) - r * 0.25f;
      pitch = (sf(1.0f) - r) * pitch;
    }
  }
  g.SetVar(kVarAimVertical, pitch.v);
  g.SetVar(kVarAimHorizontal, y.v);

  bool arrivalPhase = phase == p.phase494 || phase == p.phase4b8 || phase == p.phase48c;
  Vec3 chest = {a3.x, chestY.v, a3.z};
  Vec3 tgt = {t3.x, t3.y, t3.z};
  bool far = p.phase == p.phase4a0 && p.f2e8 == 0 && sf(Dist(Vec3{a3.x, a3.y, a3.z}, tgt)) > sf(4.0f);
  if (!far && !arrivalPhase) return;

  sf arrival = Sat(sf(Dist(chest, tgt)) / (sf(p.intercept) + p.speed));
  sf v = !(pitch >= sf(0.5f)) ? sf(crt_powf(Sat(pitch + pitch).v, 1.25f)) * 0.5f
                             : (sf(crt_powf(Sat(((pitch - 0.5f) + pitch) - 0.5f).v, F(0x3f4ccccd))) + 1.0f) * 0.5f;
  g.SetVar(kVarDirectionPitch, v.v);
  if (arrivalPhase) g.SetVar(kVarZipArrival, arrival.v);
}

float DivePitch(const Vec3& vel) {
  sf r = Sat(sf(Atan2(vel.y, Len2(vel))) * F(0xbf5189f1));
  return (r * 0.75f + 0.25f).v;
}

}  // namespace msm2::anim
