// BotStateWallFlop (vtable of class info 0x3f6500, 0x1f8 bytes): the state BotReactMeleeWallFlopNodeDef's executor 0x4b9ab0 starts. OnEnter (vf2)
// 0x892850 on the params 0x891ec0 built (port/bot/wall_flop_node.cpp), with 0x893080 inside it. msm2/bot_react.h; docs/re/enemy-react.md
// "Round twenty-eight: BotStateWallFlop's OnEnter". tests/bot/wallflop_oracle.cpp runs the exe's beside this.
#include <cmath>
#include <cstring>

#include "msm2/bot_react.h"
#include "msm2/math.h"

namespace msm2::bot {
namespace {
template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
float Bits(uint32_t b) {
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}
float Abs(float a) {
  uint32_t b;
  std::memcpy(&b, &a, 4);
  return Bits(b & 0x7fffffffu);
}
float Mx(float a, float b) { return a > b ? a : b; }  // vmaxss a, b

// The actor's forward: its transform's (the actor's first qword) +0x20 over the scale +0x78 (0 for a scale that is not above 0), (0, 0, 1) without one.
void Forward(const uint8_t* actor, float f[3]) {
  const uint8_t* xf = Get<const uint8_t*>(actor, 0);
  if (!xf) {
    f[0] = 0.0f, f[1] = 0.0f, f[2] = 1.0f;
    return;
  }
  const float scale = Get<float>(xf, 0x78);
  const float inv = scale > 0.0f ? 1.0f / scale : 0.0f;
  f[0] = inv * Get<float>(xf, 0x20), f[1] = inv * Get<float>(xf, 0x24), f[2] = inv * Get<float>(xf, 0x28);
}

// A vector through the matrix's 3x3 part (rows are the input's components), the point form with the translation row.
void Vector(const Mat4& m, const float v[3], uint8_t* st, size_t off) {
  Put<float>(st, off, (v[0] * m.r[0].x + v[1] * m.r[1].x) + v[2] * m.r[2].x);
  Put<float>(st, off + 4, (v[0] * m.r[0].y + v[1] * m.r[1].y) + v[2] * m.r[2].y);
  Put<float>(st, off + 8, (v[0] * m.r[0].z + v[1] * m.r[1].z) + v[2] * m.r[2].z);
}
void Point(const Mat4& m, const float v[3], uint8_t* st, size_t off) {
  Put<float>(st, off, (v[1] * m.r[1].x + v[0] * m.r[0].x) + (v[2] * m.r[2].x + m.r[3].x));
  Put<float>(st, off + 4, (v[1] * m.r[1].y + v[0] * m.r[0].y) + (v[2] * m.r[2].y + m.r[3].y));
  Put<float>(st, off + 8, (v[1] * m.r[1].z + v[0] * m.r[0].z) + (v[2] * m.r[2].z + m.r[3].z));
}
}  // namespace

// 0x893080(state, all): the wall's inverse transform (0x3117860 of the matrix at +0xf8) takes the velocity (+0x1a4) to +0x168; with `all` also the
// world point (+0x180) to +0x138, the normal (+0x18c) to +0x144, the velocity (+0x198) to +0x150, the facing (+0x1bc) to +0x15c and the horizontal
// normal (+0x1b0) to +0x174.
void WallFlopToLocal(uint8_t* st, bool all) {
  Mat4 m;
  std::memcpy(&m, st + kWsMatrix, sizeof m);
  const Mat4 inv = InverseAffine(m);
  float v[3] = {Get<float>(st, 0x1a4), Get<float>(st, 0x1a8), Get<float>(st, 0x1ac)};
  Vector(inv, v, st, 0x168);
  if (!all) return;
  float r[3];
  const auto load = [&](size_t off) { return std::memcpy(r, st + off, 12), r; };
  Point(inv, load(0x180), st, 0x138);
  Vector(inv, load(0x18c), st, 0x144);
  Vector(inv, load(0x198), st, 0x150);
  Vector(inv, load(0x1bc), st, 0x15c);
  Vector(inv, load(0x1b0), st, 0x174);
}

void WallFlopEnter(uint8_t* st, const uint8_t* p, WallFlopEnv& env) {
  env.Note(WallFlopEnv::kBaseEnter, 0);  // 0x32e8060(state, params)
  Put<uint32_t>(st, kWsClass, Get<uint32_t>(p, kWfClass));
  Put<uint32_t>(st, 0x88, Get<uint32_t>(p, kWfNode9c));
  Put<uint64_t>(st, 0x8c, Get<uint64_t>(p, kWfWall));
  Put<uint32_t>(st, 0x94, Get<uint32_t>(p, kWfBehavior3ac));
  Put<uint32_t>(st, kWsWallActor, Get<uint32_t>(p, kWfBehavior38c));
  Put<uint64_t>(st, 0x138, Get<uint64_t>(p, kWfPoint));
  Put<uint32_t>(st, 0x140, Get<uint32_t>(p, kWfPoint + 8));
  Put<uint64_t>(st, 0x144, Get<uint64_t>(p, kWfNormal));
  Put<uint32_t>(st, 0x14c, Get<uint32_t>(p, kWfNormal + 8));
  Put<uint64_t>(st, 0x198, Get<uint64_t>(p, kWfVelocity));
  Put<uint32_t>(st, 0x1a0, Get<uint32_t>(p, kWfVelocity + 8));
  Put<uint32_t>(st, 0x9c, Get<uint32_t>(p, 0x60) | 0x80000000u);  // -|params +0x60|
  for (size_t i = 0; i < 7; ++i) Put<uint32_t>(st, 0xa0 + 4 * i, Get<uint32_t>(p, 0x64 + 4 * i));
  // Params +0x8c bit 1 -> state +0x1f0 bit 6, bit 0 -> bit 4; the state's +0x1f0 bits 3 and 5 are cleared.
  uint8_t flags = st[kWsFlags];
  flags = uint8_t((flags & ~0x40) | ((p[0x8c] << 5) & 0x40));
  flags = uint8_t((flags & ~0x10) | ((p[0x8c] << 4) & 0x10));
  Put<uint32_t>(st, 0xbc, Get<uint32_t>(p, kWfConfigB));
  Put<uint32_t>(st, kWsMode, Get<uint32_t>(p, kWfOne));
  Put<uint32_t>(st, 0x1ec, Get<uint32_t>(p, 0x84));
  const uint8_t* actor = Get<const uint8_t*>(st, kWsActor);
  float f[3];
  Forward(actor, f);
  st[0x1f1] &= 0xfc;
  st[kWsFlags] = flags & 0xd7;
  Put<uint32_t>(st, 0xc8, 0);
  std::memcpy(st + kWsFacing, f, 12);
  // The wall's transform matrix (+0xf8), the identity; the wall actor's own when it is there (the default matrix 0xa019980 for an actor without one).
  Put<uint64_t>(st, 0xec, 0), Put<uint32_t>(st, 0xf4, 0), Put<uint64_t>(st, 0xf8, 0x3f800000), Put<uint64_t>(st, 0x100, 0), Put<uint32_t>(st, 0x108, 0);
  Put<uint64_t>(st, 0x10c, 0x3f800000), Put<uint64_t>(st, 0x114, 0), Put<uint32_t>(st, 0x11c, 0), Put<uint64_t>(st, 0x120, 0x3f800000);
  Put<uint64_t>(st, 0x128, 0), Put<uint32_t>(st, 0x130, 0), Put<uint32_t>(st, 0x134, 0x3f800000), Put<uint64_t>(st, 0xd0, 0);
  if (const uint8_t* wall = env.Actor(Get<uint32_t>(st, kWsWallActor))) {
    const uint8_t* m = Get<const uint8_t*>(wall, 0);
    std::memcpy(st + kWsMatrix, m ? m : env.DefaultMatrix(), 64);
  }
  Put<uint64_t>(st, 0x1a4, Get<uint64_t>(st, 0x198));
  Put<uint32_t>(st, 0x1ac, Get<uint32_t>(st, 0x1a0));
  // The point and the normal in the wall's matrix (world): the point by the translation row too, the normal's x and z made a unit horizontal normal.
  Mat4 m;
  std::memcpy(&m, st + kWsMatrix, sizeof m);
  const float pt[3] = {Get<float>(st, 0x138), Get<float>(st, 0x13c), Get<float>(st, 0x140)};
  const float n[3] = {Get<float>(st, 0x144), Get<float>(st, 0x148), Get<float>(st, 0x14c)};
  Point(m, pt, st, 0x180);
  Vector(m, n, st, 0x18c);
  const float nx = Get<float>(st, 0x18c), nz = Get<float>(st, 0x194);
  float x = nx, z = nz;
  const float big = Mx(Mx(Abs(nz), 0.0f), Abs(nx));
  if (big > 0.0f) {
    const float inv = 1.0f / big;
    const float a = inv * nx, b = inv * nz;
    const float r = std::sqrt(b * b + a * a);
    const float inv2 = 1.0f / r;
    x = inv2 * a, z = inv2 * b;
  }
  Put<float>(st, 0x1b0, x), Put<float>(st, 0x1b4, 0.0f), Put<float>(st, 0x1b8, z);
  // Bit 0 of +0x1f0: the velocity is (nearly) zero; bit 1 cleared.
  const float tiny = Bits(0x38d1b717);  // 1e-4
  const bool still = !(Abs(Get<float>(st, 0x1a4)) > tiny) && !(Abs(Get<float>(st, 0x1a8)) > tiny) && !(Abs(Get<float>(st, 0x1ac)) > tiny);
  st[kWsFlags] = uint8_t(((st[kWsFlags] & 0xfe) | (still ? 1 : 0)) & 0xfd);
  Put<uint32_t>(st, 0x1c8, 0);
  const uint32_t id = ((uint32_t(Get<uint16_t>(actor, 8)) & 0x7ffu) << 20) | (Get<uint32_t>(actor, 0xc) & 0xfffffu);
  Put<uint32_t>(st, kWsId, id);
  st[0x7a] = uint8_t((st[0x7a] & 0xf9) | 8);
  WallFlopToLocal(st, true);  // 0x893080(state, 1)
  st[kWsFlags] &= 0xfb;
  // The clip: the class requested on the bot's anim; its instance gets two tags, and when their state differs the bit 2 says whether the bot's forward
  // is against the horizontal normal (a dot product at or below 0, or unordered).
  const uint8_t* cache = Get<const uint8_t*>(st, kWsCache);
  const int32_t handle = env.Request(Get<uint32_t>(st, kWsClass));
  if (uint8_t* inst = env.Instance(handle)) {
    const uint8_t* object = ((Get<uint32_t>(inst, 4) & 0x2000000u) || inst[0x36c]) ? inst + 0x58 : Get<const uint8_t*>(inst, 0x50);
    env.InstanceTag(object, 0x4548da6, 0x3444af63);
    const uint32_t first = env.InstanceState(inst);
    env.InstanceTag(object, 0x4548da6, 0xa97bead5);
    const uint32_t second = env.InstanceState(inst);
    if (first != second) {
      float g[3];
      Forward(actor, g);
      const float dot = (g[1] * Get<float>(st, 0x1b4) + g[0] * Get<float>(st, 0x1b0)) + g[2] * Get<float>(st, 0x1b8);
      st[kWsFlags] = uint8_t((st[kWsFlags] & 0xfb) | (dot <= 0.0f || std::isnan(dot) ? 4 : 0));
    }
    env.AnimApply(handle);
  }
  // The bot's hit react component (read unchecked: the exe faults without one) is told the bot's id for this hit and the horizontal normal's world form.
  const uint8_t* comp = env.HitReact();
  const uint8_t* config = Get<const uint8_t*>(comp, 0x310);  // 0x69acb0
  env.HitReactSet(comp, config ? Get<uint32_t>(config, 0x84) : 0x4a5d0d0au);
  const float normal[3] = {Get<float>(st, 0x18c), Get<float>(st, 0x190), Get<float>(st, 0x194)};
  env.HitReactNormal(comp, normal);
  Put<uint32_t>(st, kWsDamager, id);
  if (const uint8_t* slot = env.HitReactSlot(comp)) {
    Put<uint32_t>(st, kWsDamager, Get<uint32_t>(slot, 0x298));
    Put<uint32_t>(st, kWsDamage, Get<uint32_t>(slot, 0x1cc));
  }
  env.TargetTags(env.Target(Get<uint16_t>(actor, 0x88) > 0));
  const uint32_t mode = Get<uint32_t>(st, kWsMode);
  if (mode == 1) env.SetTag(0x6341694, 0x4796a3f6);
  else if (mode == 2) env.SetTag(0x6341694, 0xeec9fb65);
  uint8_t* mover = Get<uint8_t*>(cache, 0xf8);  // 0x32e90c0, unchecked
  Put<uint32_t>(mover, 0x154, Get<uint32_t>(mover, 0x154) & 0xfffec3ffu);
  Put<uint32_t>(mover, 0x77c, Get<uint32_t>(mover, 0x77c) | 0x220f0u);
  st[kWsFlags] &= 0x7f;
  Put<uint32_t>(st, 0x1e0, Get<uint32_t>(Get<const uint8_t*>(cache, 0x98), 0xd98));  // 0x32e90b0: the mover manager's +0xd98
  env.TargetFlag(0x40);
  env.Note(WallFlopEnv::kStart, 0);  // 0x893ce0(state)
}

}  // namespace msm2::bot
