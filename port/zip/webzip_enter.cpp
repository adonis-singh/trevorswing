// HeroStateWebZip (processor) OnEnter 0x1390520 and attach points 0x13928e0 (docs/re/webzip.md section 1).
#include <cstring>

#include "../math/sse.h"
#include "msm2/animgraph.h"
#include "msm2/anim_zip.h"
#include "msm2/mover.h"
#include "msm2/zip.h"

namespace msm2::zip {
namespace {

template <class T>
T rd(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

// 0x13928e0: attach points +0x168 (left) / +0x174 (right) from the transition data or the target side.
void AttachPoints(WebZipProc& p, const uint8_t* td, const Mat4& hero) {
  uint32_t f = rd<uint32_t>(td, 0x83);
  p.has168 = (f >> 12) & 1;
  if (p.has168) p.p168 = rd<Vec3>(td, 0x3b);
  p.has174 = (f >> 13) & 1;
  if (p.has174) p.p174 = rd<Vec3>(td, 0x4f);
  p.td_2b = rd<uint32_t>(td, 0x2b);
  if (p.has168 || p.has174) return;
  if (p.td_2b == 0) {
    if ((td[0x83] & 0x18) == 0) {
      const Vec4& r0 = hero.r[0];
      const Vec4& pos = hero.r[3];
      float d = ((p.target.y - pos.y) * r0.y + (p.target.x - pos.x) * r0.x) + (p.target.z - pos.z) * r0.z;
      if (d > 0.0f) {
        p.p168 = p.target;
        p.has168 = 1;
      } else {
        p.p174 = p.target;
        p.has174 = 1;
      }
      goto both;
    }
    p.p174 = p.target;
  }
  p.has168 = 0;
  p.has174 = 1;
both:
  if ((f >> 7) & 1) {
    p.p168 = p.target;
    p.p174 = p.target;
    p.has168 = 1;
    p.has174 = 1;
  }
}

}  // namespace

void ProcEnter(WebZipProc& p, const uint8_t* td, const Mat4& hero, const Vec3& mover_up, const Vec3& mover_vel) {
  uint32_t f = rd<uint32_t>(td, 0x83);
  p.b1b0 = td[0x83] & 1;
  p.b1b1 = (f >> 3) & 1;
  p.target = rd<Vec3>(td, 0x5b);
  p.b1b3 = (f >> 15) & 1;
  p.b1b4 = (f >> 4) & 1;
  p.b1b5 = td[0xa7];
  p.lines[0] = p.lines[1] = 0;
  p.b1ba = 0;
  p.b1bb = p.b1b5 == 0;
  p.anim_align = 0;
  p.root_motion = 0;
  p.rope_ref = 0;
  p.b1b2 = (td[0x83] & 0x30) != 0;
  Vec3 d{p.target.x - hero.r[3].x, 0.0f, p.target.z - hero.r[3].z};
  p.dir = Norm(d);
  p.td_8b = rd<uint32_t>(td, 0x8b);
  p.td_8f = rd<uint32_t>(td, 0x8f);
  p.rezip_count = rd<uint32_t>(td, 0x9b);
  p.sling_kind = rd<uint32_t>(td, 0x97);
  AttachPoints(p, td, hero);
  p.up0 = mover_up;
  p.vin = mover_vel;
}

void ProcEnterMover(const WebZipProc& p, mover::MoverStandard& m) {
  if (p.b1b1) return;
  m.flags2 |= 0xa0;
  m.flags |= 0x10;
}

void ProcExitMover(mover::MoverStandard& m) {
  m.flags2 &= ~0xa0u;
  m.flags &= ~0x10u;
  mover::SetUp(m, Vec3{0.0f, 1.0f, 0.0f});
}

uint32_t AnimClass(const WebZipProc& p, const uint8_t* td) {
  if (uint32_t anim = rd<uint32_t>(td, 0x87)) return anim;
  const uint32_t f = rd<uint32_t>(td, 0x83);
  if ((f >> 7) & 1) return 0x12912906;
  if ((f >> 4) & 1) return 0x88a34075;
  if ((f >> 3) & 1) return 0xc4e9885e;
  const uint32_t kind = rd<uint32_t>(td, 0x93);
  if (p.has168 && p.has174) return kind == 1 ? 0xb5fcf75a : 0xb542d3d9;
  if (kind == 5) return 0x3bea90e8;
  if (p.has168) return kind == 1 ? 0x440a322 : kind == 4 ? 0xc8586e7e : 0x4fe87a1;
  return kind == 1 ? 0xd0019cfd : kind == 4 ? 0x1c1951a1 : 0x78a6128;
}

void UpdateAim(const WebZipProc& p, const Mat4& hero, float dt, webline::AimState& aim, anim::AnimGraph& g) {
  // 0x1393a70's world-point branch. Entity-local attachments and target joints are caller-owned inputs.
  Vec3 target = p.has168 ? p.p168 : p.p174;
  if (p.has168 && p.has174)
    target = detail::V3((sf(p.p168.x) + p.p174.x) * 0.5f, (sf(p.p168.y) + p.p174.y) * 0.5f,
                       (sf(p.p168.z) + p.p174.z) * 0.5f);
  aim.yawMin = -180.0f;
  aim.yawMax = 180.0f;
  webline::AimUpdate(aim, hero, target, dt, true, g);
}

void RequestAnim(const WebZipProc& p, const uint8_t* td, const Mat4& hero, webline::AimState& aim, animgraph::Graph& g) {
  g.Restart(0);
  if (uint32_t rezip = rd<uint32_t>(td, 0x9f)) g.SetTag(0x3b8958d4, rezip);
  aim.flags |= 1;
  UpdateAim(p, hero, 0.0f, aim, g);
  if (!p.b1b5) g.Request(AnimClass(p, td), -1.0f);
}

float AnimRate(const WebZipProc& p, const uint8_t* td, const HeroSlingData& s, animgraph::Graph& g) {
  const float dur = fmin_sse(g.LayerDuration(0), 0.35f);
  if (s.ScaleAnim) g.SetRate(fmax_sse(dur / p.T, 1.0f), 0);
  g.SetTag(0xb7f0930d, (rd<uint32_t>(td, 0x83) >> 11) & 1 ? 0x5d36fbe1 : 0xfac72791);
  return dur;
}

Vec3 FacingRates(const WebZipProc& p, float x) {
  const float k = x / p.T;
  return {k * FloatFromBits(0xc0000000), FloatFromBits(0xc1f00000), k * FloatFromBits(0x41490fdb)};
}

}  // namespace msm2::zip

namespace msm2::webline {
namespace {
// 0x1161b36..0x1161bb4: the native near-zero range keeps its below/equal/above branches, including NaNs.
float aimRange(sf angle, sf low, sf high) {
  const sf range = high - low;
  if (fabs_bits(range) > sf(1e-4f)) return float(Sat((angle - low) / range));
  if (!(angle >= low)) return 0.0f;
  return angle > low ? 1.0f : 0.5f;
}
}  // namespace

void AimUpdate(AimState& s, const Mat4& actor, const Vec3& target, float dt, bool chest, anim::AnimGraph& graph) {
  using namespace detail;
  Vec3 dir = Norm(V3(sf(target.x) - actor.r[3].x, sf(target.y) - (sf(chest ? 1.0f : 0.0f) + actor.r[3].y),
                    sf(target.z) - actor.r[3].z));
  Mat3 basis;
  for (unsigned i = 0; i < 3; ++i) basis.r[i] = {actor.r[i].x, actor.r[i].y, actor.r[i].z};
  const Mat3 inverse = Inverse(basis);
  const sf x = (sf(dir.y) * inverse.r[1].x + sf(dir.x) * inverse.r[0].x) + sf(dir.z) * inverse.r[2].x;
  const sf y = (sf(dir.y) * inverse.r[1].y + sf(dir.x) * inverse.r[0].y) + sf(dir.z) * inverse.r[2].y;
  const sf z = (sf(dir.y) * inverse.r[1].z + sf(dir.x) * inverse.r[0].z) + sf(dir.z) * inverse.r[2].z;
  const float yaw = aimRange(sf(Atan2(float(x), float(z))) * F(0x42652ee0), s.yawMin, s.yawMax);
  const float pitch = aimRange(sf(Atan2(float(y), float(LenXZ_MaxZX(x, z)))) * F(0xc2652ee0), s.pitchMin, s.pitchMax);
  // The native JE also takes an unordered yaw comparison. Reset preserves the remaining manager flag bits.
  if (!(s.yaw < 1e30f || s.yaw > 1e30f) || (s.flags & 1)) {
    s.flags &= ~1u;
    s.yaw = yaw;
    s.pitch = pitch;
    s.yawVelocity = s.pitchVelocity = 0.0f;
  } else {
    s.yaw = SpringStep(s.yaw, yaw, &s.yawVelocity, -720.0f, -720.0f, 540.0f, dt);
    s.pitch = SpringStep(s.pitch, pitch, &s.pitchVelocity, -720.0f, -720.0f, 540.0f, dt);
  }
  graph.SetVar(anim::kVarDirectionYaw, s.yaw);
  graph.SetVar(anim::kVarDirectionPitch, s.pitch);
  graph.SetVar(anim::kVarAimHorizontal, s.yaw);
  graph.SetVar(anim::kVarAimVertical, s.pitch);
}
}  // namespace msm2::webline
