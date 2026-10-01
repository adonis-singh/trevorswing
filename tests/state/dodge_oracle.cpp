// Oracle test of the traversal dodge outside its air motion (port/state/traversal_dodge.cpp), the originals from
// Spider-Man2.exe against the port on random states:
// - driver HeroStateTraversalDodgeLocal OnEnter 0x1388420, OnExit 0x13884f0 and vf50 0x1388550, with JumpLocal
//   OnEnter 0x12e82d0, OnExit 0x12e8050, vf50 0x12ed3b0 and Tracker_SetFallMode 0xf329f0 stubbed and the tails
//   0x11620e0 (HeroWebZipManager) and 0xf41820 (SwingPointHunter) real. Compares the driver (0x3d0 bytes), the
//   manager, HeroCameraManager +0x14c..+0x15b, hunter +0xfa84 and the velocity.
// - processor HeroStateTraversalDodge OnEnter 0x1387e10 (with the direction tag 0x119ed90 real), OnExit 0x1387ff0,
//   vf37 0x1388160 (with vf39 0x1388130) and vf30 0x1388140, every engine callee stubbed. Compares the processor
//   (0x4b8 bytes).
// Both compare the call logs. Needs the game files.
// Usage: state_dodge_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_dodge.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.6f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}

enum Call : uint32_t {
  kJumpEnter, kJumpExit, kFallMode, kTag, kProcEnter, kDodgeData, kMacroSet, kProcFlags, kModifier, kHandleId,
  kEntity, kCollision, kIgnore, kHandleGet, kLookup, kPin, kEvent, kProcExit, kResolve, kRelease, kContinue,
  kMacroClear, kUnignore, kChannel, kDodgeStart, kSpeed
};

constexpr size_t kDrv = 0x3d0, kHunter = 0xfa90, kProc = 0x4b8;

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t drv[kDrv] = {}, cache[0x300] = {}, cam[0x200] = {}, mgr[0x68] = {}, tracker[0x10] = {};
  alignas(16) uint8_t request[0xd0] = {};
  std::vector<uint8_t> hunter = std::vector<uint8_t>(kHunter);
  // What the stubbed JumpLocal OnEnter writes: the driver range it shares with the dodge.
  alignas(16) uint8_t baseWrites[kDrv - 0x340] = {};
  const void* next = nullptr;
  const void* registry = nullptr;
  const void* evClass = nullptr;
  float jumpVel[3] = {};
  // Processor side.
  alignas(16) uint8_t proc[kProc] = {}, pactor[0x10] = {}, pcache[0x300] = {}, graph[0x80] = {}, dodgeMgr[0x1d40] = {};
  alignas(16) uint8_t dodgeData[0x20] = {}, modComp[0x20] = {}, collision[0x10] = {}, entityObj[0x10] = {};
  alignas(16) uint8_t inst[0x10] = {}, comp[0x10] = {}, rope[0x10] = {}, preq[0xd0] = {}, ev[0x140] = {};
  alignas(16) float xf[16] = {};
  alignas(16) uint8_t procBaseWrites[0x498 - 0x400] = {};
  const void* macroVt[0x20] = {};
  const void* procVt[0x40] = {};
  uint8_t macro[0x10] = {};
  uint32_t modHandle = 0, entity = 0, instId = 0, handle = 0;
  bool entityExists = false, hasCollision = false, hasInst = false, compFound = false;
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

MSABI void s_jump_enter(void* drv, const void* request) {
  need(drv == c.drv && request == c.request);
  call(1, kJumpEnter);
  std::memcpy(c.drv + 0x340, c.baseWrites, sizeof c.baseWrites);
}
MSABI void s_jump_exit(void* drv, const void* next) {
  need(drv == c.drv && next == c.next);
  call(1, kJumpExit);
}
MSABI float* s_jump_vel(void* drv, float* out) {
  need(drv == c.drv);
  std::memcpy(out, c.jumpVel, 12);
  return out;
}
MSABI void s_fall_mode(void* tracker, uint64_t mode, uint64_t arg, uint64_t flip) {
  need(tracker == c.tracker);
  call(1, kFallMode), val(1, uint32_t(mode)), val(1, uint32_t(arg)), val(1, uint8_t(flip));
}

