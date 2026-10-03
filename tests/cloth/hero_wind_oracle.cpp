// Oracle test of the hero's cloth wind (port/cloth/wind.cpp): HeroWindManager's update 0x11626d0 from Spider-Man2.exe
// against HeroWindUpdate, chained over random frames of random components (flags, direction, angular velocity,
// speed), actor matrices, mover velocities (zero, below and above 0.01, huge), surface normals, suit strengths and
// dt. The exe's RotateToward 0x3113520 and 0x3112d20 run; its reads of the world are stubs: the actor matrix
// 0x3967b0, the suit component 0x14b4380, the mover's vtable (GetVelocity +0x80, normal +0x88), the cloth component
// lookups 0x29bd860 / 0x29bea20 and 0x365e4d0, the sleep 0x29ba130 and the setter 0x2be0690, whose sources are kept.
// Each source must equal the port's but for +0x20 .. +0x27 and +0x32 .. +0x33 (the original's stack); component +0x50 .. +0x74 and the
// sleep must match. Needs the game files. Usage: cloth_hero_wind_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/cloth_wind.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::cloth;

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
  float uni(float a, float b) { return a + (b - a) * float(next() >> 40) * 0x1p-24f; }
  bool chance(int pct) { return int(next() % 100) < pct; }
  Vec3 unit() {
    for (;;) {
      Vec3 v{uni(-1, 1), uni(-1, 1), uni(-1, 1)};
      const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
      if (l > 0.1f && l <= 1) return {v.x / l, v.y / l, v.z / l};
    }
  }
};

alignas(16) uint8_t g_comp[0x78], g_actor[0x100], g_record[0x80], g_cache[0x100], g_mover[0x10], g_suit[0x2500],
    g_cloth[0x60];
void* g_moverVtable[0x20];
Mat4 g_world;
Vec3 g_velocity, g_normal;
uint32_t g_clothEntries;
uint8_t g_clothObjects[8][0x70];
std::vector<WindSource> g_sources;
int g_sleeps;

template <class T> void put(void* p, size_t off, T v) { std::memcpy(static_cast<uint8_t*>(p) + off, &v, sizeof v); }

MSABI void* s_world(void*, Mat4* out) {
  *out = g_world;
  return out;
}
MSABI void* s_suit(void*) { return g_suit; }
MSABI Vec3* s_velocity(void*, Vec3* out, bool platform) {
  if (platform) std::abort();
  *out = g_velocity;
  return out;
}
MSABI Vec3* s_normal(void*, Vec3* out) {
  *out = g_normal;
  return out;
}
MSABI void* s_findComponent(void*, void*) { return g_clothEntries ? g_cloth : nullptr; }
MSABI void* s_clothObject(void*, uint32_t i, uint32_t which) {
  return i < g_clothEntries && (i + which) % 3 ? g_clothObjects[2 * i + which] : nullptr;
}
MSABI void s_sleep(void*, uint32_t flag) {
  if (flag != 0x10) std::abort();
  g_sleeps++;
}
MSABI void s_setWind(void*, uint32_t, uint32_t slot, const WindSource* src) {
  if (slot != 0) std::abort();
  g_sources.push_back(*src);
}

