// Oracle test of port/botstate/wall_trajectory.cpp: WallHitTrajectoryCheck's query 0x62c030, its stick tests 0x62bcb0 / 0x62ba30, the feature writer 0x62b210 and the
// helpers 0x62c820 / 0x62de60 from Spider-Man2.exe next to the ports on one random component image. The lookups 0x29bd860 / 0x29bea20 / 0x28a8970, the point test
// 0x6191d0, State_Dt 0x29ba820, Anim_JointMatrix 0x2b15fe0, Mat4_Mul 0x31151c0 and the CRT import behind 0x506fcb3 are logging stubs over the same answers; Atan2,
// FromYawNegPitch and Normalize are the original's own against the ported math. Compared: the returned value, the whole component image and the call logs.
// Usage: botstate_wall_trajectory_oracle <recordings> <testset> [cases] [seed] (the two paths are unused)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wall_trajectory.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2;

namespace {

struct Rng {
  uint64_t s;
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  uint32_t u(uint32_t n) { return uint32_t(next() % n); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * float(next() >> 40) * 0x1p-24f; }
  template <size_t N> float pick(const float (&v)[N]) { return v[u(N)]; }
  float odd() {  // now and then a value no gate expects
    switch (u(5)) {
      case 0: return __builtin_bit_cast(float, 0x7fc00000u);
      case 1: return INFINITY;
      case 2: return -INFINITY;
      case 3: return -0.0f;
      default: return 0.0f;
    }
  }
};
enum Call : uint32_t { kFind = 1, kJoint, kMul, kActor, kPoint, kDt, kAsin };
constexpr uint32_t kClasses[3] = {0xc22b320, 0xbe27550, 0xad98650};
constexpr size_t kSize = 0x748;

std::vector<uint32_t> g_log[2];
alignas(16) uint8_t g_c[2][kSize + 0x18], g_owner[0x100], g_obj[0x80], g_mover[0x700], g_hit[0x100], g_comp[2][0x400];
alignas(16) float g_mat[16];
struct World {
  bool actor, comp[2], refuse;
  float dt, upY;
} g;

void Put(int side, std::initializer_list<uint32_t> v) { g_log[side].insert(g_log[side].end(), v); }
uint32_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }
template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T Get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

const uint8_t* Find(int side, const uint8_t* actor, uint32_t cls) {
  for (uint32_t i = 0; i < 3; ++i)
    if (kClasses[i] == cls) {
      if (actor != (i == 0 ? g_owner : g_hit)) std::abort();
      Put(side, {kFind, i});
      return i == 0 ? g_mover : g.comp[i - 1] ? g_comp[i - 1] : nullptr;
    }
  std::abort();
}
MSABI const uint8_t* s_findFast(const uint8_t* p, const void* cls) { return Find(0, p - 0x80, uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base)); }
MSABI const uint8_t* s_findSlow(const uint8_t* p, const void* cls) { return Find(0, p - 0x58, uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base)); }
MSABI const float* s_joint(const uint8_t* obj, float*, uint32_t hash) {
  if (obj && obj != g_obj) std::abort();
  Put(0, {kJoint, obj != nullptr, hash});
  return g_mat;
}
MSABI float* s_mul(const float* a, float* out, const uint8_t* b) {
  if (a != g_mat || (b && b != g_obj)) std::abort();
  Put(0, {kMul});
  for (int i = 0; i < 16; ++i) out[i] = 0.25f * float(i);
  out[5] = g.upY;
  return out;
}
uint64_t Actor(int side, const uint8_t* handle) {
  Put(side, {kActor, Get<uint32_t>(handle, 0), Get<uint32_t>(handle, 4)});
  return g.actor ? uint64_t(g_hit) : 0;
}
MSABI uint64_t s_actor(const uint8_t* handle) { return Actor(0, handle); }
bool Point(int side, const uint8_t* p) {
  Put(side, {kPoint, Get<uint32_t>(p, 0), Get<uint32_t>(p, 4), Get<uint32_t>(p, 8)});
  return g.refuse;
}
MSABI uint8_t s_point(const uint8_t* p) { return Point(0, p); }
MSABI float s_dt(const uint8_t* c) {
  if (c != g_c[0]) std::abort();
  Put(0, {kDt});
  return g.dt;
}
float Asin(int side, float v) {
  Put(side, {kAsin, Bits(v)});
  return std::asin(v);
}
MSABI float s_asin(float v) { return Asin(0, v); }