// Processor stubs.
MSABI void s_set_tag(void* graph, uint32_t var, uint32_t tag) {
  uint64_t g;
  std::memcpy(&g, c.pcache + 0x50, 8);
  need(uint64_t(graph) == g);
  call(1, kTag), val(1, var), val(1, tag);
}
MSABI void s_proc_enter(void* proc, const void* request) {
  need(proc == c.proc && request == c.preq);
  call(1, kProcEnter);
  std::memcpy(c.proc + 0x400, c.procBaseWrites, sizeof c.procBaseWrites);
}
MSABI void* s_dodge_data(void* mgr, uint64_t type) {
  need(mgr == c.dodgeMgr);
  call(1, kDodgeData), val(1, uint8_t(type));
  return c.dodgeData;
}
MSABI void s_macro_set(void* macro, uint64_t bits) {
  need(macro == c.macro);
  call(1, kMacroSet), val(1, uint32_t(bits));
}
MSABI void s_macro_clear(void* macro, uint64_t bits) {
  need(macro == c.macro);
  call(1, kMacroClear), val(1, uint32_t(bits));
}
MSABI void s_proc_flags(void* proc, uint64_t flags) {
  need(proc == c.proc);
  call(1, kProcFlags), val(1, uint32_t(flags));
}
MSABI void* s_modifier(void* actor, float a, float b, float t) {
  need(actor == c.pactor);
  call(1, kModifier), val(1, a), val(1, b), val(1, t);
  return c.modComp;
}
MSABI uint32_t* s_handle_id(const void* h, uint32_t* out) {
  need(h == c.preq + 0x9c);
  call(1, kHandleId);
  *out = c.entity;
  return out;
}
MSABI void* s_entity(const uint32_t* h) {
  need(h == reinterpret_cast<const uint32_t*>(c.proc + 0x4a4));
  call(1, kEntity), val(1, *h);
  return c.entityExists ? c.entityObj : nullptr;
}
MSABI void* s_collision(void* actor) {
  need(actor == c.pactor);
  call(1, kCollision);
  return c.hasCollision ? c.collision : nullptr;
}
MSABI void s_ignore(void* obj, uint64_t id) {
  need(obj == c.collision);
  call(1, kIgnore), val(1, uint32_t(id));
}
MSABI void s_unignore(void* obj, uint64_t id) {
  need(obj == c.collision);
  call(1, kUnignore), val(1, uint32_t(id));
}
MSABI uint32_t* s_handle_get(void* h, uint32_t* out, uint64_t a) {
  need(h == c.graph + 0x70);
  call(1, kHandleGet), val(1, uint32_t(a));
  *out = c.instId;
  return out;
}
MSABI void* s_lookup(void* registry, uint64_t id) {
  need(registry == c.registry);
  call(1, kLookup), val(1, uint32_t(id));
  return c.hasInst ? c.inst : nullptr;
}
MSABI void s_pin(void* inst, uint64_t var, uint64_t on) {
  need(inst == c.inst);
  call(1, kPin), val(1, uint32_t(var)), val(1, uint8_t(on));
}
MSABI const uint32_t* s_self_handle(void* proc, uint32_t*) {
  need(proc == c.proc);
  return &c.handle;
}
MSABI void* s_event(const void* cls, uint64_t hash, uint64_t handle, uint64_t a4, uint64_t a5, uint64_t a6,
                    uint64_t a7, uint64_t a8, uint64_t a9, float a10, float a11, uint64_t a12, uint64_t a13) {
  need(cls == c.evClass);
  call(1, kEvent), val(1, uint32_t(hash)), val(1, uint32_t(handle)), val(1, a4), val(1, uint32_t(a5)),
      val(1, uint8_t(a6)), val(1, a7), val(1, uint32_t(a8)), val(1, uint8_t(a9)), val(1, a10), val(1, a11),
      val(1, a12), val(1, a13);
  return c.ev;
}
MSABI void s_proc_exit(void* proc) {
  need(proc == c.proc);
  call(1, kProcExit);
  std::memcpy(c.proc + 0x400, c.procBaseWrites, sizeof c.procBaseWrites);
}
MSABI void* s_resolve(const uint32_t* h) {
  need(h == reinterpret_cast<const uint32_t*>(c.proc + 0x4a0));
  call(1, kResolve), val(1, *h);
  return c.compFound ? c.comp : nullptr;
}
MSABI void s_release(void* comp, uint64_t a) {
  need(comp == c.comp);
  call(1, kRelease), val(1, uint32_t(a));
}
MSABI void s_continue(void* mgr) {
  need(mgr == c.dodgeMgr);
  call(1, kContinue);
}
MSABI void s_channel(void* rope, uint64_t a, uint64_t b) {
  need(rope == c.rope);
  call(1, kChannel), val(1, uint32_t(a)), val(1, uint32_t(b));
}
MSABI void s_dodge_start(void* mgr, uint64_t type, uint64_t r8, const float* dir, uint64_t flag) {
  need(mgr == c.dodgeMgr && dir == reinterpret_cast<const float*>(c.proc + 0x4a8));
  call(1, kDodgeStart), val(1, uint32_t(type)), val(1, uint32_t(r8)), put_bytes(1, dir, 12), val(1, uint8_t(flag));
}
MSABI void s_speed(void* graph, float s, uint64_t layer) {
  uint64_t g;
  std::memcpy(&g, c.pcache + 0x50, 8);
  need(uint64_t(graph) == g);
  call(1, kSpeed), val(1, s), val(1, uint32_t(layer));
}