std::span<const uint8_t> bytes(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"cloth_hero_wind_oracle"};
  Rng r(1);
  o.exe.patch_jump(0x3967b0, (const void*)&s_world);
  o.exe.patch_jump(0x14b4380, (const void*)&s_suit);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findComponent);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findComponent);
  o.exe.patch_jump(0x365e4d0, (const void*)&s_clothObject);
  o.exe.patch_jump(0x29ba130, (const void*)&s_sleep);
  o.exe.patch_jump(0x2be0690, (const void*)&s_setWind);
  auto o_update = o.fn<MSABI void (*)(void*, float)>(0x11626d0);
  g_moverVtable[0x80 / 8] = (void*)&s_velocity;
  g_moverVtable[0x88 / 8] = (void*)&s_normal;
  put(g_mover, 0, (void*)g_moverVtable);
  put(g_comp, 0x10, (void*)g_actor);
  put(g_comp, 0x48, (void*)g_cache);
  int frames = 0, winds = 0, sleeps = 0;
  for (int i = 0; i < n; ++i) {
    HeroWind w;
    w.dir = r.chance(90) ? r.unit() : Vec3{0, 0, 0};
    w.rest = r.unit();
    w.angVel = r.chance(30) ? 0.0f : r.uni(-10, 10);
    w.targetSpeed = r.uni(0, 40);
    w.speed = r.chance(20) ? 0.0f : r.chance(10) ? r.uni(0, 2e-4f) : r.uni(0, 60);
    w.flags = uint8_t(r.next() % 8);
    std::memcpy(g_comp + 0x50, &w, 0x25);
    put(g_actor, 0, r.chance(80) ? (void*)g_record : nullptr);
    g_record[0x5f] = r.chance(80) ? 0 : 1;
    put(g_record, 0x64, uint32_t(r.next()));
    put(g_actor, 0x88, uint16_t(r.next() % 2));
    g_clothEntries = r.chance(50) ? 0 : 1 + uint32_t(r.next() % 4);
    put(g_cloth, 0x4c, g_clothEntries);
    for (auto& c : g_clothObjects) put(c, 0x64, uint32_t(r.next()));
    const bool mover = r.chance(90), suit = r.chance(50);
    put(g_cache, 0xf8, mover ? (void*)g_mover : nullptr);
    put(g_cache, 0xc8, suit ? (void*)g_cache : nullptr);
    g_suit[0x24dd] = uint8_t(r.next());
    const float suitStrength = r.uni(0, 30);
    put(g_suit, 0x22d4, suitStrength);
    const float strength = suit && (g_suit[0x24dd] & 0x20) ? suitStrength : 10.0f;
    const int caseFrames = 1 + int(r.next() % 6);
    for (int f = 0; f < caseFrames; ++f, ++frames) {
      for (auto& row : g_world.r) row = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), 0.0f};
      g_world.r[3] = {r.uni(-500, 500), r.uni(-50, 300), r.uni(-500, 500), 1.0f};
      const int kind = int(r.next() % 7);
      const float scale = kind == 0 ? 0.0f : kind == 1 ? r.uni(0, 0.012f) : kind == 2 ? r.uni(1e3f, 1e6f) : r.uni(0, 40);
      const Vec3 u = r.unit();
      g_velocity = {u.x * scale, u.y * scale, u.z * scale};
      if (kind == 6) {
        const float edge[] = {0.01f, std::nextafter(0.01f, 0.0f), std::nextafter(0.01f, 1.0f)};
        g_velocity = {0, 0, 0};
        (&g_velocity.x)[r.next() % 3] = edge[r.next() % 3] * (r.chance(50) ? 1.0f : -1.0f);
      }
      g_normal = r.unit();
      const float dt = r.chance(10) ? 0.0f : r.chance(70) ? 1.0f / 30 : r.uni(0, 0.1f);
      g_sources.clear();
      g_sleeps = 0;
      o_update(g_comp, dt);
      HeroWindInput in{g_world, mover, g_velocity, g_normal, strength};
      bool sleep;
      const WindSource src = HeroWindUpdate(w, in, dt, &sleep);
      k.eq_bytes(bytes(&w, 0x25), bytes(g_comp + 0x50, 0x25), "component +0x50..+0x74", frames);
      k.eq_u32(sleep, uint32_t(g_sleeps), "sleep", frames);
      for (const WindSource& s : g_sources) {
        k.eq_bytes(bytes(&src, 0x20), bytes(&s, 0x20), "source +0..+0x1f", frames);
        k.eq_bytes(bytes(&src.a, 0xa), bytes(&s.a, 0xa), "source +0x28..+0x31", frames);
      }
      const uint32_t want = (g_record[0x5f] == 0 && *reinterpret_cast<void**>(g_actor) ? 1 : 0);
      uint32_t objects = 0;
      for (uint32_t e = 0; e < g_clothEntries; e++) objects += ((e + 0) % 3 != 0) + ((e + 1) % 3 != 0);
      k.eq_u32(uint32_t(g_sources.size()), want + objects, "setter calls", frames);
      winds += src.enabled;
      sleeps += sleep;
      std::memcpy(&w, g_comp + 0x50, 0x25);
    }
  }
  std::fprintf(stderr, "0x11626d0: %d components, %d frames, %d enabled sources, %d sleeps\n", n, frames, winds, sleeps);
  return k.report();
}
