// Oracle test of HeroStateJumpLocal vf26 0x12e9dc0, vf27 0x12e9f30 and the layer-0 clip queries
// 0x28cc750 / 0x28cc330 / 0x28cb900. vf26 compares clip/processor/contact gates and all unchanged inputs.
// (port/state/jump_exit.cpp). First the three clip queries from Spider-Man2.exe with Handle_Get 0x28d2480 and
// EntityRegistry_Lookup 0x28b6720 stubbed over a random entity (or none), against ClipTime / ClipDuration /
// ClipEndsWithin. Then vf27 with State_TimeInState 0x3673d70, the processor getter 0x119f3f0, the three clip
// queries and the processor's vf +0xc0 (HeroStateJump vf24 0x12dcd80, compared on its own) patched to logging stubs, on random drivers, processors, [cache+0x50]
// bytes and mover vertical speeds, against JumpVf27 with the calls logging the same way. Compares results, the
// driver (0x3c0 bytes) and the call logs. Last vf29 0x12ea620 with the driver's vf50 and the HTM TransitionFall
// +0xb0 stubbed (FallRequest_Ctor 0x1134e30 and vf30 0x1221530 real), against JumpVf29: result, velocity, flag and
// request (without the bytes the constructor leaves as they were: +0x15..+0x17, +0x55..+0x57, +0x99 bits 4..7, +0x9a..+0x9f). Then
// HeroStateJump vf30 0x12dd030 with the layer queries 0x28cc750 / 0x28cc330 / 0x28cc700, State_TimeInState, the
// processor's vf +0xb0/+0xb8/+0xc0/+0xc8/+0xe0 and its tail call 0x28ce590 stubbed, against JumpVf30: call logs
// (the rate set included) and the processor. Last vf41 0x12de4a0, HeroStateFall vf41 0x12d2510 and HeroStateMeleeAir
// vf41 0x1243c00 against JumpFacingRates / FallFacingRates / MeleeAirFacingRates: the mover +0x5c8 they write.
// Needs the game files.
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

enum Call : uint32_t { kTime, kProc, kClipTime, kClipDur, kRate, kEnds, kVel, kFall, kLayerRate, kTtl, kLandMax, kMin,
                       kMax, kSetRate };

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
  float layerRate = 0, ttl = 0, landMax = 0, minRate = 0, maxRate = 0;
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

