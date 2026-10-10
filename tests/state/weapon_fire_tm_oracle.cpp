// Oracle test of HTM +0x688 0x112d0b0 (TransitionWeapon), +0x690 0x112d2d0 (TransitionStationaryFire) and +0x698
// 0x112d360 (TransitionAirFire) (port/state/weapon_fire_tm.cpp, msm2/state_weapon_fire.h): the original from
// Spider-Man2.exe next to the port on random TM words, mover words, weapon answers and request results. The request
// data constructors (0x1371950 with TransitionData_InitBase, 0x12213b0 with JumpData_Ctor 0x12dec80), JumpData_SetDirection
// 0x12ded50, Normalize 0x38a3d0 and JumpData_SetType 0x12df2d0 run for real; the weapon manager calls (0x115c140,
// 0x115dd50, 0x115db00, 0x115e0e0, the manager's vf +0x108), the weapon lookups (0x3747290, 0x185a9b0, the weapon's vf
// +0x418), 0xfb9650, 0xf2fcf0, 0x1138d30, the TM virtuals (+0x70, +0x690, +0x698, +0x6a0) and the state machine's request are
// logging stubs. Compares results, call logs (with the requests' data bytes) and TM +0xb70.
// Usage: state_weapon_fire_tm_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_weapon_fire.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;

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
};
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e-4f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 11];
}
float pick(Rng& r, float lo, float hi) { return r.chance(4) ? ext(r) : r.uni(lo, hi); }

enum Call : uint32_t {
  kMode = 1, kReady, kVf108, kRequest, kStance, kSlot, kWeapon, kSlotObj, kVf70, kVf690, kVf698, kVf6a0, kDone, kAim,
  kGravity, kAssist,
};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t tm[0xc00] = {}, cache[0x300] = {}, tracker[0x800] = {}, owner[0x20] = {}, mgr[0x20] = {},
                      comp1f0[0x10] = {}, sm[0x20] = {}, mover[0x780] = {}, weapon[0x20] = {}, slotObj[0x80] = {},
                      reqData[0x40] = {};
  const void* smVt[0x20] = {};
  const void* tmVt[0x100] = {};
  const void* mgrVt[0x80] = {};
  const void* weaponVt[0x100] = {};
  // Answers
  int32_t mode;
  bool ready, vf108, reqResult, vf70, vf690, vf698, vf6a0, assist;
  uint32_t stance;
  uint64_t q;
  uint32_t handle, f74;
  bool weaponOk, slotOk;
  float aim[3];
  float gravity;
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T> void val(int who, T v) { put_bytes(who, &v, sizeof v); }
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T> T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
uint64_t img() { return ts::Oracle::get().exe.base; }
uint32_t rva(const void* p) { return uint32_t(uint64_t(p) - img()); }

// A request's data with the bytes the constructors leave to the stack cleared.
void logRequest(int who, uint32_t cls, const uint8_t* d, size_t n) {
  std::vector<uint8_t> b(d, d + n);
  for (size_t i = 0x1d; i < 0x21; i++) b[i] = 0;
  if (n == 0xb0) {
    b[0x23] = 0, b[0x93] = 0, b[0x9b] = 0, b[0x9a] &= 3;
  }
  val(who, kRequest), val(who, cls), put_bytes(who, b.data(), b.size());
}

