// Native edge guard, optional synced height and DropoffHunter request writes.
#include "msm2/ground_motion.h"
#include "oracle.h"
#include <bit>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))
namespace {
struct Rng {
  uint64_t v = 0x790aadfcc323fd13ull;
  uint64_t next() {
    v ^= v << 13;
    v ^= v >> 7;
    return v ^= v << 17;
  }
  template <class T> void bytes(T &v) {
    auto *p = reinterpret_cast<uint8_t *>(&v);
    for (size_t i = 0; i < sizeof v; ++i)
      p[i] = uint8_t(next());
  }
  float number() {
    constexpr uint32_t special[] = {
        0,          0x80000000, 0x7f800000, 0xff800000, 0x7fc021ab,
        0xffc041ba, 1,          0x80000001, 0x3f333333, 0x3fc00000};
    return next() % 4
               ? float(next() >> 40) * 0x1p-20f - 8
               : std::bit_cast<float>(special[next() % std::size(special)]);
  }
};
enum Call : uint32_t {
  Synced,
  Mover,
  Hunter,
  Owns,
  Query,
  Height,
  Edge,
  Position,
  Ahead,
  Count
};
struct Context {
  uint8_t actor[0x90]{}, synced[8]{};
  mover::MoverStandard mover;
  dropoff::DropoffHunter hunter;
  uint64_t base;
  uint32_t query;
  float height, aheadDist, aheadDrop;
  Vec3 position;
  bool hasSynced, hasMover, hasHunter, owns, edge, ahead;
  std::vector<uint8_t> log[2];
  uint64_t counts[Count]{};
} c;
void need(bool ok) {
  if (!ok)
    std::abort();
}
template <class T> T get(const void *p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void put(void *p, const T &v) {
  std::memcpy(p, &v, sizeof v);
}
template <class T> void val(int s, const T &v) {
  const auto *p = reinterpret_cast<const uint8_t *>(&v);
  c.log[s].insert(c.log[s].end(), p, p + sizeof v);
}
void call(int s, Call k) {
  val(s, uint32_t(k));
  if (s)
    ++c.counts[k];
}
void *lookup(int s, Call k) {
  call(s, k);
  switch (k) {
  case Synced:
    return c.hasSynced ? c.synced : nullptr;
  case Mover:
    return c.hasMover ? &c.mover : nullptr;
  case Hunter:
    return c.hasHunter ? &c.hunter : nullptr;
  default:
    std::abort();
  }
}
MSABI void *s_lookup(void *list, void *ci) {
  need(list == c.actor + 0x58 || list == c.actor + 0x80);
  switch (uint64_t(ci) - c.base) {
  case 0xb87e080:
    return lookup(1, Synced);
  case 0xc22b320:
    return lookup(1, Mover);
  case 0xb1f0800:
    return lookup(1, Hunter);
  default:
    std::abort();
  }
}
uint32_t actorHandle() {
  return (uint32_t(get<uint16_t>(c.actor + 8) & 0x7ff) << 20) |
         (get<uint32_t>(c.actor + 12) & 0xfffff);
}
bool owns(int s) {
  call(s, Owns);
  val(s, actorHandle());
  return c.owns;
}
uint32_t query(int s, float minimum) {
  call(s, Query);
  val(s, minimum);
  return c.query;
}
float height(int s, uint32_t q) {
  call(s, Height);
  val(s, q);
  return c.height;
}
bool edge(int s, float distance, float h) {
  call(s, Edge);
  val(s, distance);
  val(s, h);
  return c.edge;
}
MSABI bool s_owns(void *synced, uint32_t h) {
  need(synced == c.synced && h == actorHandle());
  return owns(1);
}
MSABI uint32_t *s_query(void *synced, float *minimum, uint32_t zero) {
  need(synced == c.synced && !zero);
  query(1, *minimum);
  return &c.query;
}
MSABI void s_height(void *synced, void *out, uint32_t q, uint32_t zero,
                    uint64_t z) {
  need(synced == c.synced && !zero && !z);
  put(static_cast<uint8_t *>(out) + 4, height(1, q));
}
MSABI bool s_edge(void *actor, float *, float *, float distance, float h) {
  need(actor == c.actor);
  return edge(1, distance, h);
}
const Vec3 *position(int s) {
  call(s, Position);
  return &c.position;
}
bool ahead(int s, float maxDist, float minHeight, float *dist, float *drop) {
  call(s, Ahead);
  val(s, maxDist);
  val(s, minHeight);
  *dist = c.aheadDist;
  *drop = c.aheadDrop;
  return c.ahead;
}
MSABI const Vec3 *s_position(void *actor) {
  need(actor == c.actor);
  return position(1);
}
MSABI bool s_ahead(void *hunter, float *dist, float *drop, float maxDist,
                   float minHeight) {
  need(hunter == &c.hunter);
  return ahead(1, maxDist, minHeight, dist, drop);
}
struct Env final : GroundMotionTowardEnv {
  uint64_t SyncedAnim() override { return uint64_t(lookup(0, Synced)); }
  const mover::MoverStandard *Mover() override {
    return static_cast<const mover::MoverStandard *>(lookup(0, ::Mover));
  }
  const dropoff::DropoffHunter *Hunter() override {
    return static_cast<const dropoff::DropoffHunter *>(lookup(0, ::Hunter));
  }
  bool OwnsHeight(uint64_t s) override {
    need(s == uint64_t(c.synced));
    return owns(0);
  }
  uint32_t HeightQuery(uint64_t s, float m) override {
    need(s == uint64_t(c.synced));
    return query(0, m);
  }
  float HeightResult(uint64_t s, uint32_t q) override {
    need(s == uint64_t(c.synced));
    return height(0, q);
  }
  bool DropEdge(float d, float h) override { return edge(0, d, h); }
  Vec3 ActorPosition() override { return *position(0); }
  bool DropAhead(float maxDist, float minHeight, float *dist,
                 float *drop) override {
    return ahead(0, maxDist, minHeight, dist, drop);
  }
};
} // namespace

int main() {
  ts::set_game_mxcsr();
  auto &o = ts::Oracle::get();
  c.base = o.exe.base;
  o.exe.patch_jump(0x29bd860, reinterpret_cast<const void *>(&s_lookup));
  o.exe.patch_jump(0x29bea20, reinterpret_cast<const void *>(&s_lookup));
  o.exe.patch_jump(0x36a1040, reinterpret_cast<const void *>(&s_owns));
  o.exe.patch_jump(0x369ffe0, reinterpret_cast<const void *>(&s_query));
  o.exe.patch_jump(0x36a09c0, reinterpret_cast<const void *>(&s_height));
  o.exe.patch_jump(0xf0c660, reinterpret_cast<const void *>(&s_edge));
  o.exe.patch_jump(0x378800, reinterpret_cast<const void *>(&s_position));
  o.exe.patch_jump(0xf0bdd0, reinterpret_cast<const void *>(&s_ahead));
  auto blockedFn = o.fn<MSABI bool (*)(void *, float, float)>(0x1458ce0);
  auto towardFn = o.fn<MSABI bool (*)(void *, const Vec3 *, const Vec3 *,
                                       float, float)>(0x1458a50);
  auto requestFn = o.fn<MSABI void (*)(void *, const Vec3 *)>(0xf0cb30);
  ts::Checker check{"state_ground_motion_oracle"};
  Rng r;
  Env e;
  for (uint64_t i = 0; i < 200000; ++i) {
    r.bytes(c.actor);
    r.bytes(c.mover);
    r.bytes(c.hunter);
    c.hasHunter = r.next() & 1;
    c.hasMover = c.hasHunter || (r.next() & 1);
    c.hasSynced = r.next() & 1;
    c.owns = r.next() & 1;
    c.edge = r.next() & 1;
    c.query = uint32_t(r.next());
    c.height = r.number();
    c.mover.contactTime = r.number();
    c.mover.heightAbove = r.number();
    c.hunter.param[2] = r.number();
    const float distance = r.number(), minimum = r.number();
    const bool hasActor = r.next() % 4 != 0;
    c.log[0].clear();
    c.log[1].clear();
    const bool want =
        blockedFn(hasActor ? c.actor : nullptr, distance, minimum);
    const bool got = GroundMotionBlocked(hasActor, distance, minimum, e);
    check.eq_u32(got, want, "edge guard", i);
    check.eq_bytes(c.log[0], c.log[1], "ordered calls/threshold bits", i);
    c.mover.stepA = r.number();
    c.ahead = r.next() % 4 != 0;
    c.aheadDist = r.number();
    c.aheadDrop = r.next() & 1 ? r.number() : c.mover.stepA * 0.98f;
    c.position = {r.number(), r.number(), r.number()};
    const Vec3 target{r.number(), r.number(), r.number()};
    Vec3 disp{r.number(), r.number(), r.number()};
    if (r.next() % 8 == 0)
      disp = {c.position.x - target.x, 0, c.position.z - target.z};
    c.log[0].clear();
    c.log[1].clear();
    const bool wantToward = towardFn(hasActor ? c.actor : nullptr, &target,
                                     &disp, distance, minimum);
    const bool gotToward =
        GroundMotionBlockedToward(hasActor, target, disp, distance, minimum, e);
    check.eq_u32(gotToward, wantToward, "edge guard toward target", i);
    check.eq_bytes(c.log[0], c.log[1], "toward ordered calls", i);
    const auto before = c.hunter;
    const Vec3 direction{r.number(), r.number(), r.number()};
    requestFn(&c.hunter, &direction);
    const auto expected = c.hunter;
    c.hunter = before;
    dropoff::RequestDirection(c.hunter, direction);
    check.eq_bytes(
        {reinterpret_cast<const uint8_t *>(&c.hunter), sizeof c.hunter},
        {reinterpret_cast<const uint8_t *>(&expected), sizeof expected},
        "direction request", i);
    if (check.failed >= 20)
      return check.report();
  }
  std::printf("200000 cases; synced%llu, height%llu, edge%llu, position%llu, "
              "ahead%llu; exact direction writes\n",
              (unsigned long long)c.counts[Owns],
              (unsigned long long)c.counts[Height],
              (unsigned long long)c.counts[Edge],
              (unsigned long long)c.counts[Position],
              (unsigned long long)c.counts[Ahead]);
  return check.report();
}