struct PortEnv final : botstate::TrajectoryEnv {
  float Dt() override { return Put(1, {kDt}), g.dt; }
  uint64_t Actor(const uint8_t* handle) override { return ::Actor(1, handle); }
  const uint8_t* Component(uint64_t actor, uint32_t cls) override { return Find(1, reinterpret_cast<const uint8_t*>(actor), cls); }
  bool PointRefused(const uint8_t* p) override { return Point(1, p); }
  float Asin(float v) override { return ::Asin(1, v); }
  float MoverHeight() override { return Get<float>(Find(1, g_owner, kClasses[0]), 0x6e0); }
  float ActorY() override { return Get<float>(g_obj, 0x34); }
  float SideJointUpY() override {
    Put(1, {kJoint, g_obj[0x5f] == 0, 0x33e832a0u, kMul});
    return g.upY;
  }
};

constexpr float kNormalY[] = {-1.0f, -0.81f, -0.8f, -0.79f, -0.5f, -0.3f, -0.258f, -0.2f, 0.0f, 0.1f, 0.258f, 0.26f, 0.49f, 0.5f, 0.51f, 0.7f, 0.71f, 0.72f, 1.0f};
constexpr float kGap[] = {-0.5f, -0.26f, -0.25f, -0.2f, 0.0f, 0.1f, 0.24f, 0.25f, 0.26f, 0.32f, 0.33f, 0.34f, 0.6f, 1.49f, 1.5f, 1.51f, 2.5f};
constexpr float kUp[] = {0.0f, 0.3f, 0.49f, 0.5f, 0.51f, 0.74f, 0.75f, 0.76f, 1.0f, 1.09f, 1.1f, 1.11f, 1.19f, 1.2f, 1.21f, 1.24f, 1.25f, 1.26f, 1.5f, 1.99f, 2.0f, 2.01f, 2.6f};