// ---- the original's callees
MSABI int32_t s_mode(void* o) { return need(o == c.owner), val(1, kMode), c.mode; }
MSABI bool s_ready(void* m) { return need(m == c.mgr), val(1, kReady), c.ready; }
MSABI bool s_vf108(void* m) { return need(m == c.mgr), val(1, kVf108), c.vf108; }
MSABI bool s_request(void* sm, const void* cls, const uint8_t* d) {
  need(sm == c.sm);
  const uint32_t id = rva(cls);
  if (id == 0xb2523b0) {
    logRequest(1, id, d, 0x2f);
  } else if (id == 0xb2392e0) {
    logRequest(1, id, d, 0xb0);
  } else {
    need(d == c.reqData);
    val(1, kRequest), val(1, id);
  }
  return c.reqResult;
}
MSABI uint32_t s_stance(void* comp) { return need(comp == c.comp1f0), val(1, kStance), c.stance; }
MSABI void s_slot(void* m, uint64_t* q, uint32_t* h) {
  need(m == c.mgr);
  val(1, kSlot);
  *q = c.q;
  *h = c.handle;
}
MSABI void* s_weapon(void* o, uint32_t h) {
  need(o == c.owner);
  val(1, kWeapon), val(1, h);
  return c.weaponOk ? c.weapon : nullptr;
}
MSABI void* s_slotObj(void* w, uint32_t slot) {
  need(w == c.weapon);
  val(1, kSlotObj), val(1, slot);
  return c.slotOk ? c.slotObj : nullptr;
}
MSABI bool s_vf70(void* tm, uint32_t a, uint64_t b, uint64_t d, uint8_t e, uint32_t h1, uint32_t h2, uint32_t h3,
                  float f, uint8_t g, int32_t i, float j) {
  need(tm == c.tm);
  val(1, kVf70), val(1, a), val(1, uint32_t(b)), val(1, uint32_t(d)), val(1, e), val(1, h1), val(1, h2), val(1, h3);
  val(1, f), val(1, g), val(1, i), val(1, j);
  return c.vf70;
}
MSABI bool s_vf690(void* tm) { return need(tm == c.tm), val(1, kVf690), c.vf690; }
MSABI bool s_vf698(void* tm) { return need(tm == c.tm), val(1, kVf698), c.vf698; }
MSABI bool s_vf6a0(void* tm) { return need(tm == c.tm), val(1, kVf6a0), c.vf6a0; }
MSABI void s_done(void* m) { need(m == c.mgr), val(1, kDone); }
MSABI float* s_aim(void* w, float* out, uint32_t slot, const float* from) {
  need(w == c.weapon);
  val(1, kAim), val(1, slot), val(1, from[0]), val(1, from[1]), val(1, from[2]);
  out[0] = c.aim[0], out[1] = c.aim[1], out[2] = c.aim[2];
  return out;
}
MSABI float s_gravity(void*) { return val(1, kGravity), c.gravity; }
MSABI bool s_assist(void* tm) { return need(tm == c.tm), val(1, kAssist), c.assist; }

