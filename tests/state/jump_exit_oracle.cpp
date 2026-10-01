// Oracle test of HeroStateJumpLocal vf27 0x12e9f30 and the layer-0 clip queries 0x28cc750 / 0x28cc330 / 0x28cb900
// (port/state/jump_exit.cpp). First the three clip queries from Spider-Man2.exe with Handle_Get 0x28d2480 and
// EntityRegistry_Lookup 0x28b6720 stubbed over a random entity (or none), against ClipTime / ClipDuration /
// ClipEndsWithin. Then vf27 with State_TimeInState 0x3673d70, the processor getter 0x119f3f0, the three clip
// queries and the processor's vf +0xc0 (HeroStateJump vf24 0x12dcd80, compared on its own) patched to logging stubs, on random drivers, processors, [cache+0x50]
// bytes and mover vertical speeds, against JumpVf27 with the calls logging the same way. Compares results, the
// driver (0x3c0 bytes) and the call logs. Last vf29 0x12ea620 with the driver's vf50 and the HTM TransitionFall
// +0xb0 stubbed (FallRequest_Ctor 0x1134e30 and vf30 0x1221530 real), against JumpVf29: result, velocity, flag and
// request (without the bytes the constructor leaves as they were: +0x15..+0x17, +0x55..+0x57, +0x99 bits 4..7, +0x9a..+0x9f). Needs the game
// files.
// Usage: state_jump_exit_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_jump_exit.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN, -NAN};
  return k[r.next() % 11];
}
float val(Rng& r, float a, float b) { return r.chance(10) ? ext(r) : r.uni(a, b); }

enum Call : uint32_t { kTime, kProc, kClipTime, kClipDur, kRate, kEnds, kVel, kFall };

struct Ctx {
  std::vector<uint8_t> log[2];
  const void* procVtable[0x40] = {};
  const void* drvVtable[0x40] = {};
  const void* tmVtable[0x40] = {};
  alignas(16) uint8_t tm[0x10] = {};
  Vec3 vel{};
  bool fallOk = false;
  alignas(16) uint8_t drv[0x3c0] = {}, cache[0x100] = {}, obj[0xb0] = {}, mover[0x780] = {}, proc[0x4f0] = {};
  alignas(16) uint8_t ent[0x410] = {};
  bool present = false, ends = false;
  float tis = 0, time = 0, dur = 0, rate = 0;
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
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}

// Clip queries' engine side.
MSABI uint32_t* s_handle_get(void* slots, uint32_t* out, uint32_t layer) {
  need(slots == c.obj + 0x70 && layer == 0);
  *out = 0x1234;
  return out;
}
MSABI void* s_lookup(void*, uint32_t handle) {
  need(handle == 0x1234);
  return c.present ? c.ent : nullptr;
}

// vf27's stubs.
MSABI float s_tis(void* drv) {
  need(drv == c.drv);
  call(1, kTime);
  return c.tis;
}
MSABI void* s_proc(void* drv) {
  need(drv == c.drv);
  call(1, kProc);
  return c.proc;
}
MSABI float s_clip_time(void* obj, uint32_t layer) {
  need(obj == c.obj);
  call(1, kClipTime), val(1, layer);
  return c.time;
}
MSABI float s_clip_dur(void* obj, uint32_t layer) {
  need(obj == c.obj);
  call(1, kClipDur), val(1, layer);
  return c.dur;
}
MSABI float s_rate(void* proc) {
  need(proc == c.proc);
  call(1, kRate);
  return c.rate;
}
MSABI bool s_ends(void* obj, float t, uint32_t layer) {
  need(obj == c.obj);
  call(1, kEnds), val(1, t), val(1, layer);
  return c.ends;
}

MSABI Vec3* s_vel(void* drv, Vec3* out) {
  need(drv == c.drv);
  call(1, kVel);
  *out = c.vel;
  return out;
}
void logFall(int who, const Vec3& vel, uint8_t flag, const FallRequest& r) {
  uint8_t b[sizeof r];
  std::memcpy(b, &r, sizeof b);
  std::memset(b + 0x15, 0, 3);
  std::memset(b + 0x55, 0, 3);
  b[0x99] &= 0x0f;
  std::memset(b + 0x9a, 0, 6);
  call(who, kFall), val(who, vel), val(who, flag), put_bytes(who, b, sizeof b);
}
MSABI bool s_fall(void* tm, const Vec3* vel, uint8_t flag, const FallRequest* r) {
  need(tm == c.tm);
  logFall(1, *vel, flag, *r);
  return c.fallOk;
}

struct PortFall final : JumpFallEnv {
  Vec3 Velocity() override {
    call(0, kVel);
    return c.vel;
  }
  uint32_t ClipEntityId() override {
    uint32_t id = 0;
    if (c.present) std::memcpy(&id, c.ent, 4);
    return id;
  }
  bool Fall(const Vec3& vel, const FallRequest& r) override {
    logFall(0, vel, 1, r);
    return c.fallOk;
  }
};

