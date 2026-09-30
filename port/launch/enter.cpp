// HeroStateZipToPointLaunchLocal::OnEnter 0x13a5300 and vf28 0x13a8aa0. Order of writes and flag
// updates follows the disassembly (data/re/scratch/13a5300.asm).
#include "msm2/launch_enter.h"

namespace msm2::launch {
namespace {

inline float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
inline bool ueq(float a, float b) { return !(a < b || a > b); }
// (x & ~m) | (v & m), the xor-and-xor bitfield store.
inline uint8_t put(uint8_t x, uint8_t v, uint8_t m) { return (uint8_t)(((x ^ v) & m) ^ x); }

}  // namespace

void UpdateEntityMatrices(ZipToPointLaunchLocal& d, EnterQueries& q) {
  const Mat4 identity{{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}}};
  Mat4 m;
  if (!q.EntityWorld(d.TargetId, &m)) m = identity;
  d.TargetWorld = m;
  d.TargetInv = Inverse(m);
  if (!q.EntityWorld(d.Id25c, &m)) m = identity;
  d.World25c = m;
  d.Inv25c = Inverse(m);
}

bool EnterFlag(const ZipToPointLaunchLocal& d, const PointLaunchTD& td) {
  if (d.Flags3a5 & 0x20) return false;
  return td.F81 == 0;
}

