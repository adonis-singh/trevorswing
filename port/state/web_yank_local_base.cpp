// HeroStateWebYankBaseLocal's vf10 0x12a79b0, vf11 0x12a7a40 and vf13 0x12a7f10 (msm2/state_web_yank_local_base.h) from the disassembly.
#include <cstring>

#include "msm2/state_web_yank_local_base.h"

namespace msm2::state {

namespace {
template <class T> T ld(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
template <class T> void st(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
// The engine's default for an entity without a transform record: the thread-safe static at .data 0xac3cc60 (three floats, set on first use).
constexpr float kNoPosition = -1048576.0f;  // 0xc9800000
}  // namespace

void WylInit(AndThrowLocal& l, WylEnv& env) {
  env.InitDriver(l);
  st<uint32_t>(l.b, 0x378, 0xbf800000);
  st<uint64_t>(l.b, 0x388, 0);
  st<uint32_t>(l.b, 0x390, 0);
  l.b[0x384] = 0;
  st<uint64_t>(l.b, 0x37c, 0x7149f2ca);
  l.b[0x374] = 0;
  env.InitObject(l.b + 0x3a0);
  env.InitObject(l.b + 0x3c4);
  st<uint64_t>(l.b, 0xf0, env.MessageClass("HeroStateWebYankBaseUpdate"));
  st<uint64_t>(l.b, 0xf8, env.MessageClass("HeroStateWebYankBaseAction"));
}

void WylOnEnter(AndThrowLocal& l, const uint8_t* data, WylEnv& env) {
  env.DriverEnter(l, data);
  env.LocCopy(l.b + 0x140, data + 0x24);
  const uint8_t n = data[0x7c];
  uint32_t i = 0;
  if (n != 0) {
    for (;;) {
      if (i >= 7) break;
      env.LocTemp();
      const uint32_t next = i + 1;
      uint8_t* loc = l.b + (size_t(next) + 5) * 0x40;
      env.LocCopy(loc, l.b + 0x140);
      env.LocSetA(loc, ld<uint32_t>(data, 0x68 + size_t(i) * 4));
      env.LocSetB(loc, data[0x78 + i]);
      i = next;
      if (!(i < data[0x7c])) break;
    }
  }
  st<uint32_t>(l.b, 0x340, uint32_t(data[0x7c]) + 1);
  l.b[0x380] = (data[0x7d] >> 1) & 1;
  const uint8_t* ent = env.Entity(env.LocEntityAt(0x140));
  if (!ent) {
    const uint8_t* t = env.ActorTransform(l);
    st<uint64_t>(l.b, 0x394, ld<uint64_t>(t, 0x20));
    st<uint32_t>(l.b, 0x39c, ld<uint32_t>(t, 0x28));
  } else {
    const uint8_t* tr = env.Transform(ent);
    const float px = tr ? ld<float>(tr, 0x30) : kNoPosition, pz = tr ? ld<float>(tr, 0x38) : kNoPosition;
    const Vec3 pos = env.ActorPosition(l);
    sf dz = sf(pz) - sf(pos.z), dx = sf(px) - sf(pos.x);
    sf m = fmax_sse(fabs_bits(dz), sf(0.0f));
    m = fmax_sse(m, fabs_bits(dx));
    if (m > sf(0.0f)) {
      const sf inv = sf(1.0f) / m;
      dz = inv * dz;
      dx = inv * dx;
      const sf len = SqrtSS(dz * dz + dx * dx);
      const sf inv2 = sf(1.0f) / len;
      dx = inv2 * dx;
      dz = inv2 * dz;
    }
    st<float>(l.b, 0x394, float(dx));
    st<uint32_t>(l.b, 0x398, 0);
    st<float>(l.b, 0x39c, float(dz));
  }
  if (l.b[0x380] != 0) st<uint32_t>(env.WamObj208(), 0xe8, 2);
  env.Obj188()[0xd8] |= 1;
  env.Obj160()[0x94] = 1;
  env.Call_afa480(l);
  if (ent) {
    env.LockHold(ent);
    l.b[0x382] = 1;
  }
}

void WylOnExit(AndThrowLocal& l, WylEnv& env) {
  env.DriverExit(l);
  if (l.b[0x380] != 0) {
    if (uint8_t* o = env.WamObj208()) st<uint32_t>(o, 0xe8, 0);
  }
  env.Call_afa4a0(l);
  if (uint8_t* o = env.Obj188()) o[0xd8] &= 0xfe;
  if (uint8_t* o = env.Obj160()) o[0x94] = 0;
  if (l.b[0x382] != 0) {
    if (env.HasLock()) env.LockRelease();
    l.b[0x382] = 0;
  }
  const uint32_t n = ld<uint32_t>(l.b, 0x340);
  for (uint32_t i = 0; i < n; i++) {
    if (const uint8_t* e = env.Entity(env.LocEntityAt((size_t(i) + 5) * 0x40))) {
      const uint32_t id = uint32_t(ld<uint16_t>(e, 8) & 0x7ff) << 20 | (ld<uint32_t>(e, 0xc) & 0xfffff);
      env.PostEntityMessage(env.HeroId(l), id);
    }
  }
  if (uint8_t* o = env.Obj1b8()) st<uint32_t>(o, 0xdc, 0x3f800000);
}

}  // namespace msm2::state
