// HTM +0x4f0 0x1122670 and +0x4f8 0x11227d0 (msm2/state_traversal_strike.h), from the disassembly.
#include <cstring>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_traversal_strike.h"

namespace msm2::state {

namespace {
using F = sf;
constexpr uint32_t kCompLineFire = 0xb23f190, kCompTargetData = 0xc24ffc0;
constexpr uint32_t kStrikeIntro = 0xc6aa87cb;  // WAMHeroStateType_WebStrikeIntro
F Abs(F x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) & 0x7fffffffu); }
}  // namespace

bool TransitionTraversalStrike(uint64_t target, const TraversalStrikeIds& ids, TraversalStrikeTmEnv& e) {
  if (!target) return false;
  uint8_t q[0x90];
  e.QueryInit(q);
  if (!e.WamQuery(q, target)) return false;
  WebRushData d{};
  TransitionDataInitBase(d.bytes);  // 0x13c3b20 = 0x1290210 (InitBase, empty handle, move 0, flags 0) + the class id
  const uint64_t none = 0;
  std::memcpy(d.bytes + 0x23, &none, 8);
  std::memset(d.bytes + 0x2b, 0, 6);
  std::memcpy(d.bytes, &ids.rushId, 4);
  d.bytes[4] = 0x31;
  std::memcpy(d.bytes, &ids.tsfId, 4);
  d.bytes[4] = 0x31;
  const uint64_t h = e.TargetHandle(e.ActorId(target));
  std::memcpy(d.bytes + 0x23, &h, 8);
  std::memcpy(d.bytes + 0x2b, q, 4);
  if (const uint8_t* c = e.HeroComp(kCompLineFire)) d.bytes[0x2f] = (c[0x1d9] >> 5) & 1;
  return e.RequestState(kTraversalStrikeFlight, d.bytes);
}

bool TransitionStrikeMelee(uint32_t follow, const Vec3& aim, float range, TraversalStrikeTmEnv& e) {
  if ((e.TmF7c0() >> 3) & 1) return false;
  if (!follow) return false;
  const F r = range < 0.0f ? F(3.0f) : F(range);
  const Vec3 h = e.HeroPosition();
  const F dx = F(aim.x) - F(h.x), dy = F(aim.y) - F(h.y), dz = F(aim.z) - F(h.z);
  const F d2 = (dy * dy + dx * dx) + dz * dz;
  if (d2 > r * r) return false;  // vcomiss; ja
  uint8_t q[0x90];
  if (!e.MoveExists(follow)) {
    e.QueryInit(q);
    std::memcpy(q, &follow, 4);
    return e.TmVf168(q);
  }
  const uint32_t tid = e.MoveTargetCount(follow) >= 1 ? e.MoveTarget0(follow) : 0;
  const uint64_t t = e.Resolve(tid);
  if (t) {
    bool flag = false;
    if (const uint8_t* c = e.ActorComp(t, kCompTargetData)) {
      uint32_t v;
      std::memcpy(&v, c + 0x4c, 4);
      flag = (v >> 29) & 1;
    }
    const uint8_t* o = e.Coll140(e.ActorId(t));
    const uint8_t* rec = e.CollEntry(e.ActorId(t));
    if ((!o || !e.Coll140Flag(o)) && (!rec || !rec[0xb5]) && !flag) return false;
  }
  e.QueryInit(q);
  std::memcpy(q, &follow, 4);
  if (t) {
    int32_t n;
    std::memcpy(&n, q + 0x14, 4);
    if (n < 2) {
      const uint32_t id = e.ActorId(t);
      std::memcpy(q + 0xc + 4 * n, &id, 4);
      ++n;
      std::memcpy(q + 0x14, &n, 4);
    }
  }
  return e.TmVf168(q);
}

bool TransitionWebRushToMelee(const uint8_t q[0x90], const TraversalStrikeIds& ids, TraversalStrikeTmEnv& e) {
  uint32_t move;
  std::memcpy(&move, q, 4);
  if (!e.MoveExists(move)) return false;
  const uint8_t* w = e.MoveWamData(move, kStrikeIntro);
  if (!w) return false;
  int32_t n;
  std::memcpy(&n, q + 0x14, 4);
  if (n <= 0) return false;
  uint32_t tid;
  std::memcpy(&tid, q + 0xc, 4);
  const uint64_t t = e.Resolve(tid);
  if (!t) return false;
  const uint32_t follow = e.FollowMove(move);
  if (follow && !(F(0.0f) >= F(e.Mover6dc()))) {
    const Vec3 tp = e.ActorPosition(t);
    const Vec3 hp = e.TmHeroPosition();
    const F dx = F(tp.x) - F(hp.x), dz = F(tp.z) - F(hp.z);
    float r, ry;
    std::memcpy(&r, w + 0x28, 4);
    std::memcpy(&ry, w + 0x2c, 4);
    if (!(dz * dz + dx * dx >= F(r) * F(r)) && !(Abs(F(tp.y) - F(hp.y)) >= F(ry)))
      return e.TmVf4f8(follow, e.ActorPosition(t), -1.0f);
  }
  WebRushData d{};
  TransitionDataInitBase(d.bytes);  // 0x1290210
  const uint64_t none = 0;
  std::memcpy(d.bytes + 0x23, &none, 8);
  std::memset(d.bytes + 0x2b, 0, 6);
  std::memcpy(d.bytes, &ids.rushId, 4);
  d.bytes[4] = 0x31;
  const uint64_t h = e.TargetHandle(e.ActorId(t));
  std::memcpy(d.bytes + 0x23, &h, 8);
  std::memcpy(d.bytes + 0x2b, q, 4);
  if (const uint8_t* c = e.HeroComp(kCompLineFire)) d.bytes[0x2f] = (c[0x1d9] >> 5) & 1;
  if (e.Cache1c0()) d.bytes[0x30] = 1;
  return e.RequestState(kWebRushToMelee, d.bytes);
}

}  // namespace msm2::state
