// Oracle test of HTM +0x168 0x1108c30's HeroStateMeleeAir request (port/state/melee_air.cpp MeleeAirRequest) for
// moves whose HeroStateType is WAMHeroStateType_Air and without targets: the original from Spider-Man2.exe with
// JumpData_Ctor 0x12dec80, the MeleeAir data constructor 0x1243f30, JumpData_SetDirection 0x12ded50, JumpData_SetType
// 0x12df2d0, Normalize, LinearStep and 0x107ddc0 running for real and the WAM move lookup 0xfbe2c0, 0xf1f570,
// 0xfb9650 and the state machine request patched to logging stubs, on random TM words, moves, HeroStateTypes, configs
// and movers. Compares the result, the requested data (0xbb bytes; JumpData_Ctor's unwritten bytes masked), the move
// direction, TM +0xb60 and [cache+0x1f0] +0x128. Needs the game files.
// Usage: state_melee_air_request_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_melee_air.h"
#include "oracle.h"
#include "recording.h"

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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float pick(Rng& r, float lo, float hi) { return r.chance(4) ? ext(r) : r.uni(lo, hi); }
Vec3 vec(Rng& r, float m) { return {pick(r, -m, m), pick(r, -m, m), pick(r, -m, m)}; }
Vec3 unitXZ(Rng& r) { return Norm({r.uni(-1, 1), 0.0f, r.uni(-1, 1)}); }

enum Call : uint32_t { kBusy = 1, kStance, kRequest };

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t tm[0xc00] = {}, cache[0x300] = {}, mover[0x780] = {}, comp1f0[0x200] = {}, comp80[0x80] = {},
                      holder[0x600] = {}, cfg[0x800] = {}, move[0x200] = {}, action[0x300] = {}, hstObj[0x80] = {},
                      sm[0x20] = {}, busyObj[0x10] = {};
  const void* smVt[0x20] = {};
  const void* hstVt[0x20] = {};
  bool busy = false, reqResult = true;
  uint32_t stance = 0;
  uint8_t data[0xc0] = {};
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) { val(who, uint32_t(k)); }
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}

MSABI void* s_move(const void* q) { return const_cast<uint8_t*>(c.move); }
MSABI void* s_busy(void* o) {
  need(o == c.busyObj);
  call(1, kBusy);
  return c.busy ? c.busyObj : nullptr;
}
MSABI uint32_t s_stance(void* comp) {
  need(comp == c.comp1f0);
  call(1, kStance);
  return c.stance;
}
MSABI bool s_request(void* sm, uint64_t cls, const uint8_t* data) {
  need(sm == c.sm);
  call(1, kRequest);
  std::memcpy(c.data, data, 0xbb);
  return c.reqResult;
}
MSABI uint32_t s_hstClass(void*) { return 0xa8b625e1; }
MSABI bool s_hstIsA(void*, uint32_t h) { return h == 0xa8b625e1; }