// ---- the port's env
struct Port final : WeaponTransitionEnv, StationaryRequestEnv, AirFireRequestEnv {
  bool TrackerBlocked() override { return c.tracker[0x770] & 2; }
  int32_t WeaponMode() override { return val(0, kMode), c.mode; }
  bool HasManager() override { return ld<uint64_t>(c.cache + 0xd8) != 0; }
  bool ManagerReady() override { return val(0, kReady), c.ready; }
  bool ManagerVf108() override { return val(0, kVf108), c.vf108; }
  bool RequestState(uint64_t cls, const uint8_t* d) override {
    need(d == c.reqData);
    val(0, kRequest), val(0, rva(reinterpret_cast<const void*>(cls)));
    return c.reqResult;
  }
  uint32_t Stance() override { return val(0, kStance), c.stance; }
  void SelectedSlot(uint32_t* slot, uint32_t* handle) override {
    val(0, kSlot);
    *slot = uint32_t(c.q);
    *handle = c.handle;
  }
  void SelectedSlot(uint64_t* q, uint32_t* handle) override {
    val(0, kSlot);
    *q = c.q;
    *handle = c.handle;
  }
  uint64_t WeaponOf(uint32_t h) override {
    val(0, kWeapon), val(0, h);
    return c.weaponOk ? uint64_t(c.weapon) : 0;
  }
  bool WeaponSlotF74(uint64_t, uint32_t slot, uint32_t* f74) override {
    val(0, kSlotObj), val(0, slot);
    if (!c.slotOk) return false;
    *f74 = ld<uint32_t>(c.slotObj + 0x74);
    return true;
  }
  bool TmVf70() override {
    val(0, kVf70), val(0, 2u), val(0, 0u), val(0, 0u), val(0, uint8_t(0)), val(0, 0xccf0abb4u), val(0, 0xbc424c14u),
        val(0, 0x6c5e4010u), val(0, 0.0f), val(0, uint8_t(0)), val(0, int32_t(0)), val(0, 0.0f);
    return c.vf70;
  }
  bool RequestStationaryFire() override { return val(0, kVf690), c.vf690; }
  bool RequestAirFire() override { return val(0, kVf698), c.vf698; }
  bool TmVf6a0() override { return val(0, kVf6a0), c.vf6a0; }
  void ManagerDone() override { val(0, kDone); }
  // StationaryRequestEnv
  bool Request(const StationaryFireData& d) override {
    logRequest(0, 0xb2523b0, reinterpret_cast<const uint8_t*>(&d), 0x2f);
    return c.reqResult;
  }
  // AirFireRequestEnv
  AirFireMover Mover() override {
    AirFireMover m;
    m.pos = ld<Vec3>(c.mover + 0x2d4);
    m.platDisp = ld<Vec3>(c.mover + 0x304);
    m.prevPos = ld<Vec3>(c.mover + 0x3c4);
    m.dt = ld<float>(c.mover + 0x44c);
    m.f6e0 = ld<float>(c.mover + 0x6e0);
    return m;
  }
  Vec3 WeaponAim(uint64_t, uint32_t slot, const Vec3& from) override {
    val(0, kAim), val(0, slot), val(0, from.x), val(0, from.y), val(0, from.z);
    return {c.aim[0], c.aim[1], c.aim[2]};
  }
  float JumpGravity() override { return val(0, kGravity), c.gravity; }
  bool AssistMode() override { return val(0, kAssist), c.assist; }
  bool Request(const AirFireData& d) override {
    logRequest(0, 0xb2392e0, d.raw, 0xb0);
    return c.reqResult;
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_weapon_fire_tm_oracle"};
  Rng r(21);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x115c140, (const void*)&s_mode},   {0x115dd50, (const void*)&s_ready}, {0xfb9650, (const void*)&s_stance},
      {0x115db00, (const void*)&s_slot},   {0x115e0e0, (const void*)&s_done},  {0x3747290, (const void*)&s_weapon},
      {0x185a9b0, (const void*)&s_slotObj}, {0xf2fcf0, (const void*)&s_gravity}, {0x1138d30, (const void*)&s_assist},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.smVt[0x50 / 8] = (const void*)&s_request;
  c.tmVt[0x70 / 8] = (const void*)&s_vf70;
  c.tmVt[0x690 / 8] = (const void*)&s_vf690;
  c.tmVt[0x698 / 8] = (const void*)&s_vf698;
  c.tmVt[0x6a0 / 8] = (const void*)&s_vf6a0;
  c.mgrVt[0x108 / 8] = (const void*)&s_vf108;
  c.weaponVt[0x418 / 8] = (const void*)&s_aim;
  put64(c.tm, c.tmVt);
  put64(c.sm, c.smVt);
  put64(c.mgr, c.mgrVt);
  put64(c.weapon, c.weaponVt);
  put64(c.tm + 0x50, c.sm);
  put64(c.tm + 0x10, c.owner);  // the actor (opaque)
  put64(c.tm + 0x658, c.cache);
  put64(c.cache + 0x250, c.tracker);
  put64(c.cache + 0xd0, c.owner);
  put64(c.cache + 0x1f0, c.comp1f0);
  put64(c.cache + 0xf8, c.mover);