void OnEnter(ZipToPointLaunchLocal& d, const PointLaunchTD& t, const TmFields& tm, EnterQueries& q) {
  const float k1e30 = F(0x7149f2ca);
  q.BaseEnter(d);
  d.Anim = t.Anim7c;
  d.Flags3a9 = put(d.Flags3a9, t.F82, 0x01);
  d.Flags3a9 = (uint8_t)((d.Flags3a9 & 0x7f) | ((t.F83 & 0xf8) << 4));
  d.F384 = t.F81;
  bool moving = !(ueq(t.F38.x, 0.0f) && ueq(t.F38.y, 0.0f) && ueq(t.F38.z, 0.0f));
  d.Flags3a5 &= 0xfc;
  d.Flags3aa = (uint8_t)((d.Flags3aa & 0xfe) | moving);
  d.Flags3a7 &= 0xe7;
  d.F3a4 = 0;
  uint8_t a9 = d.Flags3a9;
  a9 = put(a9, (uint8_t)(t.F82 >> 1), 0x02);
  a9 = put(a9, (uint8_t)(t.F82 << 1), 0x04);
  a9 = put(a9, (uint8_t)(t.F82 >> 1), 0x08);
  a9 = put(a9, (uint8_t)(t.F82 << 1), 0x10);
  a9 = put(a9, t.F82, 0x20);
  a9 = put(a9, t.F82, 0x40);
  d.Flags3a9 = a9;
  uint8_t a5 = (uint8_t)((d.Flags3a5 & 0x7f) | ((t.F84 & 0xfc) << 5));
  d.F371 = t.F80;
  a5 = put(a5, (uint8_t)(t.F84 << 5), 0x40);
  a5 = put(a5, (uint8_t)(t.F83 << 1), 0x08);
  d.Flags3a5 = a5;
  uint8_t a7 = (uint8_t)((d.Flags3a7 & 0xfd) | ((t.F84 & 8) || (t.F85 & 2) ? 2 : 0));
  a7 = put(a7, (uint8_t)(t.F84 >> 1), 0x04);
  a7 = (uint8_t)((a7 & 0x7f) | (t.F85 << 7));
  d.TargetDistXZ = k1e30;
  d.Flags3a7 = a7;
  d.F36c = -1;
  d.F37c[0] = d.F37c[1] = 0;
  d.Flags3a8 = (uint8_t)((d.Flags3a8 & 0xef) | ((d.Flags3a8 & 0x10) && !(a9 & 0x20) ? 0x10 : 0));
  d.LedgeHeight = k1e30;
  d.F1ac = k1e30;
  for (float& p : d.PathDist) p = k1e30;
  d.F1b0 = 0;
  d.F1bc = 0;
  d.F334 = t.F5c;
  d.Handle2e0 = t.Handle50;
  d.TargetId = q.HandleId(t.Entity);
  d.TargetDist = t.F58;
  d.Id25c = q.HandleId(t.Handle48);
  d.Flags3a7 = put(d.Flags3a7, t.F84, 0x40);
  if (d.Flags3a7 & 0x40) d.Flags3a8 = (uint8_t)((d.Flags3a8 & 0xbf) | 0x20);
  UpdateEntityMatrices(d, q);

  uint64_t other = q.Entity(d.Id25c);
  uint64_t target = q.Entity(d.TargetId);
  uint64_t otherRoot = q.Root(other);
  uint64_t targetRoot = q.Root(target);
  d.Flags3aa = (uint8_t)((d.Flags3aa & 0xfb) | (otherRoot && otherRoot == targetRoot ? 4 : 0));
  const LedgePathComponent* ledge = target ? q.Ledge(target) : nullptr;
  bool anchor = (ledge && (ledge->Flags >> 16 & 1)) || (d.Flags3a9 & 1) || (int8_t)t.F83 < 0;
  d.Flags3a5 = (uint8_t)((d.Flags3a5 & 0xef) | (anchor ? 0x10 : 0));
  bool sound = (!(tm.F7ff >> 2 & 1) || (tm.F7ff >> 4 & 1)) && !(tm.F7c4 >> 2 & 1);
  if (!(d.Flags3a6 & 1) && (!ledge || (ledge->Flags >> 15 & 1))) sound = false;
  uint8_t f20 = !sound && !(d.Flags3a5 & 0x10) && !(t.F84 & 0x10) ? 0x20 : 0;
  d.Flags3a5 = (uint8_t)((d.Flags3a5 & 0xdf) | f20);
  uint8_t bit7 = 0;
  if (ledge) {
    d.Flags3a6 = (uint8_t)((d.Flags3a6 & 0xfd) | (ledge->Kind ? 2 : 0));
    bit7 = ledge->Flags >> 7 & 1;
  } else {
    d.Flags3a6 &= 0xfd;
  }
  d.Flags3a6 = (uint8_t)((d.Flags3a6 & 0xfb) | (bit7 << 2));
  d.StartPos = q.HeroPos();
  d.BaseExitDir = {0.0f, 0.0f, 0.0f};
  d.ExitDir = {0.0f, 0.0f, 0.0f};
  d.F370 = 0;
  d.Stick = 1.0f;
  d.PressTimer = k1e30;
  d.BoostFx = 0;
  d.MaxExitAngle = q.Config().MaxExitAngle;
  d.ObstacleHandle = 0;
  d.F372 = d.Flags3a5 >> 4 & 2;
  if (target) {
    if (const CustomPointLaunchComponent* c = q.CustomLaunch(target)) {
      d.ObstacleHandle = c->Actor;
      float a = c->MaxExitAngle;
      if (!(a >= 0.0f)) a = d.MaxExitAngle;
      d.MaxExitAngle = a;
      bool set = (d.Flags3aa & 1) || q.CustomLaunchSet(*c);
      d.Flags3aa = (uint8_t)((d.Flags3aa & 0xfe) | set);
      if (c->Mode == 1) d.F372 = 1;
    }
  }
  if (d.Flags3a8 & 0x40) q.TrackerHint();
  if (EnterFlag(d, t)) d.Flags3a8 |= 0x80;
  if (sound) q.Sound(0xe0be6e9d);
  q.HeroSignal();
  float sample = 0.0f;
  q.MoverSample(&sample);
  d.SpeedSample = sample;
  d.EntryVel = tm.Vel;
  d.DirToTarget = {0.0f, 0.0f, 0.0f};
  if (d.Flags3a7 & 4) {
    q.Hint(d);
    if (d.Flags3a7 & 4) {
      d.Flags3a7 |= 0x10;
      return;
    }
  }
  if ((uint8_t)(t.F81 - 1) <= 1 || (tm.F7ff >> 2 & 1) || (tm.F801 >> 6 & 1)) d.Flags3a7 |= 0x10;
}

}  // namespace msm2::launch