struct Port final : MeleeAirRequestCalls {
  uint8_t data[0xc0] = {};
  bool Busy() override {
    call(0, kBusy);
    return c.busy;
  }
  uint32_t Stance() override {
    call(0, kStance);
    return c.stance;
  }
  const float* KeepConfig() override { return reinterpret_cast<const float*>(c.cfg + 0x780); }
  bool Request(const MeleeAirData& d) override {
    call(0, kRequest);
    std::memcpy(data, &d, 0xbb);
    return c.reqResult;
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_melee_air_request_oracle"};
  Rng r(1);

  o.exe.patch_jump(0xfbe2c0, (const void*)&s_move);
  o.exe.patch_jump(0xf1f570, (const void*)&s_busy);
  o.exe.patch_jump(0xfb9650, (const void*)&s_stance);
  c.smVt[0x50 / 8] = (const void*)&s_request;
  c.hstVt[0x8 / 8] = (const void*)&s_hstClass;
  c.hstVt[0x40 / 8] = (const void*)&s_hstIsA;
  put<uint64_t>(c.sm, uint64_t(c.smVt));
  put<uint64_t>(c.hstObj, uint64_t(c.hstVt));
  put<uint64_t>(c.tm + 0x50, uint64_t(c.sm));
  put<uint64_t>(c.tm + 0x658, uint64_t(c.cache));
  put<uint64_t>(c.cache + 0x2d8, uint64_t(c.busyObj));
  put<uint64_t>(c.cache + 0xf8, uint64_t(c.mover));
  put<uint64_t>(c.cache + 0x1f0, uint64_t(c.comp1f0));
  put<uint64_t>(c.cache + 0x80, uint64_t(c.comp80));
  put<uint64_t>(c.comp80 + 0x48, uint64_t(c.holder));
  put<uint64_t>(c.holder + 0x558, uint64_t(c.cfg));
  put<uint64_t>(c.move + 0x90, uint64_t(c.action));
  put<uint64_t>(c.action + 0x258, uint64_t(c.hstObj));
  const uint32_t typeId = o.exe.ref<uint32_t>(0xb23ae1c);
  uint32_t& frame = o.exe.ref<uint32_t>(0xc10e708);
  auto o_req = o.fn<MSABI bool (*)(void*, const uint32_t*)>(0x1108c30);
  // JumpData_Ctor leaves +0x1d..+0x20, +0x23, +0x93 and +0x9b unwritten.
  auto masked = [](uint8_t* d) {
    for (int b : {0x1d, 0x1e, 0x1f, 0x20, 0x23, 0x93, 0x9b}) d[b] = 0;
  };

  int nReq = 0, nKeep = 0, nClamp = 0, nRate = 0, nGate = 0, nDir = 0;
  for (int i = 0; i < n; ++i) {
    // TM
    put<uint32_t>(c.tm + 0x7c0, r.chance(80) ? 0 : uint32_t(r.next()));
    put<uint32_t>(c.tm + 0x7c4, r.chance(80) ? 0 : uint32_t(r.next()));
    put<uint32_t>(c.tm + 0x7c8, r.chance(80) ? 0 : uint32_t(r.next()));
    const Vec3 facing = unitXZ(r), stick = unitXZ(r);
    put(c.tm + 0x700, facing);
    put(c.tm + 0x760, stick);
    put<float>(c.tm + 0x7d4, r.chance(40) ? 0.0f : r.chance(5) ? 0.01f : pick(r, 0, 1));
    put<uint32_t>(c.tm + 0xb60, 0xdeadbeef);
    frame = uint32_t(r.next());
    // move, its HeroStateType
    const Vec3 mdir = r.chance(60) ? Vec3{0, 0, 0} : r.chance(5) ? Vec3{NAN, 0, 0} : unitXZ(r);
    put(c.move + 0x14, mdir);
    put<uint32_t>(c.move + 0xd0, r.chance(70) ? 4u : uint32_t(r.next()));
    c.move[0x1b8] = r.chance(80) ? 0 : uint8_t(r.next());
    c.action[0x1f2] = uint8_t(r.next());
    MeleeAirStateType hst{};
    hst.keepMomentum = r.chance(70);
    hst.rateScaleToSpeed = r.chance(15);
    hst.maxInitialSpeed = r.chance(50) ? -1.0f : pick(r, 0, 20);
    hst.maxResidualSpeed = pick(r, -1, 5);
    std::memcpy(c.hstObj + 0x28, reinterpret_cast<const uint8_t*>(&hst) + 0x28, 0x70 - 0x28);
    // config
    put<float>(c.cfg + 0x780, pick(r, 0, 40));
    put<float>(c.cfg + 0x784, pick(r, 0, 40));
    put<float>(c.cfg + 0x788, r.chance(20) ? -1.0f : pick(r, 0, 5));
    // mover
    AirMotionMover& mv = *reinterpret_cast<AirMotionMover*>(c.mover);
    mv.pos = vec(r, 100);
    const Vec3 step = r.chance(10) ? Vec3{0, 0, 0} : vec(r, 0.6f);
    mv.prevPos = {mv.pos.x - step.x, mv.pos.y - step.y, mv.pos.z - step.z};
    mv.platDisp = r.chance(80) ? Vec3{0, 0, 0} : vec(r, 0.05f);
    mv.dt = r.chance(5) ? ext(r) : r.chance(50) ? 1.0f / 60 : r.uni(0, 0.05f);
    put<float>(c.mover + 0x6dc, pick(r, -2, 2));
    // the query
    uint32_t query[0x24];
    for (uint32_t& w : query) w = uint32_t(r.next());
    query[5] = 0;  // no target
    c.busy = r.chance(5);
    c.reqResult = r.chance(80);
    c.stance = uint32_t(r.next());
    put<uint32_t>(c.comp1f0 + 0x128, 0x12345678);

    for (int who = 0; who < 2; ++who) c.log[who].clear();
    std::memset(c.data, 0, sizeof c.data);
    uint8_t moveStart[12];
    std::memcpy(moveStart, c.move + 0x14, 12);
    const bool want = o_req(c.tm, query);
    const uint32_t wantB60 = ld<uint32_t>(c.tm + 0xb60), want128 = ld<uint32_t>(c.comp1f0 + 0x128);
    Vec3 wantDir;
    std::memcpy(&wantDir, c.move + 0x14, 12);
    std::memcpy(c.move + 0x14, moveStart, 12);

    MeleeAirMove m{};
    std::memcpy(&m.dir, moveStart, 12);
    m.fd0 = ld<uint32_t>(c.move + 0xd0);
    m.f1b8 = c.move[0x1b8];
    MeleeAirTm t{ld<uint32_t>(c.tm + 0x7c0), ld<uint32_t>(c.tm + 0x7c4), ld<uint32_t>(c.tm + 0x7c8),
                 facing, stick, ld<float>(c.tm + 0x7d4)};
    uint32_t b60 = 0xdeadbeef, f128 = 0x12345678;
    Port port;
    const bool got = MeleeAirRequest(m, hst, query, t, mv, frame, typeId, &b60, &f128, port);
    k.eq_u32(got, want, "0x1108c30 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1108c30 calls", i);
    k.eq_u32(b60, wantB60, "0x1108c30 TM +0xb60", i);
    k.eq_u32(f128, want128, "0x1108c30 [cache+0x1f0] +0x128", i);
    k.eq_bytes({(const uint8_t*)&m.dir, 12}, {(const uint8_t*)&wantDir, 12}, "0x1108c30 move direction", i);
    const bool requested = c.log[1].size() >= 4 && ld<uint32_t>(c.log[1].data() + c.log[1].size() - 4) == kRequest;
    if (requested) {
      masked(c.data);
      masked(port.data);
      k.eq_bytes({port.data, 0xbb}, {c.data, 0xbb}, "0x1108c30 request data", i);
      nReq++;
      nKeep += hst.keepMomentum;
      nRate += hst.rateScaleToSpeed;
      nClamp += hst.maxInitialSpeed >= 0.0f;
      nDir += mdir.x == 0.0f && mdir.z == 0.0f;
    } else {
      nGate++;
    }
  }
  std::fprintf(stderr, "0x1108c30: %d requests (%d keeping momentum, %d speed caps, %d rate scaled, %d direction filled), "
               "%d declined\n", nReq, nKeep, nClamp, nRate, nDir, nGate);
  return k.report();
}
