// HeroStateWebZip (processor) OnEnter 0x1390520 and attach points 0x13928e0 (docs/re/webzip.md section 1).
#include <cstring>

#include "msm2/animgraph.h"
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

void RequestAnim(const WebZipProc& p, const uint8_t* td, animgraph::Graph& g) {
  g.Restart(0);
  if (uint32_t rezip = rd<uint32_t>(td, 0x9f)) g.SetTag(0x3b8958d4, rezip);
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
