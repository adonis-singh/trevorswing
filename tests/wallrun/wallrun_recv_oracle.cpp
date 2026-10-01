// Oracle test of the wall run message receiver HeroStateWallRunMove vf15 0x141fd10 (port/wallrun/receive.cpp):
// the original from Spider-Man2.exe with 0x1413b90 running for real, the message lookups 0x3093b20 / 0x35051c0
// answered from Motion's message and its engine calls patched to logging stubs, against the port with
// WallRunRemoteCalls logging the same way, on random states and messages. Compares the state and the call logs.
// Needs the game files. Usage: wallrun_recv_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>

#include "msm2/wallrun.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;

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
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float any(float range) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return std::nanf("");
      case 3: return 1e30f;
      case 4: return 1e-41f;
      default: return uni(-range, range);
    }
  }
};

enum RCall : uint32_t { kAnim, kPos, kVol, kVolFaces, kMove };

struct RCtx {
  const uint8_t* base = nullptr;
  std::vector<uint8_t> log[2];
  bool vol = false, faces = false;
  WallRunMessage m{};
  alignas(16) uint8_t desc[0x20] = {}, actor[0x10] = {}, cache[0x100] = {}, mover[0x10] = {}, comp[0x50] = {},
                      vol_obj[0x10] = {};
  alignas(16) Vec3 pos{};
  // Index bytes 0x3093b20 returns, in the order of kHashes.
  uint8_t idx[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
  // Bytes Anim writes into the state (the same on both sides).
  uint8_t anim_bytes[0x18] = {};
} rc;

constexpr uint32_t kHashes[] = {0xcb86ef8f, 0x7786b7be, 0x3b88625d, 0x8c21510c, 0xbcb74ebf,
                                0xfaf1bd0,  0x557ddd2b, 0xc6d5613e, 0xb37847ee};

std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }
void need(bool ok) {
  if (!ok) std::abort();
}
void r_put(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  rc.log[who].insert(rc.log[who].end(), b, b + n);
}
template <class T>
void r_val(int who, T v) {
  r_put(who, &v, sizeof v);
}
void r_call(int who, RCall c) { r_val(who, uint32_t(c)); }

void log_anim(int who, WallRunRemote& r) {
  r_call(who, kAnim), r_put(who, &r, sizeof r);
  std::memcpy(reinterpret_cast<uint8_t*>(&r) + 0x1d8, rc.anim_bytes, sizeof rc.anim_bytes);
}

struct RPort final : WallRunRemoteCalls {
  uint32_t f48 = 0;
  void SetF21c(uint8_t v) override { f48 = v; }
  void Anim(WallRunRemote& r) override { log_anim(0, r); }
  bool HasVolume() override { return r_call(0, kPos), r_call(0, kVol), rc.vol; }
  bool VolumeFacesWall() override { return r_call(0, kVolFaces), rc.faces; }
  void MoverMove(const Vec3& disp, const Vec3& facing) override {
    r_call(0, kMove), r_val(0, disp), r_val(0, facing), r_val(0, uint8_t(1)), r_val(0, uint8_t(0));
  }
};

// The original's side.
MSABI const uint8_t* s_find(const uint8_t* table, uint32_t hash) {
  need(table == rc.desc + 0x10);
  for (int i = 0; i < 9; ++i)
    if (kHashes[i] == hash) return i == 8 && !rc.m.turned ? nullptr : &rc.idx[i];
  return nullptr;
}
MSABI bool s_read(void* msg, uint8_t i, void* dst, uint32_t size) {
  need(*static_cast<void**>(msg) == rc.desc && i < 9);
  const WallRunMessage& m = rc.m;
  const void* src[] = {&m.disp, &m.f21c, &m.normal, &m.vel_dir, &m.side_left, &m.anim_hash, &m.f1f6, &m.f1f0, &m.facing};
  const uint32_t n[] = {12, 1, 12, 12, 4, 4, 1, 4, 12};
  need(size == n[i]);
  std::memcpy(dst, src[i], size);
  return true;
}
MSABI void* s_comp(void* actor, const void* cls, uint32_t z) {
  need(actor == rc.actor && uint32_t((const uint8_t*)cls - rc.base) == 0xc21b590 && z == 0);
  return rc.comp;
}
MSABI void s_anim(WallRunRemote* r) { log_anim(1, *r); }
MSABI const Vec3* s_pos(void*) { return r_call(1, kPos), &rc.pos; }
MSABI void* s_vol(const Vec3* p) { return need(p == &rc.pos), r_call(1, kVol), rc.vol ? rc.vol_obj : nullptr; }
MSABI bool s_vol_faces(void* v) { return need(v == rc.vol_obj), r_call(1, kVolFaces), rc.faces; }
MSABI void s_move(void* mover, const Vec3* disp, const Vec3* facing, uint8_t a, uint8_t b) {
  need(mover == rc.mover);
  r_call(1, kMove), r_val(1, *disp), r_val(1, *facing), r_val(1, a), r_val(1, b);
}

