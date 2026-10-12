// Oracle test of port/rangedtarget/query_build.cpp: stage 5 0x10e6730 with its location check 0x10e8cf0 (the valid pick types, the query list) from Spider-Man2.exe next to
// the port on random processors and a fake world: candidates whose components, bodies (locations with the four kinds' vtable hashes), joint records, actors with transforms
// and the collider slots (the real 0x10d2f20 reads them) are arena blocks; every engine call under the two functions (component and actor lookups, the readiness checks,
// the joint lookups, the bone position, the joint matrix) is a logging stub with answers derived from the case seed, the call's tag and its arguments. The matrix product
// 0x31151c0, Atan2, NegElevation and the pure memory readers run for real. Compared: the whole processor image and the call logs.
// Usage: rangedtarget_query_build_oracle [cases] [seed]
#include "scene.h"

using namespace rtest;
using namespace msm2;

namespace {
constexpr int kComps = 24, kActors = 6, kBodies = 6, kLocs = 16, kRecords = 8, kOwners = 4, kMats = 4, kSlots = 8;
enum Tag : uint32_t { kTick = 1, kTick2, kComponent, kFind, kActorOf, kReadyA, kActive, kReadyB, kReach, kJointValid, kLocation, kBone, kMatrix, kJointOfSlot, kRecord };

struct World {
  alignas(16) uint8_t comp[kComps][0x400], actor[kActors][0x100], xf[kActors][0x100], body[kBodies][0x100], entry[kLocs][0x20], loc[kLocs][0x200], record[kRecords][0x100],
      owner[kOwners][0x100], mat[kMats][0x40], tick[2][0x300], cache[0x300], aim[0x40], hero[0x100], heroXf[0x100];
  alignas(16) uint8_t collider[0x58 + kSlots * 0x568 + 0x100];
  uint64_t locVtable[4], tickVtable[0x100];
  uint64_t seed;
  uint64_t base;
  Log log[2];
};
World w;

uint64_t Mix(uint64_t x) {
  x += 0x9e3779b97f4a7c15ull;
  x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
  x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
  return x ^ (x >> 31);
}
uint64_t Ans(uint32_t tag, uint64_t a = 0, uint64_t b = 0) { return Mix(Mix(Mix(w.seed ^ tag) ^ a) ^ b); }
uint32_t Id(const void* p) {
  const uint8_t* b = static_cast<const uint8_t*>(p);
  if (!b) return 0;
  const auto in = [&](const uint8_t* lo, size_t size, size_t n, uint32_t first) -> int { return b >= lo && b < lo + size * n ? int(first + (b - lo) / size) : -1; };
  int i;
  if ((i = in(w.comp[0], 0x400, kComps, 1)) >= 0) return uint32_t(i);
  if ((i = in(w.actor[0], 0x100, kActors, 100)) >= 0) return uint32_t(i);
  if ((i = in(w.xf[0], 0x100, kActors, 200)) >= 0) return uint32_t(i);
  if ((i = in(w.body[0], 0x100, kBodies, 300)) >= 0) return uint32_t(i);
  if ((i = in(w.loc[0], 0x200, kLocs, 400)) >= 0) return uint32_t(i);
  if ((i = in(w.mat[0], 0x40, kMats, 500)) >= 0) return uint32_t(i);
  if ((i = in(w.tick[0], 0x300, 2, 600)) >= 0) return uint32_t(i);
  if (b == w.hero) return 700;
  std::fprintf(stderr, "unknown object %p\n", p);
  std::abort();
}
template <class... A> void Log_(int s, uint32_t tag, A... args) {
  w.log[s].put(tag);
  (w.log[s].put(uint64_t(args)), ...);
}
uint32_t ActorHandleOf(const uint8_t* a) { return (get<uint16_t>(a + 8) & 0x7ffu) << 20 | (get<uint32_t>(a + 0xc) & 0xfffffu); }

uint8_t* Component(int s, uint32_t handle) {
  Log_(s, kComponent, handle);
  return handle >= 1 && handle <= kComps ? w.comp[handle - 1] : nullptr;
}
uint8_t* ActorOf(int s, uint32_t handle) {
  Log_(s, kActorOf, handle);
  return handle >= 1 && handle <= kActors ? w.actor[handle - 1] : nullptr;
}
uint8_t* Find(int s, const uint8_t* actor, uint32_t cls) {
  Log_(s, kFind, Id(actor), cls);
  return Ans(kFind, Id(actor), cls) % 3 == 0 ? nullptr : w.comp[Ans(kFind, Id(actor), cls) % kComps];
}
bool Ready(int s, uint32_t tag, const uint8_t* c, uint32_t arg) {
  Log_(s, tag, Id(c), arg);
  return Ans(tag, Id(c), arg) % 3 != 0;
}
bool Reach(int s, const uint8_t* c, const Vec3& from, float radius) {
  Log_(s, kReach, Id(c), __builtin_bit_cast(uint32_t, from.x), __builtin_bit_cast(uint32_t, from.y), __builtin_bit_cast(uint32_t, from.z));
  Log_(s, kReach, __builtin_bit_cast(uint32_t, radius));
  return Ans(kReach, Id(c)) % 3 != 0;
}
bool JointValid(int s, const uint8_t* td, uint32_t j) {
  Log_(s, kJointValid, Id(td), j);
  return Ans(kJointValid, Id(td), j) % 5 != 0;
}
uint8_t* Location(int s, const uint8_t* body, uint32_t j) {
  Log_(s, kLocation, Id(body), j);
  return w.loc[Ans(kLocation, Id(body), j) % kLocs];
}
Vec3 Bone(int s, const uint8_t* actor, int32_t joint) {
  Log_(s, kBone, Id(actor), uint32_t(joint));
  Rng r(Ans(kBone, Id(actor), uint32_t(joint)));
  return {r.f(-9, 9), r.f(-4, 4), r.f(-9, 9)};
}
const uint8_t* Matrix(int s, const uint8_t* xf, uint32_t joint) {
  Log_(s, kMatrix, Id(xf), joint);
  return w.mat[Ans(kMatrix, Id(xf), joint) % kMats];
}
int32_t JointOfSlot(int s, const uint8_t* td, int32_t slot) {
  Log_(s, kJointOfSlot, Id(td), uint32_t(slot));
  return int32_t(Ans(kJointOfSlot, Id(td), uint32_t(slot)) % 24) - 3;
}
const uint8_t* Record(int s, const uint8_t* td, uint8_t idx) {
  Log_(s, kRecord, Id(td), idx);
  const uint64_t h = Ans(kRecord, Id(td), idx);
  return h % 6 == 0 ? nullptr : w.record[(h >> 8) % kRecords];
}

MSABI uint8_t* s_tick(const uint8_t* object, uint64_t flag) {
  Log_(0, kTick, Id(object), uint8_t(flag));
  const uint64_t h = Ans(kTick, Id(object));
  return h % 3 == 0 ? nullptr : w.tick[1];
}
MSABI void v_tick2(const uint8_t* self) { Log_(0, kTick2, Id(self)); }
MSABI uint8_t* s_component(const uint32_t* handle) { return Component(0, *handle); }
MSABI uint8_t* s_actorOf(const uint32_t* handle) { return ActorOf(0, *handle); }
MSABI uint8_t* s_findSlow(const uint8_t* p, const uint8_t* cls) { return Find(0, p - 0x58, uint32_t(uint64_t(cls) - w.base)); }
MSABI uint8_t* s_findFast(const uint8_t* p, const uint8_t* cls) { return Find(0, p - 0x80, uint32_t(uint64_t(cls) - w.base)); }
MSABI uint8_t s_readyA(const uint8_t* c, uint32_t n) { return Ready(0, kReadyA, c, n); }
MSABI uint8_t* s_active(const uint8_t* c, uint64_t flag) {
  Log_(0, kActive, Id(c), uint8_t(flag));
  return Ans(kActive, Id(c), uint8_t(flag)) % 3 != 0 ? w.tick[0] : nullptr;
}
MSABI uint8_t s_readyB(const uint8_t* c, uint32_t n) { return Ready(0, kReadyB, c, n); }
MSABI uint8_t s_reach(const uint8_t* c, const Vec3* from, float radius) { return Reach(0, c, *from, radius); }
MSABI uint8_t s_jointValid(const uint8_t* td, uint32_t j) { return JointValid(0, td, j); }
MSABI uint8_t* s_location(const uint8_t* body, uint32_t j) { return w.entry[Id(Location(0, body, j)) - 400]; }
MSABI Vec3* s_bone(Vec3* out, const uint8_t* actor, uint32_t joint) {
  *out = Bone(0, actor, int32_t(joint));
  return out;
}
MSABI const uint8_t* s_matrix(const uint8_t* xf, uint8_t*, uint32_t joint) { return Matrix(0, xf, joint); }
MSABI int32_t s_jointOfSlot(const uint8_t* td, int32_t slot) { return JointOfSlot(0, td, slot); }
MSABI const uint8_t* s_record(const uint8_t* td, uint64_t idx, uint64_t) { return Record(0, td, uint8_t(idx)); }
MSABI uint32_t v_kind(const uint8_t* self) { return get<uint32_t>(self + 0x1f0); }

struct QueryEngine : rt::Engine {
  rt::PickGlobals globals;
  const rt::PickGlobals& Globals() override { return globals; }
  void TargetingTick(uint64_t object) override {
    const uint8_t* o = reinterpret_cast<const uint8_t*>(object);
    Log_(1, kTick, Id(o), 0);
    if (Ans(kTick, Id(o)) % 3 != 0) Log_(1, kTick2, Id(w.tick[1]));
  }
  uint64_t ComponentFromHandle(uint32_t h) override { return uint64_t(Component(1, h)); }
  uint64_t ActorFromHandle(uint32_t h) override { return uint64_t(ActorOf(1, h)); }
  uint64_t FindComponent(uint64_t a, uint32_t cls) override { return uint64_t(Find(1, reinterpret_cast<const uint8_t*>(a), cls)); }
  bool ComponentReadyA(uint64_t c, uint32_t n) override { return Ready(1, kReadyA, reinterpret_cast<const uint8_t*>(c), n); }
  bool ComponentActive(uint64_t c, bool flag) override {
    Log_(1, kActive, Id(reinterpret_cast<const uint8_t*>(c)), flag);
    return Ans(kActive, Id(reinterpret_cast<const uint8_t*>(c)), flag) % 3 != 0;
  }
  bool ComponentReadyB(uint64_t c, uint32_t n) override { return Ready(1, kReadyB, reinterpret_cast<const uint8_t*>(c), n); }
  bool ComponentReach(uint64_t c, const Vec3& from, float radius) override { return Reach(1, reinterpret_cast<const uint8_t*>(c), from, radius); }
  bool JointValid(uint64_t td, uint32_t j) override { return ::JointValid(1, reinterpret_cast<const uint8_t*>(td), j); }
  uint64_t LocationOf(uint64_t body, uint32_t j) override {
    const uint8_t* l = Location(1, reinterpret_cast<const uint8_t*>(body), j);
    return get<uint64_t>(w.entry[Id(l) - 400] + 8);
  }
  uint64_t ComponentQword(uint64_t c, uint32_t off) override { return get<uint64_t>(reinterpret_cast<const uint8_t*>(c) + off); }
  const uint8_t* ComponentData(uint64_t c, uint32_t off) override { return reinterpret_cast<const uint8_t*>(c) + off; }
  uint32_t ComponentWord(uint64_t c, uint32_t off) override { return get<uint32_t>(reinterpret_cast<const uint8_t*>(c) + off); }
  uint32_t ComponentFlagWords(uint64_t c) override { return get<uint32_t>(reinterpret_cast<const uint8_t*>(c) + 0x10c) | get<uint32_t>(reinterpret_cast<const uint8_t*>(c) + 0x108); }
  uint32_t LocationKind(uint64_t l) override { return get<uint32_t>(reinterpret_cast<const uint8_t*>(l) + 0x1f0); }
  int32_t JointOfSlot(uint64_t td, int32_t slot) override { return ::JointOfSlot(1, reinterpret_cast<const uint8_t*>(td), slot); }
  const uint8_t* JointRecord(uint64_t td, uint8_t idx) override { return Record(1, reinterpret_cast<const uint8_t*>(td), idx); }
  const uint8_t* JointMatrix(const uint8_t* xf, uint32_t joint) override { return Matrix(1, xf, joint); }
  const uint8_t* DefaultTransform() override { return reinterpret_cast<const uint8_t*>(w.base + 0xa019980); }
  const uint8_t* ActorTransform(uint64_t a) override { return reinterpret_cast<const uint8_t*>(get<uint64_t>(reinterpret_cast<const uint8_t*>(a))); }
  Vec3 ActorPosition(uint64_t a) override {
    const uint8_t* x = ActorTransform(a);
    return {get<float>(x + 0x30), get<float>(x + 0x34), get<float>(x + 0x38)};
  }
  Vec3 ActorBonePosition(uint64_t a, int32_t joint) override { return Bone(1, reinterpret_cast<const uint8_t*>(a), joint); }
};

float Real(Rng& r, float a, float b) { return r.chance(8) ? r.f(a, b, 60) : r.uni(a, b); }
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  w.base = o.exe.base;
  const std::pair<uint32_t, uint32_t> constants[] = {{0x99e7900, 0x3dcccccd}, {0x531efbc, 0x43340000}, {0x531efdc, 0xc2b40000}, {0x531efb8, 0x42b40000}, {0x530c2a0, 0x42652ee0},
                                                      {0x531efd8, 0xc2652ee0}, {0x5311d7c, 0x3f34fdf4}, {0x52f5cbc, 0xbf800000}, {0x52f5cb8, 0x3f800000}};
  const uint8_t* image = reinterpret_cast<const uint8_t*>(o.exe.base);
  for (auto [rva, bits] : constants)
    if (get<uint32_t>(image + rva) != bits) {
      std::fprintf(stderr, "constant at 0x%x is %08x, not %08x\n", rva, get<uint32_t>(image + rva), bits);
      return 2;
    }
  for (int k = 0; k < 4; ++k) w.locVtable[k] = 0;
  w.locVtable[1] = uint64_t(&v_kind);
  w.tickVtable[0x210 / 8] = uint64_t(&v_tick2);
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<void*>(o.ucrt.export_va("memset")));
  o.exe.patch_jump(0x115c120, (const void*)&s_tick);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_component);
  o.exe.patch_jump(0x28a8970, (const void*)&s_actorOf);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0xc37c20, (const void*)&s_readyA);
  o.exe.patch_jump(0xc370a0, (const void*)&s_active);
  o.exe.patch_jump(0xafe070, (const void*)&s_readyB);
  o.exe.patch_jump(0x160b270, (const void*)&s_reach);
  o.exe.patch_jump(0x36a8b30, (const void*)&s_jointValid);
  o.exe.patch_jump(0x3964480, (const void*)&s_location);
  o.exe.patch_jump(0x36b0b70, (const void*)&s_bone);
  o.exe.patch_jump(0x2b15fe0, (const void*)&s_matrix);
  o.exe.patch_jump(0x36a8880, (const void*)&s_jointOfSlot);
  o.exe.patch_jump(0x36a8730, (const void*)&s_record);
  const auto original = o.fn<MSABI void (*)(uint8_t*)>(0x10e6730);
  QueryEngine engine;
  Scene& scene = *new Scene;
  Tally t{"stage 5 query build 0x10e6730 / 0x10e8cf0"};
  long records = 0, withTypes = 0, bones = 0, collided = 0;
  for (long i = 0; i < n; ++i) {
    scene.Randomize(r, 4);
    uint8_t* p = scene.proc[0];
    w.seed = r.next();
    // ---- the fake world
    for (auto& c : w.comp) {
      for (size_t b = 0; b < sizeof c; b += 8) put<uint64_t>(c + b, r.next());
      put64(c + 0x10, w.actor[r.u(kActors)]);
      put64(c + 0x178, w.body[r.u(kBodies)]);
      put<uint32_t>(c + 0x1b0, r.u(8));
      c[0x1b2] = uint8_t(r.u(8));
      c[0x80] = uint8_t(r.chance(60));
      put<uint32_t>(c + 0x108, r.chance(50) ? 0 : uint32_t(r.next())), put<uint32_t>(c + 0x10c, r.chance(50) ? 0x800 : uint32_t(r.next()));
      put<uint32_t>(c + 0x48, r.chance(50) ? 0 : uint32_t(r.next()));
    }
    for (auto& a : w.actor) {
      for (size_t b = 0; b < sizeof a; b += 8) put<uint64_t>(a + b, r.next());
      put64(a, w.xf[r.u(kActors)]);
      put<uint16_t>(a + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
    }
    for (auto& x : w.xf) {
      for (size_t b = 0; b < sizeof x; b += 4) put<float>(x + b, r.f(-3, 3, 6));
      x[0x5f] = r.chance(85) ? 0 : uint8_t(r.u(3));
    }
    for (auto& b : w.body) {
      for (size_t o2 = 0; o2 < sizeof b; o2 += 8) put<uint64_t>(b + o2, r.next());
      put<uint32_t>(b + 0x58, r.chance(6) ? 40 + r.u(80) : r.u(7));  // now and then a body so large that the query list reaches its cap of 0xc0
    }
    for (int k = 0; k < kLocs; ++k) {
      uint8_t* l = w.loc[k];
      for (size_t b = 0; b < sizeof w.loc[k]; b += 8) put<uint64_t>(l + b, r.next());
      put<uint64_t>(l, uint64_t(w.locVtable));
      static const uint32_t kinds[] = {0x573d4889, 0x1e50cd41, 0xc165d0bf, 0x5e8a0b4f, 0x12345678};
      put<uint32_t>(l + 0x1f0, r.chance(90) ? kinds[r.u(4)] : kinds[4]);
      for (size_t o2 : {0xc, 0x10, 0x38, 0x3c, 0x40}) put<float>(l + o2, o2 == 0x10 ? (r.chance(40) ? 0.0f : Real(r, 0, 25)) : o2 == 0x3c ? Real(r, -120, 20) : o2 == 0x40 ? Real(r, -20, 120) : Real(r, 0, 200));
      put<uint32_t>(l + 0x14, __builtin_bit_cast(uint32_t, Real(r, -1, 2)));
      put<uint32_t>(l + 0x2c, r.u(16)), put<uint32_t>(l + 0x20, r.u(12));
      put<uint32_t>(l + 0x28, r.chance(30) ? uint32_t(int32_t(-1)) : r.u(12));
      put<uint32_t>(l + 0x54, r.chance(50) ? 0 : r.u(8));
      put64(w.entry[k] + 8, l);
    }
    for (auto& rec : w.record) {
      for (size_t b = 0; b < sizeof rec; b += 4) put<float>(rec + b, r.f(-2, 2, 6));
      put64(rec, r.chance(70) ? w.owner[r.u(kOwners)] : nullptr);
      rec[0xb1] = uint8_t(r.chance(40)), put<uint32_t>(rec + 0xa4, r.chance(50) ? 1 : r.u(3));
    }
    for (auto& ow : w.owner) {
      for (size_t b = 0; b < sizeof ow; b += 8) put<uint64_t>(ow + b, r.next());
      put64(ow, r.chance(80) ? w.xf[r.u(kActors)] : nullptr);
    }
    for (auto& m : w.mat)
      for (size_t b = 0; b < sizeof m; b += 4) put<float>(m + b, r.f(-2, 2, 6));
    for (auto& tk : w.tick) {
      for (size_t b = 0; b < sizeof tk; b += 8) put<uint64_t>(tk + b, r.next());
      put<uint64_t>(tk, uint64_t(w.tickVtable));
    }
    for (size_t b = 0; b < sizeof w.collider; b += 8) put<uint64_t>(w.collider + b, r.next());
    for (int k = 0; k < kSlots; ++k) {
      uint8_t* s = w.collider + 0x58 + size_t(k) * 0x568;
      put<uint32_t>(s + 8, r.chance(40) ? uint32_t(r.next()) | 0x40 : r.chance(50) ? 0x80 : uint32_t(r.next()));
      for (size_t o2 : {0x75, 0x95, 0xb5, 0xd5, 0x115, 0x135}) s[o2] = uint8_t(r.chance(50));
      put<uint64_t>(s + 0x140, r.chance(30) ? 0 : r.next()), put<uint64_t>(s + 0x250, r.chance(30) ? 0 : r.next());
      put<float>(s + 0x55c, r.chance(30) ? Real(r, 0, 0.1f) : Real(r, 0, 3));
    }
    for (size_t b = 0; b < sizeof w.aim; b += 4) put<float>(w.aim + b, r.f(0, 20, 6));
    for (size_t b = 0; b < sizeof w.cache; b += 8) put<uint64_t>(w.cache + b, r.next());
    put64(w.cache + 0x130, r.chance(92) ? w.collider : nullptr);
    put64(w.cache + 0xd0, r.chance(70) ? w.tick[0] : nullptr);
    // ---- the processor
    put64(p + 0x48, w.cache);
    put64(p + 0x10, w.hero);
    for (size_t b = 0; b < sizeof w.hero; b += 8) put<uint64_t>(w.hero + b, r.next());
    put64(w.hero, w.xf[r.u(kActors)]);
    put<uint8_t>(p + 0x7c, uint8_t(r.chance(10) ? r.u(9) : Scene::kCandidates));
    p[0x9fd8] = uint8_t(r.next()), p[0x9fd9] = uint8_t(r.next()), p[0x9fda] = uint8_t(r.next()), p[0x1000c] = uint8_t(r.next());
    put<uint32_t>(p + 0x9fc0, r.u(8));
    put<uint16_t>(p + 0xa194, r.chance(20) ? 0xffff : uint16_t(r.next()));
    put<float>(p + 0xa128, Real(r, 0, 12));
    put<float>(p + 0x9f24, r.f(-1, 1, 6));
    put<uint32_t>(p + 0xa0f4, r.u(3));
    put64(p + 0x9fd0, w.aim);
    for (size_t o2 : {0x10010, 0x10014, 0x10028}) put<float>(p + o2, r.chance(85) ? -1.0f : -r.uni(0.1f, 5));  // the invalid-score constants are negative (a value >= 0 would leave the point unwritten)
    for (int k = 0; k < Scene::kCandidates; ++k) {
      uint8_t* c = p + rt::off::kCandidates + size_t(k) * rt::kCandidateStride;
      for (size_t o2 : {0x8, 0xc, 0x10, 0x14, 0x18}) put<uint32_t>(c + o2, r.chance(15) ? 0 : r.u(kComps + 3));
      put<uint32_t>(c, 1 + r.u(kComps));  // the TargetData handle always resolves
      put<uint32_t>(c + 0x24, 1 + r.u(kActors));
      put<int16_t>(c + 0x28, int16_t(r.chance(20) ? -1 : r.u(kSlots)));
      put<uint16_t>(c + 0x2a, uint16_t(r.chance(15) ? 1 : r.next()));
      put<uint16_t>(c + 0x2c, uint16_t(r.chance(20) ? 0 : r.next()));
      put<uint16_t>(c + 0x2e, uint16_t(r.chance(40) ? r.next() : r.next() & ~8u));
      put<uint32_t>(c + 0x30, uint32_t(r.next()));
    }
    for (int j = 0; j < 0xc0; ++j) p[rt::off::kQueries + size_t(j) * rt::kQueryStride] = 0;
    put<uint8_t>(p + rt::off::kQueryCount, uint8_t(r.u(4)));
    {  // a named collider slot must hold the candidate's actor handle (the original dereferences the slot): candidates sharing a slot share the handle
      bool taken[kSlots] = {};
      for (int k = 0; k < Scene::kCandidates; ++k) {
        uint8_t* c = p + rt::off::kCandidates + size_t(k) * rt::kCandidateStride;
        const int idx = get<int16_t>(c + 0x28);
        if (idx < 0) continue;
        uint8_t* slotHandle = w.collider + size_t(idx) * 0x568 + 0x64;
        if (taken[idx])
          put<uint32_t>(c + 0x24, get<uint32_t>(slotHandle));
        else
          put<uint32_t>(slotHandle, get<uint32_t>(c + 0x24)), taken[idx] = true;
      }
    }
    std::memcpy(scene.proc[1], p, rt::kProcessorSize);
    w.log[0].clear(), w.log[1].clear();
    original(scene.proc[0]);
    rt::QueryStage(scene.proc[1], engine);
    ++t.cases, t.checks += 2;
    records += scene.proc[0][rt::off::kQueryCount];
    collided += get<uint64_t>(w.cache + 0x130) != 0;
    for (int k = 0; k < Scene::kCandidates; ++k) withTypes += get<uint16_t>(scene.proc[0] + rt::off::kCandidates + k * rt::kCandidateStride + 0x2c) != 0;
    if (std::memcmp(scene.proc[0], scene.proc[1], rt::kProcessorSize) || w.log[0].v != w.log[1].v) {
      ++t.bad;
      if (t.shown++ < 4) {
        std::fprintf(stderr, "case %ld\n", i);
        int budget = 12;
        DiffReport("proc", scene.proc[0], scene.proc[1], rt::kProcessorSize, &budget);
        if (w.log[0].v != w.log[1].v) {
          std::fprintf(stderr, "  call logs differ (%zu vs %zu bytes)\n", w.log[0].v.size(), w.log[1].v.size());
          size_t d = 0;
          while (d < w.log[0].v.size() && d < w.log[1].v.size() && w.log[0].v[d] == w.log[1].v[d]) ++d;
          static const int argc_[] = {0, 2, 1, 1, 2, 1, 2, 2, 2, 4, 2, 2, 2, 2, 2, 2};
          for (int side = 0; side < 2; ++side) {
            std::fprintf(stderr, "  %s:", side ? "port" : "orig");
            const auto& v = w.log[side].v;
            size_t at = 0;
            int shown = 0;
            while (at + 4 <= v.size() && shown < 40) {
              const uint32_t tag = get<uint32_t>(v.data() + at);
              if (tag == 0 || tag > kRecord) break;
              std::fprintf(stderr, " %u", tag);
              if (tag == kReach) at += 4 + 8 * 4, std::fprintf(stderr, ","), at += 4 + 8;
              else at += 4 + 8 * size_t(argc_[tag]);
              ++shown;
            }
            std::fprintf(stderr, "\n");
          }
          std::fprintf(stderr, "  first difference at byte %zu: orig", d);
          for (size_t k = d > 12 ? d - 12 : 0; k < d + 20 && k < w.log[0].v.size(); ++k) std::fprintf(stderr, " %02x", w.log[0].v[k]);
          std::fprintf(stderr, "\n  port");
          for (size_t k = d > 12 ? d - 12 : 0; k < d + 20 && k < w.log[1].v.size(); ++k) std::fprintf(stderr, " %02x", w.log[1].v[k]);
          std::fprintf(stderr, "\n");
        }
      }
    }
  }
  t.report();
  std::printf("  %ld query records, %ld candidates left with pick types, %ld cases with a collider\n", records, withTypes, collided);
  (void)bones;
  return t.bad ? 1 : 0;
}