struct ProcPort final : DodgeProcCalls, DodgeProcExitCalls, DodgeStartCalls, DodgeRateCalls {
  const float* identity;
  bool hasXf = false, hasGraph = false, hasMgr = false, hasMacro = false, hasRope = false;
  Mat3 ActorRows() override {
    const float* m = hasXf ? c.xf : identity;
    Mat3 rows;
    for (int j = 0; j < 3; ++j) rows.r[j] = {m[4 * j], m[4 * j + 1], m[4 * j + 2]};
    return rows;
  }
  void SetTag(uint32_t var, uint32_t tag) override { call(0, kTag), val(0, var), val(0, tag); }
  void JumpOnEnter() override {
    call(0, kProcEnter);
    std::memcpy(c.proc + 0x400, c.procBaseWrites, sizeof c.procBaseWrites);
  }
  uint64_t DodgeDataOf(uint8_t type) override { return call(0, kDodgeData), val(0, type), uint64_t(c.dodgeData); }
  void MacroSet(uint32_t bits) override { call(0, kMacroSet), val(0, bits); }
  void ProcFlags(uint32_t flags) override { call(0, kProcFlags), val(0, flags); }
  uint32_t DamageModifier(float a, float b, float t) override {
    call(0, kModifier), val(0, a), val(0, b), val(0, t);
    return c.modHandle;
  }
  uint32_t HandleId(const uint8_t* h) override {
    need(h == c.preq + 0x9c);
    return call(0, kHandleId), c.entity;
  }
  bool EntityExists(uint32_t h) override { return call(0, kEntity), val(0, h), c.entityExists; }
  bool CollisionObject() override { return call(0, kCollision), c.hasCollision; }
  void Ignore(uint32_t h) override { call(0, kIgnore), val(0, h); }
  bool HasGraph() override { return hasGraph; }
  void PinTag(uint32_t var) override {
    call(0, kHandleGet), val(0, 0u);
    call(0, kLookup), val(0, c.instId);
    if (c.hasInst) call(0, kPin), val(0, var), val(0, uint8_t(1));
  }
  void Sound(uint32_t hash) override {
    call(0, kEvent), val(0, hash), val(0, c.handle), val(0, uint64_t(0)), val(0, 0u), val(0, uint8_t(0)),
        val(0, uint64_t(0)), val(0, 0u), val(0, uint8_t(1)), val(0, 0.0f), val(0, 0.0f), val(0, uint64_t(0)),
        val(0, uint64_t(0));
  }
  void JumpOnExit() override {
    call(0, kProcExit);
    std::memcpy(c.proc + 0x400, c.procBaseWrites, sizeof c.procBaseWrites);
  }
  void Release(uint32_t h) override {
    call(0, kResolve), val(0, h);
    if (c.compFound) call(0, kRelease), val(0, 0u);
  }
  bool HasDodgeManager() override { return hasMgr; }
  void DodgeContinue() override { call(0, kContinue); }
  bool HasMacro() override { return hasMacro; }
  void MacroClear(uint32_t bits) override { call(0, kMacroClear), val(0, bits); }
  void Unignore(uint32_t h) override { call(0, kUnignore), val(0, h); }
  bool HasRope() override { return hasRope; }
  void ExitChannel(uint32_t a, uint32_t b) override { call(0, kChannel), val(0, a), val(0, b); }
  uint32_t DodgeManagerActive() override { uint32_t v; std::memcpy(&v, c.dodgeMgr + 0x1d30, 4); return v; }
  void DodgeStart(uint32_t type, const Vec3& dir) override {
    call(0, kDodgeStart), val(0, type), val(0, 0u), put_bytes(0, &dir, 12), val(0, uint8_t(1));
  }
  void SetGraphSpeed(float s) override { call(0, kSpeed), val(0, s), val(0, 0u); }
};