template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }
Vec3 any3(Rng& r, float range) { return {r.any(range), r.any(range), r.any(range)}; }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_recv_oracle"};
  Rng r(1);
  rc.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x3093b20, (const void*)&s_find}, {0x35051c0, (const void*)&s_read}, {0x28a42c0, (const void*)&s_comp},
      {0x1420730, (const void*)&s_anim}, {0x29ba760, (const void*)&s_pos},  {0x145e650, (const void*)&s_vol},
      {0x145e5e0, (const void*)&s_vol_faces}, {0x35145b0, (const void*)&s_move},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  auto o_recv = o.fn<MSABI void (*)(void*, void*)>(0x141fd10);
  put(rc.cache + 0xf8, (uint64_t)rc.mover);
  void* msg = rc.desc;

  int n_turned = 0, n_vol = 0, n_keep_side = 0;
  for (int i = 0; i < n; ++i) {
    alignas(16) WallRunRemote a, b;
    for (size_t j = 0; j < sizeof a; ++j) reinterpret_cast<uint8_t*>(&a)[j] = uint8_t(r.next());
    a.actor = (uint64_t)rc.actor;
    a.cache = (uint64_t)rc.cache;
    for (auto& row : a.frame.r) {
      const Vec3 v = r.chance(90) ? unit(r) : any3(r, 2);
      row = {v.x, v.y, v.z, r.any(1)};
    }
    for (auto& x : rc.anim_bytes) x = uint8_t(r.next());
    b = a;

    WallRunMessage& m = rc.m;
    m.disp = r.chance(90) ? unit(r) * r.uni(0, 0.5f) : any3(r, 10);
    m.f21c = uint8_t(r.next() % 3);
    const Vec3 nrm = Norm({r.uni(-1, 1), r.chance(70) ? 0.0f : r.uni(-0.3f, 0.3f), r.uni(-1, 1)});
    m.normal = r.chance(95) ? nrm : any3(r, 1);
    m.vel_dir = r.chance(95) ? Norm(Vec3{-nrm.z, r.uni(-1, 1), nrm.x}) : any3(r, 1);
    m.side_left = r.chance(70) ? uint32_t(r.next() % 2) : uint32_t(r.next());
    m.anim_hash = r.chance(50) ? 0x3397cc6au : uint32_t(r.next());
    m.f1f6 = uint8_t(r.next() % 2);
    const float rate = r.chance(50) ? 0.0f : r.any(2);
    std::memcpy(&m.f1f0, &rate, 4);
    m.turned = r.chance(40);
    m.facing = r.chance(95) ? unit(r) : any3(r, 1);
    rc.vol = r.chance(30), rc.faces = r.chance(50);
    n_turned += m.turned, n_vol += !m.turned && rc.vol && rc.faces, n_keep_side += int32_t(m.side_left) < 0;
    rc.comp[0x48] = 0xcc;

    for (int who = 0; who < 2; ++who) rc.log[who].clear();
    static RPort port;
    o_recv(&a, &msg);
    uint32_t f48;
    std::memcpy(&f48, rc.comp + 0x48, 4);
    Receive(b, m, port);
    k.eq_u32(f48, m.f21c, "0x141fd10 component +0x48", i);
    k.eq_u32(port.f48, m.f21c, "port component +0x48", i);
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x141fd10 state", i);
    k.eq_bytes(rc.log[0], rc.log[1], "0x141fd10 calls", i);
  }
  std::fprintf(stderr, "0x141fd10: %d with facing, %d volume facings, %d negative sides\n", n_turned, n_vol,
               n_keep_side);
  return k.report();
}
