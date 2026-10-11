// Oracle tests of BotStateWallStuck (port/botstate/wall_stuck.cpp, msm2/wall_stuck.h): the original functions from Spider-Man2.exe beside the port on random state objects, actors and callee answers.
// Done so far: the joint matrix 0x8970c0, the plane 0x8971c0, the directions 0x8960f0. The entity resolves 0x34d2d20 / 0x28a8970 are logging stubs; Mat4_Mul 0x31151c0 runs real. Compares the call logs and the state bytes.
// Needs the game files. Usage: botstate_wall_oracle <recordings> <test set> [cases]
#include <bit>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wall_stuck.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::botstate;
#define MSABI __attribute__((ms_abi))

namespace {
struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
};
float bits(uint32_t b) { return std::bit_cast<float>(b); }
float pick(Rng& r) {
  static const uint32_t k[] = {0x0, 0x80000000, 0x3f800000, 0xbf800000, 0x7f800000, 0xff800000, 0x7fc00000, 0x7fc00001, 0xffc00002, 0x7f7fffff, 0x1, 0x3c23d70a, 0x38d1b717};
  switch (r.next() % 5) {
    case 0: return bits(k[r.next() % (sizeof k / sizeof *k)]);
    case 1: return r.uni(-1e-3f, 1e-3f);
    case 2: return r.uni(-2.0f, 2.0f);
    default: return r.uni(-100.0f, 100.0f);
  }
}
enum Call : uint32_t { kResolveEntity = 1, kResolve32 };
struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t s[0x1e0] = {}, actor[0x100] = {}, obj[0x400] = {}, skeleton[0x200] = {}, table[0x20] = {}, joints[64 * 8] = {}, other[0x100] = {};
  bool hasEntity, hasActor32;
} c;
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
template <class T> T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
void fillRandom(Rng& r, uint8_t* p, size_t n) {
  for (size_t off = 0; off + 8 <= n; off += 8) put<uint64_t>(p + off, r.next());
}
const uint8_t* aEntity(int who, const void* h) {
  val(who, kResolveEntity), val(who, ld<uint64_t>(static_cast<const uint8_t*>(h)));
  return c.hasEntity ? c.actor : nullptr;
}
const uint8_t* aActor32(int who, const void* h) {
  val(who, kResolve32), val(who, ld<uint32_t>(static_cast<const uint8_t*>(h)));
  return c.hasActor32 ? c.actor : nullptr;
}
MSABI void* s_entity(void* h, uint64_t) { return const_cast<uint8_t*>(aEntity(1, h)); }
MSABI void* s_actor32(void* h) { return const_cast<uint8_t*>(aActor32(1, h)); }
struct Port final : WallEnv {
  const uint8_t* ResolveEntity(const uint64_t* h) override { return aEntity(0, h); }
  const uint8_t* ResolveActor32(const uint32_t* h) override { return aActor32(0, h); }
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"botstate_wall_oracle"};
  Rng r(7);
  const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  std::memcpy(&o.exe.ref<uint8_t>(0xa019980), identity, sizeof identity);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_entity);
  o.exe.patch_jump(0x28a8970, (const void*)&s_actor32);
  auto o_matrix = o.fn<MSABI void (*)(void*)>(0x8970c0);
  auto o_plane = o.fn<MSABI void (*)(void*)>(0x8971c0);
  auto o_dirs = o.fn<MSABI void (*)(void*, void*, void*)>(0x8960f0);
  static Port port;
  put<void*>(c.actor, c.obj);
  put<void*>(c.obj + 0x80, c.skeleton);
  put<void*>(c.obj + 0xd8, c.joints);
  put<void*>(c.skeleton + 0x138, c.table);
  for (int i = 0; i < n; ++i) {
    for (auto& l : c.log) l.clear();
    fillRandom(r, c.s, sizeof c.s);
    fillRandom(r, c.obj + 0x100, 0x300);
    fillRandom(r, c.joints, sizeof c.joints);
    for (int q = 0; q < 16; ++q) put<float>(c.obj + 4 * q, r.chance(20) ? pick(r) : r.uni(-3.0f, 3.0f));
    for (auto* m : {c.joints}) for (int q = 0; q < 128; ++q) put<float>(m + 4 * q, r.chance(15) ? pick(r) : r.uni(-3.0f, 3.0f));
    c.obj[0x5f] = r.chance(80) ? 0 : uint8_t(r.next());
    put<uint16_t>(c.table + 2, uint16_t(r.next() % 8));
    put<void*>(c.actor, r.chance(90) ? c.obj : nullptr);
    put<void*>(c.skeleton + 0x138, r.chance(90) ? c.table : nullptr);
    c.hasEntity = r.chance(75), c.hasActor32 = r.chance(75);
    if (r.chance(25)) put<uint64_t>(c.s + 0x9c, 0);
    put<int16_t>(c.s + 0xd4, r.chance(30) ? int16_t(-1 - int(r.next() % 3)) : int16_t(r.next() % 10));
    for (uint32_t off : {0xb0u, 0xb4u, 0xb8u, 0xbcu, 0xc0u, 0xc4u, 0xc8u, 0xccu, 0xd0u}) put<float>(c.s + off, r.chance(20) ? pick(r) : r.uni(-50.0f, 50.0f));
    if (r.chance(10)) for (uint32_t off : {0xbcu, 0xc0u, 0xc4u}) put<float>(c.s + off, r.uni(-1e-6f, 1e-6f));
    for (uint32_t off = 0x154; off < 0x194; off += 4) put<float>(c.s + off, r.chance(20) ? pick(r) : r.uni(-3.0f, 3.0f));
    put<uint32_t>(c.s + 0xdc, r.chance(30) ? 8 : uint32_t(5 + r.next() % 5));
    put<uint32_t>(c.s + 0x1bc, r.chance(30) ? 0x3444af63u : r.chance(40) ? 0xfc9d388bu : uint32_t(r.next()));
    uint8_t pristine[sizeof c.s];
    std::memcpy(pristine, c.s, sizeof pristine);
    auto* ws = reinterpret_cast<WallStuck*>(c.s);
    const auto run = [&](const char* what, auto&& original, auto&& portCall) {
      std::memcpy(c.s, pristine, sizeof pristine);
      for (auto& l : c.log) l.clear();
      original();
      uint8_t want[sizeof c.s];
      std::memcpy(want, c.s, sizeof want);
      std::memcpy(c.s, pristine, sizeof pristine);
      portCall();
      k.eq_bytes(c.log[0], c.log[1], what, i);
      k.eq_bytes({c.s, sizeof c.s}, {want, sizeof want}, what, i);
    };
    run("0x8970c0 (joint matrix: calls, state)", [&] { o_matrix(c.s); }, [&] { UpdateJointMatrix(*ws, port); });
    run("0x8971c0 (plane: state)", [&] { o_plane(c.s); }, [&] { TransformPlane(*ws); });
    {
      Vec3 a1{}, a2{}, b1{}, b2{};
      alignas(16) uint8_t out1[16] = {}, out2[16] = {};
      std::memcpy(c.s, pristine, sizeof pristine);
      o_dirs(c.s, out1, out2);
      std::memcpy(&a1, out1, 12), std::memcpy(&a2, out2, 12);
      Directions(*ws, b1, b2);
      k.eq_bytes({reinterpret_cast<uint8_t*>(&a1), 12}, {reinterpret_cast<uint8_t*>(&b1), 12}, "0x8960f0 out1", i);
      k.eq_bytes({reinterpret_cast<uint8_t*>(&a2), 12}, {reinterpret_cast<uint8_t*>(&b2), 12}, "0x8960f0 out2", i);
    }
  }
  std::fprintf(stderr, "%d cases\n", n);
  return k.report();
}