  uint32_t& frame = o.exe.ref<uint32_t>(0xc10e708);
  const uint32_t kAirId = o.exe.ref<uint32_t>(0xb23935c) = 0x1111aaaa;
  const uint32_t kStatId = o.exe.ref<uint32_t>(0xb25242c) = 0x2222bbbb;
  auto o_tm = o.fn<MSABI bool (*)(void*, uint32_t, uint64_t, const void*)>(0x112d0b0);
  auto o_stat = o.fn<MSABI bool (*)(void*)>(0x112d2d0);
  auto o_air = o.fn<MSABI bool (*)(void*)>(0x112d360);
  static const uint32_t kStances[] = {kStanceAir, kStanceStationary, kStanceBeam, 0x12345678, 0};
  Port port;
  int taken[3] = {}, requests[3] = {}, skips = 0, hits[3] = {};
  for (int i = 0; i < n; ++i) {
    const int fn = i % 3;
    // fake world
    c.tracker[0x770] = r.chance(8) ? 2 : uint8_t(r.next() & ~2u);
    put64(c.cache + 0xd8, r.chance(90) ? c.mgr : nullptr);
    frame = uint32_t(r.next());
    put<uint32_t>(c.tm + 0xb70, uint32_t(r.next()));
    c.tm[0x801] = r.chance(20) ? 0x10 : uint8_t(r.next() & ~0x10u);
    for (int w = 0; w < 3; w++) {
      put<float>(c.tm + 0x710 + 4 * w, pick(r, -50, 50));
      put<float>(c.mover + 0x2d4 + 4 * w, pick(r, -50, 50));
      put<float>(c.mover + 0x304 + 4 * w, pick(r, -1, 1));
      put<float>(c.mover + 0x3c4 + 4 * w, pick(r, -50, 50));
      c.aim[w] = pick(r, -3, 3);
    }
    put<float>(c.mover + 0x44c, r.chance(10) ? ext(r) : r.uni(0.0f, 0.05f));
    put<float>(c.mover + 0x6e0, r.chance(30) ? 0.5f : pick(r, 0, 1));
    if (r.chance(30)) {  // the hero stood still
      for (int w = 0; w < 3; w++) put<float>(c.mover + 0x3c4 + 4 * w, ld<float>(c.mover + 0x2d4 + 4 * w) - ld<float>(c.mover + 0x304 + 4 * w));
    }
    c.mode = r.chance(70) ? 3 : int32_t(r.next() % 5);
    c.ready = r.chance(85), c.vf108 = r.chance(85), c.reqResult = r.chance(60);
    c.vf70 = r.chance(40), c.vf690 = r.chance(60), c.vf698 = r.chance(60), c.vf6a0 = r.chance(60), c.assist = r.chance(50);
    c.stance = kStances[r.next() % 5];
    c.q = uint64_t(r.chance(30) ? 0 : 1 + r.next() % 9) << 32 | (r.next() % 8);
    c.handle = uint32_t(r.next());
    c.weaponOk = r.chance(85), c.slotOk = r.chance(85);
    put<uint32_t>(c.slotObj + 0x74, r.chance(70) ? 0 : uint32_t(r.next()));
    c.gravity = pick(r, -50, 0);
    put<uint64_t>(c.reqData, r.next());
    for (auto& l : c.log) l.clear();

    if (fn == 0) {
      const uint32_t flags = uint32_t(r.next() % 4);
      const uint64_t cls = r.chance(30) ? 0xb237840 + (r.next() % 3) * 0x10 : 0;
      const uint8_t* data = r.chance(35) ? c.reqData : nullptr;
      const uint32_t b70 = ld<uint32_t>(c.tm + 0xb70);
      const bool want = o_tm(c.tm, flags, cls ? img() + cls : 0, data);
      const uint32_t wantB70 = ld<uint32_t>(c.tm + 0xb70);
      (void)b70;
      WeaponTmWords w{b70};
      bool got = TransitionWeapon(w, frame, flags, cls ? img() + cls : 0, data, port);
      k.eq_u32(got, want, "0x112d0b0 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x112d0b0 calls", i);
      k.eq_u32(w.fb70, wantB70, "0x112d0b0 TM +0xb70", i);
      taken[0] += want;
      requests[0] += c.log[1].size() >= 8 && ld<uint32_t>(&c.log[1][0]) == kMode;
      for (size_t q = 0; q + 4 <= c.log[1].size(); q++) skips += ld<uint32_t>(&c.log[1][q]) == kVf70;
    } else if (fn == 1) {
      const bool want = o_stat(c.tm);
      Port env;
      const bool got = TransitionStationaryFire(kStatId, env);
      k.eq_u32(got, want, "0x112d2d0 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x112d2d0 calls", i);
      taken[1] += want;
    } else {
      const bool want = o_air(c.tm);
      Port env;
      const bool got = TransitionAirFire(c.tm[0x801], ld<Vec3>(c.tm + 0x710), kAirId, env);
      k.eq_u32(got, want, "0x112d360 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x112d360 calls", i);
      taken[2] += want;
    }
  }
  (void)hits;
  (void)requests;
  std::fprintf(stderr,
               "%d cases (a third each): 0x112d0b0 %d true, %d TM +0x70 calls; 0x112d2d0 %d requests true; 0x112d360 %d "
               "requests true\n",
               n, taken[0], skips, taken[1], taken[2]);
  return k.report();
}