// One block or probe record at `b`: a probe from around the bot along +dir, its hit and normal.
void Block(Rng& r, uint8_t* b, float ground, float base, bool flat) {
  for (size_t i = 0; i < 0x4c; ++i) b[i] = uint8_t(r.next());
  const float sx = r.uni(-3.0f, 3.0f), sz = r.uni(-3.0f, 3.0f), sy = ground + r.pick(kUp);
  const float ang = r.uni(0.0f, 6.2831f), len = r.chance(5) ? 0.0f : r.uni(0.5f, 6.0f);
  Set<float>(b, 4, sx), Set<float>(b, 8, sy), Set<float>(b, 0xc, sz);
  Set<float>(b, 0x10, sx + std::cos(ang) * len), Set<float>(b, 0x14, flat ? sy : sy - r.uni(0.0f, 3.0f)), Set<float>(b, 0x18, sz + std::sin(ang) * len);
  Set<float>(b, 0x1c, r.uni(-4.0f, 4.0f)), Set<float>(b, 0x20, ground + r.pick(kUp)), Set<float>(b, 0x24, r.uni(-4.0f, 4.0f));
  const float ny = r.pick(kNormalY), h = std::sqrt(std::fmax(0.0f, 1.0f - ny * ny)), na = r.uni(0.0f, 6.2831f);
  Set<float>(b, 0x28, std::cos(na) * h), Set<float>(b, 0x2c, ny), Set<float>(b, 0x30, std::sin(na) * h);
  b[0x34] = r.chance(70);
  Set<float>(b, 0x38, r.chance(10) ? r.pick(kGap) : r.uni(0.0f, 1.0f));
  Set<float>(b, 0x3c, base + r.pick(kGap));
  if (r.chance(2)) Set<float>(b, 4 * (1 + r.u(15)), r.odd());
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 3 ? std::atol(argv[3]) : 1000000;
  Rng r{argc > 4 ? std::strtoull(argv[4], nullptr, 0) : 1};
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x2b15fe0, (const void*)&s_joint);
  o.exe.patch_jump(0x31151c0, (const void*)&s_mul);
  o.exe.patch_jump(0x28a8970, (const void*)&s_actor);
  o.exe.patch_jump(0x6191d0, (const void*)&s_point);
  o.exe.patch_jump(0x29ba820, (const void*)&s_dt);
  *reinterpret_cast<uint64_t*>(o.exe.base + 0x529b8b0) = uint64_t(&s_asin);  // the import slot the thunk 0x506fcb3 jumps through
  const auto ground = o.fn<MSABI float (*)(uint8_t*, uint8_t*, uint8_t, float)>(0x62c820);
  const auto inTime = o.fn<MSABI uint8_t (*)(uint8_t*, float, float, float)>(0x62de60);
  const auto write = o.fn<MSABI void (*)(uint8_t*, uint8_t*, uint32_t, float)>(0x62b210);
  const auto low = o.fn<MSABI uint8_t (*)(uint8_t*, uint8_t*, uint32_t)>(0x62bcb0);
  const auto high = o.fn<MSABI uint8_t (*)(uint8_t*, uint8_t*, uint32_t)>(0x62ba30);
  const auto query = o.fn<MSABI const uint8_t* (*)(uint8_t*, uint32_t, uint8_t, float, float)>(0x62c030);
  PortEnv env;
  constexpr size_t kBlocks[5] = {0x48, 0x94, 0xe0, 0x12c, 0x178};
  long bad = 0, shown = 0, calls[6] = {}, found[8] = {}, none = 0, late = 0, lows = 0, highs = 0;
  for (long i = 0; i < n; ++i) {
    uint8_t* c = g_c[0];
    for (size_t k = 0; k < kSize; ++k) c[k] = uint8_t(r.next());
    for (auto& b : g_obj) b = uint8_t(r.next());
    for (auto& b : g_owner) b = uint8_t(r.next());
    for (auto& cm : g_comp)
      for (auto& b : cm) b = uint8_t(r.next());
    for (auto& b : g_hit) b = uint8_t(r.next());
    const float groundY = r.uni(-2.0f, 2.0f), base = r.uni(0.5f, 3.0f);
    Set<uint64_t>(c, 0x10, uint64_t(g_owner));
    Set<uint64_t>(g_owner, 0, uint64_t(g_obj));
    Set<uint16_t>(g_owner, 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
    Set<uint16_t>(g_hit, 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
    g_obj[0x5f] = r.chance(85) ? 0 : uint8_t(1 + r.u(255));
    Set<float>(g_obj, 0x34, groundY + r.uni(0.0f, 0.3f));
    Set<float>(g_mover, 0x6e0, r.uni(0.0f, 0.3f));
    Set<uint16_t>(g_comp[0], 0x3d6, r.chance(70) ? uint16_t(2 + r.u(5)) : uint16_t(r.u(9)));
    g_comp[1][0x4c] = r.chance(80) ? 0 : uint8_t(1 + r.u(255));
    for (size_t off : kBlocks) Block(r, c + off, groundY, base, true);
    const uint32_t count = r.chance(10) ? 0 : r.chance(85) ? 1 + r.u(16) : 16;
    Set<uint32_t>(c, 0x6c4, count);
    for (uint32_t k = 0; k < 16; ++k) Block(r, c + 0x1c4 + k * 0x4c, groundY, base, false);
    Set<float>(c, 0x6a8, r.uni(-9.0f, 9.0f)), Set<float>(c, 0x6ac, r.chance(20) ? r.pick(kGap) - 1.0f : r.uni(-3.0f, 6.0f)), Set<float>(c, 0x6b0, r.uni(-9.0f, 9.0f));
    if (r.chance(5)) Set<float>(c, 0x6a8, 0.0f), Set<float>(c, 0x6b0, 0.0f);
    Set<float>(c, 0x6bc, r.chance(50) ? 0.0f : r.uni(0.0f, 2.0f));
    c[0x6c8] = r.chance(95), c[0x6c9] = r.chance(50), c[0x700] = r.chance(50), c[0x701] = r.chance(50);
    Set<float>(c, 0x6cc, r.chance(20) ? r.pick(kGap) : r.uni(0.05f, 2.0f));
    for (size_t off : {0x6d0, 0x6d4, 0x6d8, 0x6dc, 0x6e0}) Set<float>(c, off, r.uni(0.0f, 1.0f));
    Set<float>(c, 0x6f4, groundY + r.pick(kUp)), Set<float>(c, 0x6e8, groundY + r.pick(kUp));
    Set<float>(c, 0x6fc, groundY);
    Set<float>(c, 0x704, r.pick(kUp)), Set<float>(c, 0x708, r.pick(kUp));
    if (r.chance(3)) Set<float>(c, r.chance(50) ? 0x6f4 : 0x704, r.odd());
    g = {r.chance(60), {r.chance(60), r.chance(60)}, r.chance(10), r.uni(0.0f, 0.1f), r.chance(50) ? r.uni(-1.0f, 1.0f) : 0.3f};
    std::memcpy(g_c[1], g_c[0], kSize);
    const int which = r.chance(60) ? 5 : int(r.u(5));
    const size_t blk = r.chance(50) ? kBlocks[r.u(5)] : 0x1c4 + r.u(16) * 0x4c;
    const uint32_t mask = r.chance(25) ? 0xe1 : r.chance(30) ? uint32_t(1u << r.u(8)) : uint32_t(r.next() & 0xff);
    const bool flag = r.chance(50), webbed = r.chance(50);
    const float extra = r.chance(60) ? 0.0f : r.uni(-1.0f, 1.0f), fa = r.uni(0.0f, 1.0f), fb = r.uni(0.0f, 0.2f), fc = r.chance(15) ? r.pick(kGap) : r.uni(0.05f, 2.0f);
    const float limit = r.chance(40) ? 0.258f : r.chance(50) ? 0.0f : r.pick(kNormalY), hi = r.pick(kUp), lo = r.pick(kUp);
    const uint32_t kind = r.u(9);
    uint64_t want = 0, got = 0;
    uint8_t f0 = 0xee, f1 = 0xee;
    bool pf = true;
    g_log[0].clear(), g_log[1].clear();
    ++calls[which];
    switch (which) {
      case 0:
        want = Bits(ground(g_c[0], g_c[0] + blk, flag, extra));
        got = Bits(botstate::TrajectoryGroundUnder(g_c[1], g_c[1] + blk, flag, extra));
        break;
      case 1:
        want = inTime(g_c[0], fa, fb, fc) != 0;
        got = botstate::TrajectoryInTime(g_c[1], fa, fb, fc, env);
        break;
      case 2:
        write(g_c[0], g_c[0] + blk, kind, limit);
        botstate::TrajectoryWriteFeature(g_c[1], g_c[1] + blk, kind, limit, env);
        break;
      case 3:
        want = low(g_c[0], &f0, mask) != 0;
        got = botstate::TrajectoryLowStick(g_c[1], &pf, env);
        f1 = pf, f0 = f0 != 0;
        lows += want;
        break;
      case 4:
        want = high(g_c[0], &f0, mask) != 0;
        got = botstate::TrajectoryHighStick(g_c[1], &pf, env);
        f1 = pf, f0 = f0 != 0;
        highs += want;
        break;
      default: {
        const uint8_t* a = query(g_c[0], mask, webbed, hi, lo);
        const uint8_t* b = botstate::TrajectoryQuery(g_c[1], mask, webbed, hi, lo, env);
        want = a ? uint64_t(a - g_c[0]) : 0, got = b ? uint64_t(b - g_c[1]) : 0;
        if (a) ++found[Get<uint32_t>(a, 0x34) & 7];
        else if (Get<uint32_t>(g_c[0], 0x740) != Get<uint32_t>(g_c[1], 0x740) || std::memcmp(g_c[0] + 0x70c, g_c[1] + 0x70c, 0x38)) ++none;
        else ++none;
        break;
      }
    }
    (void)late;
    Set<uint64_t>(g_c[1], 0x10, Get<uint64_t>(g_c[0], 0x10));
    if (want != got || f0 != f1 || std::memcmp(g_c[0], g_c[1], kSize) || g_log[0] != g_log[1]) {
      ++bad;
      if (shown++ < 6) {
        std::fprintf(stderr, "case %ld (function %d, mask %#x, block %#zx): orig %llx port %llx, flags %u %u\n", i, which, mask, blk, (unsigned long long)want, (unsigned long long)got, f0, f1);
        for (size_t k = 0; k < kSize; k += 4)
          if (std::memcmp(g_c[0] + k, g_c[1] + k, 4)) std::fprintf(stderr, "  +%#zx: orig %08x port %08x\n", k, Get<uint32_t>(g_c[0], k), Get<uint32_t>(g_c[1], k));
        for (int side = 0; side < 2; ++side) {
          std::fprintf(stderr, "  %s:", side ? "port" : "orig");
          for (uint32_t v : g_log[side]) std::fprintf(stderr, " %x", v);
          std::fprintf(stderr, "\n");
        }
      }
    }
  }
  std::printf("wall trajectory check 0x62c030 / 0x62bcb0 / 0x62ba30 / 0x62b210 / 0x62c820 / 0x62de60: %ld cases, %ld mismatches\n", n, bad);
  std::printf("  calls: ground %ld, in time %ld, feature %ld, low stick %ld (%ld pass), high stick %ld (%ld pass), query %ld\n", calls[0], calls[1], calls[2], calls[3], lows, calls[4], highs, calls[5]);
  std::printf("  the query's features by kind:");
  for (int k = 0; k < 8; ++k) std::printf(" %d: %ld", k, found[k]);
  std::printf("; none %ld\n", none);
  return bad ? 1 : 0;
}