struct Port final : DodgeEnterCalls, DodgeLeaveCalls {
  bool hasCam = false, hasHunter = false;
  void JumpOnEnter() override {
    call(0, kJumpEnter);
    std::memcpy(c.drv + 0x340, c.baseWrites, sizeof c.baseWrites);
  }
  void TrackerFallMode0() override { call(0, kFallMode), val(0, 0u), val(0, 0u), val(0, uint8_t(0)); }
  zip::WebZipManager& ZipManager() override { return *reinterpret_cast<zip::WebZipManager*>(c.mgr + 0x48); }
  void JumpOnExit() override { call(0, kJumpExit); }
  void CameraHintClear() override {
    if (hasCam) std::memset(c.cam + 0x14c, 0, 13);
  }
  void HunterVelocityOverride() override {
    if (hasHunter) c.hunter[0xfa84] = 1;
  }
};

uint32_t st_u32(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return v;
}

uint32_t count(Rng& r) {
  switch (r.next() % 4) {
    case 0: return 0;
    case 1: return uint32_t(r.next() % 3);
    case 2: return uint32_t(-1 - int(r.next() % 3));
    default: return uint32_t(r.next());
  }
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_dodge_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x12e82d0, (const void*)&s_jump_enter);
  o.exe.patch_jump(0x12e8050, (const void*)&s_jump_exit);
  o.exe.patch_jump(0xf329f0, (const void*)&s_fall_mode);
  o.exe.patch_jump(0x12ed3b0, (const void*)&s_jump_vel);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x1388420);
  auto o_exit = o.fn<MSABI void (*)(void*, const void*)>(0x13884f0);
  auto o_vf50 = o.fn<MSABI float* (*)(void*, float*)>(0x1388550);

  const std::pair<uint32_t, const void*> procStubs[] = {
      {0x28ce990, (const void*)&s_set_tag},    {0x12db620, (const void*)&s_proc_enter},
      {0x1086810, (const void*)&s_dodge_data}, {0x119e120, (const void*)&s_proc_flags},
      {0xbdd8d0, (const void*)&s_modifier},    {0x34d2e50, (const void*)&s_handle_id},
      {0x28a8970, (const void*)&s_entity},     {0x2be4170, (const void*)&s_collision},
      {0x2bd6dd0, (const void*)&s_ignore},     {0x2bd7490, (const void*)&s_unignore},
      {0x28d2480, (const void*)&s_handle_get}, {0x28b6720, (const void*)&s_lookup},
      {0x28daca0, (const void*)&s_pin},        {0x29ba730, (const void*)&s_self_handle},
      {0x2a3eea0, (const void*)&s_event},      {0x12dc930, (const void*)&s_proc_exit},
      {0x29bd7b0, (const void*)&s_resolve},    {0x29ba570, (const void*)&s_release},
      {0x1089220, (const void*)&s_continue},   {0xab2650, (const void*)&s_channel},
      {0x1088d40, (const void*)&s_dodge_start}, {0x28ce590, (const void*)&s_speed}};
  for (auto& [rva, fn] : procStubs) o.exe.patch_jump(rva, fn);
  c.registry = &o.exe.ref<uint8_t>(0xba9da60);
  c.evClass = &o.exe.ref<uint8_t>(0xbb51c20);
  c.macroVt[0x50 / 8] = (const void*)&s_macro_set;
  c.macroVt[0x58 / 8] = (const void*)&s_macro_clear;
  put<uint64_t>(c.macro, uint64_t(c.macroVt));
  c.procVt[0x138 / 8] = &o.exe.ref<uint8_t>(0x1388130);
  auto o_penter = o.fn<MSABI void (*)(void*, const void*)>(0x1387e10);
  auto o_pexit = o.fn<MSABI void (*)(void*)>(0x1387ff0);
  auto o_vf37 = o.fn<MSABI void (*)(void*)>(0x1388160);
  auto o_vf30 = o.fn<MSABI void (*)(void*)>(0x1388140);
  ProcPort pport;
  pport.identity = &o.exe.ref<float>(0xa019980);
  int n_ignore = 0, n_pin = 0, n_start = 0;
  alignas(16) uint8_t pstart[kProc], pwant[kProc];

  int n_lock = 0, n_nocam = 0, n_nohunter = 0;
  alignas(16) uint8_t start[kDrv], want[kDrv], mgrStart[0x68], mgrWant[0x68], camStart[0x10], camWant[0x10];
  for (int i = 0; i < n; ++i) {
    for (size_t b = 0; b < kDrv; b++) c.drv[b] = uint8_t(r.next());
    for (auto& b : c.request) b = uint8_t(r.next());
    for (auto& b : c.baseWrites) b = uint8_t(r.next());
    for (auto& b : c.mgr) b = uint8_t(r.next());
    for (size_t b = 0x14c; b < 0x15c; b++) c.cam[b] = uint8_t(r.next());
    c.hunter[0xfa84] = uint8_t(r.next());
    zip::WebZipManager& m = *reinterpret_cast<zip::WebZipManager*>(c.mgr + 0x48);
    m.c48 = count(r), m.c4c = count(r), m.c50 = count(r);
    m.lockout = r.chance(20) ? ext(r) : r.uni(-1, 2);
    const bool hasCam = r.chance(90), hasHunter = r.chance(90);
    put<uint64_t>(c.drv + 0x128, uint64_t(c.cache));
    put<uint64_t>(c.cache + 0x108, hasCam ? uint64_t(c.cam) : 0);
    put<uint64_t>(c.cache + 0x250, uint64_t(c.tracker));
    put<uint64_t>(c.cache + 0x260, uint64_t(c.mgr));
    put<uint64_t>(c.cache + 0x280, hasHunter ? uint64_t(c.hunter.data()) : 0);
    c.next = reinterpret_cast<const void*>(r.next());
    Port port;
    port.hasCam = hasCam, port.hasHunter = hasHunter;

    // OnEnter.
    for (int who = 0; who < 2; ++who) c.log[who].clear();
    std::memcpy(start, c.drv, kDrv);
    std::memcpy(mgrStart, c.mgr, sizeof mgrStart);
    o_enter(c.drv, c.request);
    std::memcpy(want, c.drv, kDrv);
    std::memcpy(mgrWant, c.mgr, sizeof mgrWant);
    std::memcpy(c.drv, start, kDrv);
    std::memcpy(c.mgr, mgrStart, sizeof mgrStart);
    DodgeOnEnter(c.drv[0x362], *reinterpret_cast<DodgeTail*>(c.drv + 0x3a0), c.request, port);
    k.eq_bytes({c.drv, kDrv}, {want, kDrv}, "0x1388420 driver", i);
    k.eq_bytes({c.mgr, sizeof mgrWant}, {mgrWant, sizeof mgrWant}, "0x1388420 zip manager", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1388420 calls", i);
    n_lock += std::memcmp(mgrStart + 0x54, mgrWant + 0x54, 4) != 0;

    // OnExit.
    for (int who = 0; who < 2; ++who) c.log[who].clear();
    std::memcpy(start, c.drv, kDrv);
    std::memcpy(camStart, c.cam + 0x14c, 0x10);
    const uint8_t hunterStart = c.hunter[0xfa84];
    o_exit(c.drv, c.next);
    std::memcpy(want, c.drv, kDrv);
    std::memcpy(camWant, c.cam + 0x14c, 0x10);
    const uint8_t hunterWant = c.hunter[0xfa84];
    std::memcpy(c.drv, start, kDrv);
    std::memcpy(c.cam + 0x14c, camStart, 0x10);
    c.hunter[0xfa84] = hunterStart;
    DodgeOnExit(port);
    k.eq_bytes({c.drv, kDrv}, {want, kDrv}, "0x13884f0 driver", i);
    k.eq_bytes({c.cam + 0x14c, 0x10}, {camWant, 0x10}, "0x13884f0 HeroCameraManager +0x14c", i);
    k.eq_u32(c.hunter[0xfa84], hunterWant, "0x13884f0 hunter +0xfa84", i);
    k.eq_bytes(c.log[0], c.log[1], "0x13884f0 calls", i);

    // vf50, on the driver OnEnter left or with a random velocity.
    if (r.chance(50))
      for (int j = 0; j < 3; ++j) put<float>(c.drv + 0x3c0 + 4 * j, r.chance(10) ? ext(r) : r.uni(-30, 30));
    for (float& v : c.jumpVel) v = r.chance(10) ? ext(r) : r.uni(-60, 60);
    std::memcpy(start, c.drv, kDrv);
    float velWant[3];
    need(o_vf50(c.drv, velWant) == velWant);
    k.eq_bytes({c.drv, kDrv}, {start, kDrv}, "0x1388550 driver", i);
    const Vec3 vel = DodgeVf50({c.jumpVel[0], c.jumpVel[1], c.jumpVel[2]}, *reinterpret_cast<const DodgeTail*>(c.drv + 0x3a0));
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&vel), 12}, {reinterpret_cast<const uint8_t*>(velWant), 12}, "0x1388550 velocity", i);
    n_nocam += !hasCam;

    // Processor.
    for (auto& b : c.proc) b = uint8_t(r.next());
    for (auto& b : c.preq) b = uint8_t(r.next());
    for (auto& b : c.procBaseWrites) b = uint8_t(r.next());
    for (auto& b : c.dodgeData) b = uint8_t(r.next());
    for (int j = 0; j < 3; ++j) put<float>(c.preq + 0xa4 + 4 * j, r.chance(10) ? ext(r) : r.uni(-1, 1));
    for (float& f : c.xf) f = r.uni(-1, 1);
    pport.hasXf = r.chance(90), pport.hasGraph = r.chance(90), pport.hasMgr = r.chance(90);
    pport.hasMacro = r.chance(90), pport.hasRope = r.chance(80);
    c.entityExists = r.chance(60), c.hasCollision = r.chance(80), c.hasInst = r.chance(70), c.compFound = r.chance(70);
    c.modHandle = uint32_t(r.next()), c.entity = uint32_t(r.next()), c.instId = uint32_t(r.next());
    c.handle = uint32_t(r.next());
    put<uint32_t>(c.modComp + 0x1c, c.modHandle);
    put<uint32_t>(c.dodgeMgr + 0x1d30, r.chance(50) ? 0 : uint32_t(r.next()));
    put<uint64_t>(c.proc, uint64_t(c.procVt));
    put<uint64_t>(c.proc + 0x10, uint64_t(c.pactor));
    put<uint64_t>(c.proc + 0xf0, uint64_t(c.pcache));
    put<uint64_t>(c.pactor, pport.hasXf ? uint64_t(c.xf) : 0);
    put<uint64_t>(c.pcache + 0x50, pport.hasGraph ? uint64_t(c.graph) : 0);
    put<uint64_t>(c.pcache + 0xa8, pport.hasMacro ? uint64_t(c.macro) : 0);
    put<uint64_t>(c.pcache + 0x168, pport.hasMgr ? uint64_t(c.dodgeMgr) : 0);
    put<uint64_t>(c.pcache + 0x2e8, pport.hasRope ? uint64_t(c.rope) : 0);
    // OnEnter dereferences the macro state and the dodge manager unchecked.
    put<uint64_t>(c.pcache + 0xa8, uint64_t(c.macro));
    put<uint64_t>(c.pcache + 0x168, uint64_t(c.dodgeMgr));
    auto procTail = [] { return reinterpret_cast<DodgeProcTail*>(c.proc + 0x498); };
    auto f458 = [] { return reinterpret_cast<uint32_t*>(c.proc + 0x458); };

    for (int who = 0; who < 2; ++who) c.log[who].clear();
    std::memcpy(pstart, c.proc, kProc);
    o_penter(c.proc, c.preq);
    std::memcpy(pwant, c.proc, kProc);
    std::memcpy(c.proc, pstart, kProc);
    DodgeProcOnEnter(*f458(), *procTail(), c.preq, pport);
    k.eq_bytes({c.proc, kProc}, {pwant, kProc}, "0x1387e10 processor", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1387e10 calls", i);
    n_ignore += c.entityExists && c.hasCollision;
    n_pin += pport.hasGraph && c.hasInst;

    put<uint64_t>(c.pcache + 0xa8, pport.hasMacro ? uint64_t(c.macro) : 0);
    put<uint64_t>(c.pcache + 0x168, pport.hasMgr ? uint64_t(c.dodgeMgr) : 0);
    for (int who = 0; who < 2; ++who) c.log[who].clear();
    std::memcpy(pstart, c.proc, kProc);
    o_pexit(c.proc);
    std::memcpy(pwant, c.proc, kProc);
    std::memcpy(c.proc, pstart, kProc);
    DodgeProcOnExit(*procTail(), pport);
    k.eq_bytes({c.proc, kProc}, {pwant, kProc}, "0x1387ff0 processor", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1387ff0 calls", i);

    put<uint64_t>(c.pcache + 0x168, uint64_t(c.dodgeMgr));
    for (int who = 0; who < 2; ++who) c.log[who].clear();
    o_vf37(c.proc);
    o_vf30(c.proc);
    DodgeProcStart(*procTail(), pport);
    DodgeProcRate(pport);
    k.eq_bytes(c.log[0], c.log[1], "0x1388160 / 0x1388140 calls", i);
    n_start += st_u32(c.dodgeMgr + 0x1d30) == 0;
    n_nohunter += !hasHunter;
  }
  std::fprintf(stderr, "0x1388420: %d lockout changes; 0x13884f0: %d without a camera, %d without a hunter\n", n_lock,
               n_nocam, n_nohunter);
  std::fprintf(stderr, "0x1387e10: %d entities ignored, %d direction tags pinned; 0x1388160: %d dodge starts\n", n_ignore,
               n_pin, n_start);
  return k.report();
}