struct Port final : JumpExitEnv {
  float TimeInState() override {
    call(0, kTime);
    return c.tis;
  }
  const FallProc& Processor() override {
    call(0, kProc);
    return *reinterpret_cast<const FallProc*>(c.proc);
  }
  float ClipTime() override {
    call(0, kClipTime), val(0, 0u);
    return c.time;
  }
  float ClipDuration() override {
    call(0, kClipDur), val(0, 0u);
    return c.dur;
  }
  float ProcessorRate() override {
    call(0, kRate);
    return c.rate;
  }
  bool ClipEndsWithin(float t) override {
    call(0, kEnds), val(0, t), val(0, 0u);
    return c.ends;
  }
  const HeroObj50& Hero50() override { return *reinterpret_cast<const HeroObj50*>(c.obj); }
  float MoverVy() override {
    float v;
    std::memcpy(&v, c.mover + 0x6dc, 4);
    return v;
  }
};

uint32_t U(float f) { return __builtin_bit_cast(uint32_t, f); }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_jump_exit_oracle"};
  Rng r(1);

  // The clip queries.
  o.exe.patch_jump(0x28d2480, (const void*)&s_handle_get);
  o.exe.patch_jump(0x28b6720, (const void*)&s_lookup);
  auto o_time = o.fn<MSABI float (*)(void*, uint32_t)>(0x28cc750);
  auto o_dur = o.fn<MSABI float (*)(void*, uint32_t)>(0x28cc330);
  auto o_ends = o.fn<MSABI bool (*)(void*, float, uint32_t)>(0x28cb900);
  int n_none = 0, n_held = 0, n_endsSoon = 0;
  for (int i = 0; i < n; ++i) {
    ClipClock cc{};
    cc.present = r.chance(90);
    cc.flags = uint32_t(r.next());
    if (r.chance(50)) cc.flags &= ~4u;
    cc.phase = val(r, 0, 1.2f);
    cc.duration = val(r, 0, 4);
    cc.rate = val(r, 0, 2);
    c.present = cc.present;
    put(c.ent + 4, cc.flags);
    put(c.ent + 0x3f4, cc.phase);
    put(c.ent + 0x400, cc.duration);
    put(c.ent + 0x404, cc.rate);
    const float t = r.chance(50) ? 0.1f : val(r, 0, 1);
    k.eq_u32(U(ClipTime(cc)), U(o_time(c.obj, 0)), "0x28cc750", i);
    k.eq_u32(U(ClipDuration(cc)), U(o_dur(c.obj, 0)), "0x28cc330", i);
    const bool want = o_ends(c.obj, t, 0);
    k.eq_u32(ClipEndsWithin(cc, t), want, "0x28cb900", i);
    n_none += !cc.present;
    n_held += cc.present && (cc.flags & 4);
    n_endsSoon += want;
  }

  // vf27.
  o.exe.patch_jump(0x3673d70, (const void*)&s_tis);
  o.exe.patch_jump(0x119f3f0, (const void*)&s_proc);
  o.exe.patch_jump(0x28cc750, (const void*)&s_clip_time);
  o.exe.patch_jump(0x28cc330, (const void*)&s_clip_dur);
  o.exe.patch_jump(0x28cb900, (const void*)&s_ends);
  c.procVtable[0xc0 / 8] = (const void*)&s_rate;
  auto o_vf27 = o.fn<MSABI bool (*)(void*)>(0x12e9f30);
  auto o_rate = o.fn<MSABI float (*)(void*)>(0x12dcd80);
  static const uint32_t kTypes[] = {0, 0xb, 0xc, 0x11, 0x12, 0x2c, 0x38, 0x27};
  int n_type = 0, n_early = 0, n_rising = 0, n_landing = 0, n_exit = 0;
  alignas(16) uint8_t start[0x3c0], want[0x3c0];
  for (int i = 0; i < n; ++i) {
    for (auto& b : c.drv) b = uint8_t(r.next());
    for (auto& b : c.proc) b = uint8_t(r.next());
    for (auto& b : c.obj) b = uint8_t(r.next());
    put<uint64_t>(c.drv + 0x128, uint64_t(c.cache));
    put<uint64_t>(c.cache + 0x50, uint64_t(c.obj));
    put<uint64_t>(c.cache + 0xf8, uint64_t(c.mover));
    put<uint64_t>(c.proc, uint64_t(c.procVtable));
    JumpLocal& d = *reinterpret_cast<JumpLocal*>(c.drv);
    d.type = r.chance(5) ? uint32_t(r.next()) : kTypes[r.next() % 8];
    d.f268 = val(r, 0, 1.5f);
    d.f278 = r.chance(50) ? val(r, -1, 0) : val(r, 0, 2);
    d.f294 = val(r, -1, 1.5f);
    d.f298 = val(r, 0, 1.5f);
    d.f2a0 = val(r, -1, 1.5f);
    d.f374 = r.chance(50) ? 0 : uint8_t(r.next());
    FallProc& p = *reinterpret_cast<FallProc*>(c.proc);
    p.timeToLand = val(r, -1, 3);
    c.tis = r.chance(10) ? ext(r) : r.chance(5) ? 0.05f : r.uni(0, 0.2f);
    c.time = val(r, 0, 2);
    c.dur = val(r, 0, 2);
    k.eq_u32(U(JumpProcessorRate(p)), U(o_rate(c.proc)), "0x12dcd80", i);
    c.rate = r.chance(50) ? JumpProcessorRate(p) : val(r, -1, 1);
    c.ends = r.chance(50);
    put(c.mover + 0x6dc, val(r, -20, 10));

    for (int who = 0; who < 2; ++who) c.log[who].clear();
    std::memcpy(start, c.drv, sizeof start);
    const bool wantR = o_vf27(c.drv);
    std::memcpy(want, c.drv, sizeof want);
    std::memcpy(c.drv, start, sizeof start);
    Port port;
    const bool got = JumpVf27(d, port);
    k.eq_u32(got, wantR, "0x12e9f30 result", i);
    k.eq_bytes({c.drv, sizeof want}, {want, sizeof want}, "0x12e9f30 driver", i);
    k.eq_bytes(c.log[0], c.log[1], "0x12e9f30 calls", i);

    const size_t calls = c.log[1].size();
    if (calls == 0) n_type++;
    else if (calls == 4) n_early++;
    else if (!wantR && calls == 16) n_rising++;
    n_landing += (p.flags474 & 0x40) != 0 && wantR;
    n_exit += wantR;
  }
  // vf29.
  c.drvVtable[0x190 / 8] = (const void*)&s_vel;
  c.drvVtable[0xf0 / 8] = &o.exe.ref<uint8_t>(0x1221530);
  c.tmVtable[0xb0 / 8] = (const void*)&s_fall;
  put<uint64_t>(c.tm, uint64_t(c.tmVtable));
  auto o_vf29 = o.fn<MSABI bool (*)(void*)>(0x12ea620);
  int n_fell = 0, n_clipAnim = 0, n_clamp = 0;
  for (int i = 0; i < n; ++i) {
    for (auto& b : c.drv) b = uint8_t(r.next());
    for (auto& b : c.ent) b = uint8_t(r.next());
    put<uint64_t>(c.drv, uint64_t(c.drvVtable));
    put<uint64_t>(c.drv + 0x110, uint64_t(c.tm));
    put<uint64_t>(c.drv + 0x128, uint64_t(c.cache));
    JumpLocal& d = *reinterpret_cast<JumpLocal*>(c.drv);
    d.vy = val(r, -30, 20);
    d.f374 = r.chance(50) ? 0 : uint8_t(r.next());
    d.f36b = r.chance(50) ? 0 : uint8_t(r.next());
    d.f250 = val(r, -30, 0);
    d.f254 = val(r, -5, 5);
    d.startY = val(r, -100, 300);
    c.present = r.chance(90);
    c.vel = {val(r, -30, 30), val(r, -30, 30), val(r, -30, 30)};
    c.fallOk = r.chance(80);

    for (int who = 0; who < 2; ++who) c.log[who].clear();
    std::memcpy(start, c.drv, sizeof start);
    const bool wantR = o_vf29(c.drv);
    PortFall port;
    const bool got = JumpVf29(d, port);
    k.eq_u32(got, wantR, "0x12ea620 result", i);
    k.eq_bytes({c.drv, sizeof start}, {start, sizeof start}, "0x12ea620 driver", i);
    k.eq_bytes(c.log[0], c.log[1], "0x12ea620 calls", i);
    n_fell += wantR;
    n_clipAnim += d.f36b && c.present;
    n_clamp += d.f374 && d.vy > -4.0f;
  }
  std::fprintf(stderr, "0x12ea620: %d cases, %d falls, %d with the clip as the fall clip, %d with vy raised to -4\n", n,
               n_fell, n_clipAnim, n_clamp);
  std::fprintf(stderr, "clip queries: %d cases, %d without an entity, %d held (+4 bit 2), %d ending within t; "
               "0x12e9f30: %d type refusals, %d too early, %d before the clip time or rising, %d exits (%d with the "
               "landing anim)\n", n, n_none, n_held, n_endsSoon, n_type, n_early, n_rising, n_exit, n_landing);
  return k.report();
}