// vf30's stubs.
MSABI float s_tis_proc(void* proc) {
  need(proc == c.proc);
  call(1, kTime);
  return c.tis;
}
MSABI float s_layer_rate(void* obj, uint32_t layer) {
  need(obj == c.obj);
  call(1, kLayerRate), val(1, layer);
  return c.layerRate;
}
MSABI float s_ttl(void* proc) {
  need(proc == c.proc);
  call(1, kTtl);
  return c.ttl;
}
MSABI float s_land_max(void* proc) {
  need(proc == c.proc);
  call(1, kLandMax);
  return c.landMax;
}
MSABI float s_min(void* proc) {
  need(proc == c.proc);
  call(1, kMin);
  return c.minRate;
}
MSABI float s_max(void* proc) {
  need(proc == c.proc);
  call(1, kMax);
  return c.maxRate;
}
MSABI void s_set_rate(void* obj, float r, uint32_t layer) {
  need(obj == c.obj);
  call(1, kSetRate), val(1, r), val(1, layer);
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

struct PortRate final : JumpRateEnv {
  ClipClock clock{};
  const ClipClock& Clip() override { return clock; }
  float LayerTime() override {
    call(0, kClipTime), val(0, 0u);
    return c.time;
  }
  float LayerDuration() override {
    call(0, kClipDur), val(0, 0u);
    return c.dur;
  }
  float LayerRate() override {
    call(0, kLayerRate), val(0, 0u);
    return c.layerRate;
  }
  float TimeInState() override {
    call(0, kTime);
    return c.tis;
  }
  float TimeToLand() override {
    call(0, kTtl);
    return c.ttl;
  }
  float LandMinRate() override {
    call(0, kRate);
    return c.rate;
  }
  float LandMaxRate() override {
    call(0, kLandMax);
    return c.landMax;
  }
  float MinRate() override {
    call(0, kMin);
    return c.minRate;
  }
  float MaxRate() override {
    call(0, kMax);
    return c.maxRate;
  }
  void SetRate(float r) override { call(0, kSetRate), val(0, r), val(0, 0u); }
};

// JumpAction metadata/read, vf41, scaled dt and mover are controlled terminal services; the full
// original 715-byte vf15 remains intact. Missing/failed/partial fields and callback mutations are retained.
struct ActionField {
  uint32_t hash, size;
  uint8_t index;
  bool present, success;
  uint32_t written;
  uint8_t bytes[12];
};
struct ActionCtx {
  alignas(16) uint8_t metadata[32], message[24];
  ActionField fields[7];
  float dt, facingGravity;
  uint8_t lookupXor, moveFlags;
  bool changeGravity;
} a;

ActionField& fieldByHash(uint32_t hash) {
  for (auto& f : a.fields) if (f.hash == hash) return f;
  std::abort();
}
ActionField* actionLookup(int who, uint32_t hash) {
  val(who, 0x3093b20u), val(who, hash);
  c.proc[0x474] ^= a.lookupXor;
  // Native vf15 caches the mover before lookup callbacks; later cache mutations cannot retarget Move.
  put<uint64_t>(c.cache + 0xf8, uint64_t(c.ent));
  auto& f = fieldByHash(hash);
  return f.present ? &f : nullptr;
}
bool actionRead(int who, ActionField& f, void* out, uint32_t size) {
  need(size == f.size);
  val(who, 0x35051c0u), val(who, uint32_t(f.index)), val(who, size);
  const uintptr_t destination = uintptr_t(out);
  const uint32_t offset = destination >= uintptr_t(c.proc) && destination < uintptr_t(c.proc + sizeof c.proc)
      ? uint32_t(destination - uintptr_t(c.proc)) : 0;
  val(who, offset);
  std::memcpy(out, f.bytes, f.written);
  put_bytes(who, out, size);
  val(who, uint8_t(f.success));
  return f.success;
}
void actionFacing(int who, void* proc, float scale, const Vec3& facing) {
  need(proc == c.proc);
  val(who, 0x148u), val(who, scale), val(who, facing);
  if (a.changeGravity) reinterpret_cast<FallProc*>(proc)->f3b8 = a.facingGravity;
}
float actionDt(int who, void* proc) {
  need(proc == c.proc);
  val(who, 0x29ba820u);
  return float(sf(a.dt) * reinterpret_cast<FallProc*>(proc)->dtScale);
}
void actionMove(int who, void* mover, const Vec3& disp, const Vec3& facing, uint8_t turn, bool flag) {
  need(mover == c.mover && !flag);
  val(who, 0x35145b0u), val(who, disp), val(who, facing), val(who, turn), val(who, uint8_t(flag));
  c.proc[0x474] = a.moveFlags;
  put(c.mover + 0x5c8, facing);
}
MSABI void* s_action_type(const char* name) {
  need(std::strcmp(name, "HeroStateJumpAction") == 0);
  return a.metadata;
}
MSABI uint8_t* s_action_lookup(void* table, uint32_t hash) {
  need(table == a.metadata + 0x10);
  auto* f = actionLookup(1, hash);
  return f ? &f->index : nullptr;
}
MSABI bool s_action_read(void* msg, uint32_t index, void* out, uint32_t size) {
  need(msg == a.message && index < 7);
  return actionRead(1, a.fields[index], out, size);
}
MSABI void s_action_facing(void* proc, float scale, const Vec3* facing) { actionFacing(1, proc, scale, *facing); }
MSABI float s_action_dt(void* proc) { return actionDt(1, proc); }
MSABI void s_action_move(void* mover, const Vec3* disp, const Vec3* facing, uint8_t turn, bool flag) {
  actionMove(1, mover, *disp, *facing, turn, flag);
}
struct PortAction final : JumpActionEnv {
  void* mover;
  PortAction() { std::memcpy(&mover, c.cache + 0xf8, sizeof mover); }
  bool ReadField(uint32_t hash, void* out, uint32_t size) override {
    auto* f = actionLookup(0, hash);
    return f && actionRead(0, *f, out, size);
  }
  void FacingRates(float scale, const Vec3& facing) override { actionFacing(0, c.proc, scale, facing); }
  float StateDt() override { return actionDt(0, c.proc); }
  void Move(const Vec3& disp, const Vec3& facing, uint8_t turn, bool flag) override {
    actionMove(0, mover, disp, facing, turn, flag);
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

  // vf26: the full clip/processor gates and the actual mover contact, with no height proxy.
  o.exe.patch_jump(0x119f3f0, (const void*)&s_proc);
  const auto o_vf26 = o.fn<MSABI bool (*)(void*)>(0x12e9dc0);
  static const uint32_t landTypes[] = {0, 1, 3, 0xb, 0xc, 0x11, 0x12, 0x2c, 0x38};
  int landed = 0, negativeContact = 0;
  for (int i = 0; i < n; ++i) {
    for (auto& b : c.drv) b = uint8_t(r.next());
    for (auto& b : c.proc) b = uint8_t(r.next());
    for (auto& b : c.mover) b = uint8_t(r.next());
    for (auto& b : c.ent) b = uint8_t(r.next());
    put<uint64_t>(c.drv + 0x128, uint64_t(c.cache));
    put<uint64_t>(c.cache + 0x50, uint64_t(c.obj));
    put<uint64_t>(c.cache + 0xf8, uint64_t(c.mover));
    auto& d = *reinterpret_cast<JumpLocal*>(c.drv);
    auto& entity = *reinterpret_cast<AirEntity*>(c.ent);
    d.type = landTypes[r.next() % std::size(landTypes)];
    d.gravity = val(r, -30.0f, 0.0f);
    d.vy = val(r, -30.0f, 30.0f);
    d.f278 = val(r, -1.0f, 3.0f);
    entity.f400 = val(r, 0.0f, 4.0f);
    entity.f3f4 = val(r, 0.0f, 1.2f);
    c.present = r.chance(90);
    const float normalY = val(r, -1.0f, 1.0f), contact = val(r, -2.0f, 2.0f);
    put(c.mover + 0x604, normalY);
    put(c.mover + 0x6dc, contact);
    const std::vector<uint8_t> driver(c.drv, c.drv + sizeof c.drv), processor(c.proc, c.proc + sizeof c.proc),
        mover(c.mover, c.mover + sizeof c.mover), clip(c.ent, c.ent + sizeof c.ent);
    c.log[0].clear(), c.log[1].clear();
    const bool want = o_vf26(c.drv);
    const bool got = JumpVf26(d, c.present ? &entity : nullptr, c.proc[0x474], normalY, contact);
    call(0, kProc);
    k.eq_u32(got, want, "0x12e9dc0 result", i);
    k.eq_bytes({c.drv, sizeof c.drv}, driver, "0x12e9dc0 driver unchanged", i);
    k.eq_bytes({c.proc, sizeof c.proc}, processor, "0x12e9dc0 processor unchanged", i);
    k.eq_bytes({c.mover, sizeof c.mover}, mover, "0x12e9dc0 mover unchanged", i);
    k.eq_bytes({c.ent, sizeof c.ent}, clip, "0x12e9dc0 entity unchanged", i);
    k.eq_bytes(c.log[0], c.log[1], "0x12e9dc0 query order", i);
    landed += want;
    negativeContact += contact < 0.0f;
  }
  std::fprintf(stderr, "0x12e9dc0: %d cases, %d landed, %d negative contacts\n", n, landed, negativeContact);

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
  // vf30.
  o.exe.patch_jump(0x3673d70, (const void*)&s_tis_proc);
  o.exe.patch_jump(0x28cc700, (const void*)&s_layer_rate);
  o.exe.patch_jump(0x28ce590, (const void*)&s_set_rate);
  c.procVtable[0xb0 / 8] = (const void*)&s_min;
  c.procVtable[0xb8 / 8] = (const void*)&s_max;
  c.procVtable[0xc8 / 8] = (const void*)&s_land_max;
  c.procVtable[0xe0 / 8] = (const void*)&s_ttl;
  auto o_vf30 = o.fn<MSABI void (*)(void*)>(0x12dd030);
  alignas(16) uint8_t pstart[sizeof c.proc];
  int n_r1 = 0, n_rise = 0, n_land = 0, n_fall = 0;
  for (int i = 0; i < n; ++i) {
    for (auto& b : c.proc) b = uint8_t(r.next());
    put<uint64_t>(c.proc, uint64_t(c.procVtable));
    put<uint64_t>(c.proc + 0xf0, uint64_t(c.cache));
    FallProc& p = *reinterpret_cast<FallProc*>(c.proc);
    p.vy = r.chance(40) ? val(r, 0, 12) : val(r, -12, 0);
    p.f3b8 = val(r, 0, 30);
    p.f3bc = r.chance(30) ? val(r, -1, 0) : val(r, 0, 1);
    p.f3c0 = val(r, 0, 2);
    p.f3c4 = r.chance(30) ? val(r, -1, 0) : val(r, 0, 3);
    p.f3c8 = r.chance(50) ? val(r, -1, 0) : val(r, 0, 1);
    p.phaseLimit = r.chance(50) ? -1.0f : val(r, 0, 0.5f);
    p.f3d0 = r.chance(50) ? val(r, -1, 0) : val(r, 0, 0.5f);
    p.f3d4 = r.chance(70) ? val(r, -1, 0) : val(r, 0, 1);
    p.type = r.chance(10) ? 0xb : r.chance(5) ? uint32_t(r.next()) : 0x12;
    if (r.chance(50)) p.flags474 &= ~0x40;
    PortRate port;
    port.clock.present = r.chance(90);
    port.clock.flags = r.chance(80) ? uint32_t(r.next()) & ~4u : uint32_t(r.next());
    port.clock.phase = val(r, 0, 1.2f);
    port.clock.duration = val(r, 0, 3);
    c.present = port.clock.present;
    put(c.ent + 4, port.clock.flags);
    put(c.ent + 0x3f4, port.clock.phase);
    put(c.ent + 0x400, port.clock.duration);
    c.time = val(r, 0, 2);
    c.dur = val(r, 0, 3);
    c.tis = val(r, 0, 1);
    c.layerRate = val(r, 0, 2);
    c.ttl = val(r, -0.5f, 2);
    c.rate = r.chance(50) ? 0.5f : val(r, 0, 1);
    c.landMax = r.chance(50) ? 5.0f : val(r, 0, 6);
    c.minRate = r.chance(50) ? 0.5f : val(r, 0, 1);
    c.maxRate = r.chance(50) ? 1.2f : val(r, 0.5f, 2);

    for (int who = 0; who < 2; ++who) c.log[who].clear();
    std::memcpy(pstart, c.proc, sizeof pstart);
    o_vf30(c.proc);
    k.eq_bytes({c.proc, sizeof pstart}, {pstart, sizeof pstart}, "0x12dd030 processor", i);
    JumpVf30(p, port);
    k.eq_bytes(c.log[0], c.log[1], "0x12dd030 calls", i);
    float set;
    std::memcpy(&set, c.log[1].data() + c.log[1].size() - 8, 4);
    if (set == 1.0f) n_r1++;
    else if (p.vy > 0.0f) n_rise++;
    else if (p.flags474 & 0x40) n_land++;
    else n_fall++;
  }
  // vf41: the facing spring rates written to [[proc+0xf0]+0xf8] +0x5c8.
  auto o_vf41 = o.fn<MSABI void (*)(void*)>(0x12de4a0);
  auto o_melee41 = o.fn<MSABI void (*)(void*)>(0x1243c00);
  put<uint64_t>(c.cache + 0xf8, uint64_t(c.mover));
  int n_swing = 0;
  for (int i = 0; i < n; ++i) {
    for (auto& b : c.proc) b = uint8_t(r.next());
    put<uint64_t>(c.proc + 0xf0, uint64_t(c.cache));
    FallProc& p = *reinterpret_cast<FallProc*>(c.proc);
    p.type = r.chance(30) ? 0x11 : r.chance(30) ? 0xb : r.chance(50) ? uint32_t(r.next() % 0x40) : uint32_t(r.next());
    p.subtype = r.chance(50) ? 0x11 : r.chance(50) ? uint32_t(r.next() % 0x40) : uint32_t(r.next());
    for (auto& b : c.mover) b = uint8_t(r.next());
    o_vf41(c.proc);
    const Vec3 got = JumpFacingRates(p);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 12}, {c.mover + 0x5c8, 12}, "0x12de4a0 rates", i);
    n_swing += got.y == -33.0f;
  }
  auto o_fall41 = o.fn<MSABI void (*)(void*, float)>(0x12d2510);  // x in xmm1: the second slot
  int n_dive = 0;
  for (int i = 0; i < n; ++i) {
    for (auto& b : c.proc) b = uint8_t(r.next());
    put<uint64_t>(c.proc + 0xf0, uint64_t(c.cache));
    FallProc& p = *reinterpret_cast<FallProc*>(c.proc);
    p.type = r.chance(30) ? 0x11 : r.chance(30) ? 0xb : uint32_t(r.next() % 0x40);
    p.subtype = r.chance(50) ? 0x11 : uint32_t(r.next() % 0x40);
    p.b4d6 = r.chance(50) ? 0 : uint8_t(r.next());
    const float x = r.chance(20) ? 1.0f : val(r, -1, 3);
    for (auto& b : c.mover) b = uint8_t(r.next());
    o_fall41(c.proc, x);
    const Vec3 got = FallFacingRates(p, x);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 12}, {c.mover + 0x5c8, 12}, "0x12d2510 rates", i);
    n_dive += p.b4d6 != 0;
  }
  o_melee41(c.proc);
  const Vec3 melee = MeleeAirFacingRates();
  k.eq_bytes({reinterpret_cast<const uint8_t*>(&melee), 12}, {c.mover + 0x5c8, 12}, "0x1243c00 rates", 0);
  std::fprintf(stderr, "0x12de4a0: %d cases, %d swing rates; 0x12d2510: %d cases, %d diving; 0x1243c00: 1 case\n", n,
               n_swing, n, n_dive);
  std::fprintf(stderr, "0x12dd030: %d cases, %d rate 1, %d rising fits, %d landing fits, %d falling fits\n", n, n_r1,
               n_rise, n_land, n_fall);
  std::fprintf(stderr, "0x12ea620: %d cases, %d falls, %d with the clip as the fall clip, %d with vy raised to -4\n", n,
               n_fell, n_clipAnim, n_clamp);
  std::fprintf(stderr, "clip queries: %d cases, %d without an entity, %d held (+4 bit 2), %d ending within t; "
               "0x12e9f30: %d type refusals, %d too early, %d before the clip time or rising, %d exits (%d with the "
               "landing anim)\n", n, n_none, n_held, n_endsSoon, n_type, n_early, n_rising, n_exit, n_landing);
  // The complete original JumpAction branch with the same actual field/service boundaries as the port.
  o.exe.patch_jump(0x3505f00, (const void*)&s_action_type);
  o.exe.patch_jump(0x3093b20, (const void*)&s_action_lookup);
  o.exe.patch_jump(0x35051c0, (const void*)&s_action_read);
  o.exe.patch_jump(0x29ba820, (const void*)&s_action_dt);
  o.exe.patch_jump(0x35145b0, (const void*)&s_action_move);
  c.procVtable[0x148 / 8] = (const void*)&s_action_facing;
  const auto o_action = o.fn<MSABI void (*)(void*, void*)>(0x12dc5e0);
  constexpr uint32_t hashes[] = {0x71e819a6, 0xcb86ef8f, 0xb37847ee, 0xd2e3b6dc,
                                 0xfcf6daa4, 0x5bf7469f, 0x7a248ff0};
  constexpr uint32_t sizes[] = {4, 12, 12, 12, 12, 4, 1};
  int gravityReads = 0, gravityMissing = 0, failedReads = 0, partialReads = 0, callbacks = 0;
  for (int i = 0; i < n; ++i) {
    for (auto& b : c.proc) b = uint8_t(r.next());
    for (auto& b : c.mover) b = uint8_t(r.next());
    for (auto& b : a.metadata) b = uint8_t(r.next());
    for (auto& b : a.message) b = uint8_t(r.next());
    put<uint64_t>(c.proc, uint64_t(c.procVtable));
    put<uint64_t>(c.proc + 0xf0, uint64_t(c.cache));
    put<uint64_t>(c.cache + 0xf8, uint64_t(c.mover));
    put<uint64_t>(a.message, uint64_t(a.metadata));
    auto& p = *reinterpret_cast<FallProc*>(c.proc);
    p.dtScale = val(r, -1, 3);
    p.f3b8 = val(r, -50, 50);
    a.dt = val(r, -0.1f, 0.1f);
    a.facingGravity = val(r, -100, 100);
    a.lookupXor = uint8_t(r.next());
    a.moveFlags = uint8_t(r.next());
    a.changeGravity = r.chance(20);
    for (int j = 0; j < 7; ++j) {
      auto& f = a.fields[j];
      f.hash = hashes[j], f.size = sizes[j], f.index = uint8_t(j);
      f.present = r.chance(75), f.success = r.chance(75);
      f.written = r.chance(20) ? uint32_t(r.next() % (f.size + 1)) : f.success ? f.size : 0;
      for (size_t off = 0; off < 12; off += 4) put(f.bytes + off, val(r, -50, 50));
      if (f.present) failedReads += !f.success, partialReads += f.written && f.written < f.size;
    }
    gravityReads += a.fields[5].present && a.fields[5].success;
    gravityMissing += !a.fields[5].present;
    callbacks += a.changeGravity;
    const std::vector<uint8_t> processor(c.proc, c.proc + sizeof c.proc), mover(c.mover, c.mover + sizeof c.mover),
        cache(c.cache, c.cache + sizeof c.cache), metadata(a.metadata, a.metadata + sizeof a.metadata),
        message(a.message, a.message + sizeof a.message);
    c.log[0].clear(), c.log[1].clear();
    o_action(c.proc, a.message);
    const std::vector<uint8_t> wantProcessor(c.proc, c.proc + sizeof c.proc), wantMover(c.mover, c.mover + sizeof c.mover),
        wantCache(c.cache, c.cache + sizeof c.cache);
    std::memcpy(c.proc, processor.data(), processor.size());
    std::memcpy(c.mover, mover.data(), mover.size());
    std::memcpy(c.cache, cache.data(), cache.size());
    PortAction port;
    JumpAction(p, port);
    k.eq_bytes({c.proc, sizeof c.proc}, wantProcessor, "0x12dc5e0 whole processor", i);
    k.eq_bytes({c.mover, sizeof c.mover}, wantMover, "0x12dc5e0 entry mover", i);
    k.eq_bytes({c.cache, sizeof c.cache}, wantCache, "0x12dc5e0 callback cache", i);
    k.eq_bytes({a.metadata, sizeof a.metadata}, metadata, "0x12dc5e0 metadata unchanged", i);
    k.eq_bytes({a.message, sizeof a.message}, message, "0x12dc5e0 message unchanged", i);
    k.eq_bytes(c.log[0], c.log[1], "0x12dc5e0 fields/services/order", i);
  }
  std::fprintf(stderr, "0x12dc5e0 JumpAction: %d cases, %d gravity reads/%d missing, %d failed/%d partial reads, "
                      "%d facing mutations; whole processor/mover/cache/message/order compared\n",
               n, gravityReads, gravityMissing, failedReads, partialReads, callbacks);
  return k.report();
}
