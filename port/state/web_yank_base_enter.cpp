// HeroStateWebYankBase's OnEnter 0x12a4f70 (msm2/state_web_yank_base_enter.h) from the disassembly.
#include <cstring>

#include "msm2/state_web_yank_base_enter.h"

namespace msm2::state {

namespace {
template <class T> T ld(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
template <class T> void st(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
constexpr uint32_t kShotClass = 0xad6ec60, kTrackClass = 0xb21c410, kClass_c24ffc0 = 0xc24ffc0, kHeroTrackClass = 0xb21c650;
// The engine's default for an entity without a transform record: the thread-safe static at .data 0xac3cc60 (three floats, set on first use).
constexpr float kNoPosition = -1048576.0f;  // 0xc9800000
uint32_t EntityId(const uint8_t* e) { return uint32_t(ld<uint16_t>(e, 8) & 0x7ff) << 20 | (ld<uint32_t>(e, 0xc) & 0xfffff); }
}  // namespace

void WebYankBaseOnEnter(AndThrowProc& p, const uint8_t* data, const WybGlobals& g, WybEnv& env) {
  env.StateOnEnter(p, data);
  st<uint32_t>(p.b, 0x290, uint32_t(data[0x7c]) + 1);
  // the flags from data +0x7d (the code's xor-and-xor merges, in the byte arithmetic of the code)
  uint8_t al = p.b[0x2ec], cl = data[0x7d];
  cl = uint8_t(uint8_t(cl << 5) ^ al);
  cl = uint8_t((cl & 0x40) ^ al);
  p.b[0x2ec] = cl;
  al = uint8_t(uint8_t(data[0x7d] & 0xf8) << 4);
  uint8_t dl = uint8_t(uint8_t(al ^ cl) & 0x7f) ^ al;
  p.b[0x2ec] = dl;
  al = p.b[0x2ed];
  cl = uint8_t(uint8_t(data[0x7d] << 2) ^ al);
  cl = uint8_t((cl & 4) ^ al);
  p.b[0x2ed] = cl;
  cl = uint8_t(cl >> 2);
  cl = uint8_t(~cl);
  cl = uint8_t(cl + cl);
  cl = uint8_t(cl ^ dl);
  cl = uint8_t((cl & 2) ^ dl);
  p.b[0x2ec] = cl;
  env.LocCopy(p.b + 0x100, data + 0x24);
  if (data[0x7c] != 0) {
    for (uint32_t i = 0;;) {
      if (i >= 4) break;
      env.LocTemp();
      const uint32_t next = i + 1;
      uint8_t* loc = p.b + 0x100 + size_t(next) * 0x50;
      env.LocCopy(loc, p.b + 0x100);
      env.LocSetA(loc, ld<uint32_t>(data, 0x68 + size_t(i) * 4));
      env.LocSetB(loc, data[0x78 + i]);
      st<uint32_t>(p.b, 0x14c + size_t(next) * 0x50, 0);
      i = next;
      if (!(next < data[0x7c])) break;
    }
  }
  const uint8_t* ent = env.Entity(env.LocEntityAt(0x100));
  if (!ent) {
    const uint8_t* t = env.ActorTransform(p);
    st<uint64_t>(p.b, 0x2c4, ld<uint64_t>(t, 0x20));
    st<uint32_t>(p.b, 0x2cc, ld<uint32_t>(t, 0x28));
  } else {
    const Vec3 pos = env.ActorPosition(p);
    const uint8_t* tr = env.Transform(ent);
    const float tx = tr ? ld<float>(tr, 0x30) : kNoPosition, tz = tr ? ld<float>(tr, 0x38) : kNoPosition;
    sf dx = sf(tx) - sf(pos.x), dz = sf(tz) - sf(pos.z);
    const sf m = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), sf(0.0f)));
    sf outX = dx;
    if (m > sf(0.0f)) {
      const sf inv = sf(1.0f) / m;
      dz = dz * inv;
      dx = dx * inv;
      const sf len = SqrtSS(dx * dx + dz * dz);
      const sf inv2 = sf(1.0f) / len;
      dz = inv2 * dz;
      outX = inv2 * dx;
    }
    st<float>(p.b, 0x2c4, float(outX));
    st<uint32_t>(p.b, 0x2c8, 0);
    st<float>(p.b, 0x2cc, float(dz));
    p.b[0x2ed] &= 0xfd;
    p.b[0x2ed] |= env.FindComp(ent, kShotClass) ? 2 : 0;
  }
  WybLineList list{};
  env.LineList(list);
  if (list.count >= 1) {
    uint32_t words[3];  // the code walks the stack words handle, handle, count
    std::memcpy(words, &list, sizeof words);
    for (int32_t i = 0; i < list.count; i++) {
      st<uint32_t>(p.b, 0x144 + size_t(i) * 4, words[i < 3 ? i : 2]);
      const uint8_t* o = env.HandleObject(ld<uint32_t>(p.b, 0x144 + size_t(i) * 4));
      const uint8_t flag = o && ld<int32_t>(o, 0xb8) == 1;
      p.b[0x14c + i] = flag;
      p.b[0x14e] |= flag;
    }
  } else if (p.b[0x2ec] & 0x40) {
    const uint8_t* a = env.ObjC10(0);
    const uint8_t* b = env.ObjC10(1);
    p.b[0x14c] = env.ObjC40(0, 1);
    const uint8_t second = env.ObjC40(0, 2);
    p.b[0x14d] = second;
    p.b[0x14e] = p.b[0x14c] != 0 || second != 0;
    st<uint32_t>(p.b, 0x144, ld<uint32_t>(a, 0xc));
    st<uint32_t>(p.b, 0x148, ld<uint32_t>(b, 0xc));
  }
  env.ObjA8Vf50(0x400000);
  env.MoverSetF5c8(g.minusTen, g.minusTen, g.fourPi);
  st<uint32_t>(p.b, 0x2e8, 0xb9161f1f);
  for (uint32_t i = 0, n = ld<uint32_t>(p.b, 0x290); n != 0 && i < n;) {
    const size_t off = size_t(i) * 0x50;
    if (const uint8_t* e = env.Entity(env.LocEntityAt(0x100 + off))) {
      const uint32_t id = EntityId(e);
      env.PostEntityMessage(env.HeroId(p), id);
      if (env.FindComp(e, kShotClass) && ld<uint32_t>(p.b, 0x140 + off) == 0) {
        if (const uint8_t* e2 = env.Entity(env.LocEntityAt(0x100 + off))) st<uint32_t>(p.b, 0x140 + off, env.AddShotComponent(e2));
      }
      if (const uint8_t* tk = env.FindComp(e, kTrackClass)) env.TrackerSet(tk, 5);
      if (const uint8_t* c = env.FindComp(e, kClass_c24ffc0)) {
        if (c[0x4c] & 0x80) st<uint32_t>(p.b, 0x2e8, 0x1d2e1462);
      }
    }
    n = ld<uint32_t>(p.b, 0x290);
    i++;
  }
  if (const uint8_t* tk = env.FindComp(ld<const uint8_t*>(p.b, kAtActor), kHeroTrackClass)) env.HeroTrackingOn(tk);
  if (!(sf(0.0f) > sf(env.MoverF6dc()))) {
    p.b[0x2ed] |= 1;
    if (env.HasObj318()) env.Obj318Enter(g.shotDelay);
  }
  if (ld<uint32_t>(data, 0x64) != 0) env.Call_fbb0a0();
  env.TrackerFallMode();
  env.RegisterHandler(0x12a73d0, g.key1);
  env.RegisterHandler(0x12a7420, g.key2);
}

void WebYankBaseOnReact(AndThrowProc& p, const uint8_t* msg, WybEnv& env) {
  if (!env.MsgIsReact(msg)) return;
  st<uint32_t>(p.b, 0x2dc, ld<uint32_t>(msg, 0x144));
  st<uint32_t>(p.b, 0x2e4, ld<uint32_t>(msg, 0x148));
  st<uint32_t>(p.b, 0x2d8, 0);
}

void WebYankBaseOnLineEvent(AndThrowProc& p, const uint8_t* msg, WybEnv& env) {
  const uint32_t side = ld<uint32_t>(msg, 0x138);
  if (side > 1) return;
  const uint8_t on = side != 1;
  const size_t base = side == 1 ? 0x144 : 0x148;
  for (uint32_t i = 0, n = ld<uint32_t>(p.b, 0x290); n != 0 && i < n;) {
    if (const uint8_t* o = env.HandleObject(ld<uint32_t>(p.b, base + size_t(i) * 0x50))) env.LineEventSet(o, on);
    n = ld<uint32_t>(p.b, 0x290);
    i++;
  }
}

}  // namespace msm2::state
