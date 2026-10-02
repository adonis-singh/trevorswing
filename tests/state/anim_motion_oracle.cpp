// Oracle test of HeroStateAnimMotion and HeroStateRollLand (port/state/anim_motion.cpp) on random object bytes and
// callee answers. AnimMotionLocal: enter vf11 0x12c4bc0, transitions vf12 0x12c4ee0 (with the JumpLand data
// 0x12e5f60 and the Fall request 0x1134e30 real), vf19 0x12c53a0, vf20 0x12c55f0, vf22 0x12c5620, vf23 0x12c5680,
// events 0x12c5b50 / 0x12c5b20. RollLandLocal: reset vf10 0x12fc530, enter vf11 0x12fc560, exit vf13 0x12fc6b0,
// vf19..vf23 0x12fc6c0..0x12fc810, events 0x12fc9e0 / 0x12fca00. Processors: AnimMotion enter vf11 0x12c4760, exit
// vf13 0x12c48a0, RollLand reset vf10 0x12fc160, exit vf13 0x12fc340. Every other callee is a logging stub; the
// clip events come from stub constructors and decoders. Compares the result, the call logs and the driver,
// processor, camera, [cache+0xd8] and mover bytes.
// Needs the game files. Usage: state_anim_motion_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_anim_motion.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN, -NAN, 1e-41f};
  return k[r.next() % 12];
}
float val(Rng& r, float a, float b) { return r.chance(15) ? ext(r) : r.uni(a, b); }
float near(Rng& r, float t, float w) { return r.chance(10) ? t : r.chance(5) ? ext(r) : r.uni(t - w, t + w); }

enum Call : uint32_t {
  kBaseEnter, kTag, kGraphClip, kCurrent, kLookup, kClipVar, kRelease, kVf19, kSubscribe, kRange, kFind, kGraphTime,
  kVf20, kVf21, kVf22, kVf23, kTm, kVel, kActorPos, kReqJL, kIndoors, kInitDriver, kBaseExit, kCamTag, kStateEnter,
  kProcExit, kGraphVar, kGraphFloat, kRequest, kRate, kInitProc, kSetFlag, kClearFlag, kProcFlags, kEvent, kPlace,
  kRestart, kB8, kIsA, kTime7a0, kSetTime, kCount
};

constexpr uint32_t kSlots[] = {0x6f8, 0x700, 0xb0, 0x70, 0x68, 0x6f0, 0x810, 0x270, 0x2a8};
constexpr int kNoSlot = 0x7fff;
constexpr uint32_t kClipH = 0x5150, kCurH = 0x6160;
constexpr uint32_t kJumpKey = 0x4e54fa8f;

struct Ctx {
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  int took[0x820 / 8] = {};
  const uint8_t* base;
  // Answers.
  int taker;
  bool clipOk, strafe, vf20, vf21, vf22, vf23, reqOk, indoors, isStrafe, isStrafeStand;
  bool rngOk[2], payload[2];
  float gt, gt7a0, rngStart[2], range[3];
  ClipEventFields def[2], dec[2];
  int lastKind;
  uint32_t evType;
  uint8_t baseByte;
  Vec3 vel, apos;
  const void* drvVt[0x20] = {};
  const void* tmVt[0x110] = {};
  const void* moverVt[0x20] = {};
  const void* reqVt[0x10] = {};
  const void* flagsVt[0x10] = {};
  const void* b8Vt[0x110] = {};
  const void* evVt[0x10] = {};
  const void* msgVt[0x10] = {};
  alignas(16) uint8_t drv[0x190] = {}, proc[0x180] = {}, data[0x84] = {}, actorObj[0x10] = {}, xform[0x40] = {},
                      tm[0x10] = {}, cache[0x130] = {}, graph[0x100] = {}, cam[0x90] = {}, d8[0x750] = {},
                      mover[0x780] = {}, clip[0x408] = {}, reqObj[0x10] = {}, lock128[0x70] = {}, flags[0x10] = {},
                      b8[0x10] = {}, ev[0x150] = {}, rng[2][0x10] = {}, next[0x10] = {}, effect[0x10] = {};
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) {
  val(who, uint32_t(k));
  if (who) c.cnt[k]++;
}
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
uint64_t rva(const void* p) { return uint64_t(static_cast<const uint8_t*>(p) - c.base); }

bool tm(int who, uint32_t slot) {
  call(who, kTm), val(who, slot);
  const bool took = int(slot) == c.taker;
  if (who && took) c.took[slot / 8]++;
  return took;
}
void logTag(int who, const char* name) { call(who, kTag), put_bytes(who, name, std::strlen(name)); }
uint64_t tagOf(const char* name) {
  uint64_t h = 0xcbf29ce484222325ull;
  for (const char* p = name; *p; ++p) h = (h ^ uint8_t(*p)) * 0x100000001b3ull;
  return h;
}
void logSubscribe(int who, uint64_t fn, uint64_t key) {
  call(who, kSubscribe), val(who, fn), val(who, uint64_t(0)), val(who, 0u), val(who, key), val(who, uint64_t(0));
  val(who, 0x10101u);
}
// JumpLand data bytes the constructors leave unwritten: +0x1d..+0x20, +0x3b..+0x3e, +0x5b.
void logJumpLand(int who, const void* p) {
  uint8_t b[0x5c];
  std::memcpy(b, p, sizeof b);
  std::memset(b + 0x1d, 0, 4);
  std::memset(b + 0x3b, 0, 4);
  b[0x5b] = 0;
  put_bytes(who, b, sizeof b);
}
// The Fall request bytes 0x1134e30 leaves unwritten: +0x15..+0x17, +0x55..+0x57, +0x99's high nibble, +0x9a..+0x9f.
void logFall(int who, const void* p) {
  uint8_t b[0xa0];
  std::memcpy(b, p, sizeof b);
  std::memset(b + 0x15, 0, 3);
  std::memset(b + 0x55, 0, 3);
  b[0x99] &= 0x0f;
  std::memset(b + 0x9a, 0, 6);
  put_bytes(who, b, sizeof b);
}
void logStrafe(int who, const void* p) {
  uint8_t b[0x16];
  std::memcpy(b, p, sizeof b);
  b[2] = b[3] = b[0xa] = b[0xb] = 0;
  put_bytes(who, b, sizeof b);
}
void logJumpData(int who, const void* p) {
  SwingJumpData m;
  std::memcpy(&m, p, sizeof m);
  m.pad3f = 0;
  put_bytes(who, &m, sizeof m);
}

// ---- the original's callees ----
MSABI void s_baseEnterD(uint8_t* d, const uint8_t* data) {
  need(d == c.drv && data == c.data);
  call(1, kBaseEnter), d[0x20] = c.baseByte, d[0x17e] = c.baseByte;
}
MSABI uint64_t s_tag(const char* name) { return logTag(1, name), tagOf(name); }
MSABI uint32_t* s_graphClip(void* g, uint32_t* h, uint32_t anim, uint64_t z) {
  need(g == c.graph && uint32_t(z) == 0);
  call(1, kGraphClip), val(1, anim);
  *h = kClipH;
  return h;
}
MSABI uint32_t* s_handleGet(uint8_t* at, uint32_t* h, uint64_t) {
  need(at == c.graph + 0x70);
  call(1, kCurrent);
  *h = kCurH;
  return h;
}
MSABI const uint8_t* s_registry(void* reg, uint32_t h) {
  need(rva(reg) == 0xba9da60);
  call(1, kLookup), val(1, h);
  return c.clipOk ? c.clip : nullptr;
}
MSABI uint8_t* s_clipX(uint8_t* clip) { return need(clip == c.clip), clip + 0x10; }
MSABI void s_clipVar(uint8_t* x, uint32_t name, uint32_t v) {
  need(x == c.clip + 0x10);
  call(1, kClipVar), val(1, name), val(1, v);
}
MSABI void s_release(void* g, uint32_t h) { need(g == c.graph), call(1, kRelease), val(1, h); }
MSABI void s_vf19(void* d, const uint8_t* clip) { need(d == c.drv), call(1, kVf19), val(1, clip == c.clip); }
MSABI void s_subscribe(uint8_t* d, const uint8_t* desc) {
  need(d == c.drv);
  logSubscribe(1, get<uint64_t>(desc), get<uint64_t>(desc + 0x18));
  need(get<uint64_t>(desc + 8) == 0 && get<uint32_t>(desc + 0x10) == 0 && get<uint64_t>(desc + 0x20) == 0 &&
       get<uint32_t>(desc + 0x28) == 0x10101);
}
float rangeOf(uint32_t key) { return key == 0x3bff28c9 ? c.range[0] : key == 0x2d62526c ? c.range[1] : c.range[2]; }
MSABI float s_range(void* actor, const uint8_t* clip, uint32_t key) {
  need(actor == c.actorObj && (clip == c.clip || clip == nullptr));
  call(1, kRange), val(1, key), val(1, clip != nullptr);
  return rangeOf(key);
}
MSABI uint8_t* s_find(void* actor, const uint8_t* clip, uint32_t key) {
  need(actor == c.actorObj && clip == c.clip);
  call(1, kFind), val(1, key);
  const int i = key == kJumpKey ? 0 : 1;
  return c.rngOk[i] ? c.rng[i] : nullptr;
}
void evInit(uint8_t* ev, int kind) {
  put64(ev, c.evVt);
  put(ev + 0x144, c.def[kind].anim);
  ev[0x148] = c.def[kind].f148, ev[0x149] = c.def[kind].f149;
  c.lastKind = kind;
}
MSABI void s_ctorJump(uint8_t* ev) { evInit(ev, 0); }
MSABI void s_ctorIdle(uint8_t* ev) { evInit(ev, 1); }
MSABI uint64_t s_zero() { return 0; }
MSABI void s_nop() {}
MSABI uint32_t s_evType(void*) { return c.evType; }
MSABI void s_decode(uint8_t* ev, void*, uint64_t, uint64_t) {
  const ClipEventFields& f = c.dec[c.lastKind];
  put(ev + 0x144, f.anim);
  ev[0x148] = f.f148, ev[0x149] = f.f149;
}
MSABI float s_graphTime(void* g, uint64_t z) {
  need(g == c.graph && uint32_t(z) == 0);
  return call(1, kGraphTime), c.gt;
}
MSABI bool s_drvVf20(void* d, uint8_t ended, float t) {
  need(d == c.drv);
  return call(1, kVf20), val(1, ended), val(1, t), c.vf20;
}
MSABI bool s_drvVf21(void* d) { return need(d == c.drv), call(1, kVf21), c.vf21; }
MSABI bool s_drvVf22(void* d) { return need(d == c.drv), call(1, kVf22), c.vf22; }
MSABI bool s_drvVf23(void* d, uint8_t a) { return need(d == c.drv), call(1, kVf23), val(1, a), c.vf23; }
MSABI float* s_vel(void* m, float* out, uint8_t arg) {
  need(m == c.mover);
  call(1, kVel), val(1, arg);
  std::memcpy(out, &c.vel, 12);
  return out;
}
MSABI const float* s_actorPos(void* d) { return need(d == c.drv), call(1, kActorPos), &c.apos.x; }
MSABI bool s_reqJL(void* o, const uint8_t* cls, const uint8_t* data) {
  need(o == c.reqObj && rva(cls) == 0xb246af0);
  call(1, kReqJL), logJumpLand(1, data);
  return c.reqOk;
}
MSABI bool s_indoors(void* t) { return need(t == c.tm), call(1, kIndoors), c.indoors; }
MSABI void s_initDriver(uint8_t* d) { need(d == c.drv), call(1, kInitDriver), d[0x20] = c.baseByte; }
MSABI void s_baseExit(uint8_t* d) { need(d == c.drv), call(1, kBaseExit), d[0x20] = c.baseByte; }
MSABI void s_camTag(void* cam, const char* name) { need(cam == c.cam), call(1, kCamTag), logTag(1, name); }

MSABI bool s_tm6f8(void* t, uint32_t a, uint32_t b) { return need(t == c.tm), val(1, a), val(1, b), tm(1, 0x6f8); }
MSABI bool s_tm700(void* t, uint32_t a, uint32_t b, uint32_t d) {
  return need(t == c.tm), val(1, a), val(1, b), val(1, d), tm(1, 0x700);
}
MSABI bool s_tm810(void* t, uint32_t a, uint32_t b, uint32_t d) {
  return need(t == c.tm), val(1, a), val(1, b), val(1, d), tm(1, 0x810) || c.strafe;
}
MSABI bool s_tmb0(void* t, const float* v, uint32_t a, const uint8_t* req) {
  need(t == c.tm && req != nullptr);
  put_bytes(1, v, 12), val(1, a), logFall(1, req);
  return tm(1, 0xb0);
}
MSABI bool s_tm270(void* t) { return need(t == c.tm), tm(1, 0x270); }
MSABI bool s_tm6f0(void* t, const uint8_t* s) { return need(t == c.tm), logStrafe(1, s), tm(1, 0x6f0); }
MSABI bool s_tm2a8(void* t, uint8_t type, uint32_t flags, const void* dir, const void* data, float w) {
  need(t == c.tm);
  val(1, type), val(1, flags), val(1, dir != nullptr), val(1, data != nullptr), val(1, w);
  if (data) logJumpData(1, data);
  return tm(1, 0x2a8);
}
MSABI bool s_tm68(void* t, uint8_t a, uint32_t b, uint32_t d, uint8_t bit, uint32_t anim, uint64_t q, float one,
                  uint8_t e, uint8_t f, uint8_t g, uint8_t h, float z, uint8_t i) {
  need(t == c.tm);
  val(1, a), val(1, b), val(1, d), val(1, bit), val(1, anim), val(1, q), val(1, one);
  val(1, e), val(1, f), val(1, g), val(1, h), val(1, z), val(1, i);
  return tm(1, 0x68);
}
MSABI bool s_tm70(void* t, uint32_t mode, uint32_t b, uint32_t d, uint8_t e, uint32_t h1, uint32_t h2, uint32_t h3,
                  float f1, uint8_t g, uint32_t h, float f2) {
  need(t == c.tm);
  val(1, mode), val(1, b), val(1, d), val(1, e), val(1, h1), val(1, h2), val(1, h3), val(1, f1), val(1, g);
  val(1, h), val(1, f2);
  return tm(1, 0x70);
}

MSABI void s_stateEnter(uint8_t* p, const uint8_t* data) {
  need(p == c.proc && data == c.data);
  call(1, kStateEnter), p[0x20] = c.baseByte;
}
MSABI void s_procExit(uint8_t* p) { need(p == c.proc), call(1, kProcExit), p[0x20] = c.baseByte; }
MSABI void s_graphVar(void* g, uint32_t name, uint32_t v) {
  need(g == c.graph);
  call(1, kGraphVar), val(1, name), val(1, v);
}
MSABI void s_graphFloat(void* g, uint32_t name, float v) {
  need(g == c.graph);
  call(1, kGraphFloat), val(1, name), val(1, v);
}
MSABI void s_request(void* g, void* out, uint32_t anim, uint64_t r9, float f, uint64_t q) {
  need(g == c.graph && out != nullptr);
  call(1, kRequest), val(1, anim), val(1, uint32_t(r9)), val(1, f), val(1, q);
}
MSABI void s_rate(void* g, float rate, uint32_t z) { need(g == c.graph), call(1, kRate), val(1, rate), val(1, z); }
MSABI void s_initProc(uint8_t* p) { need(p == c.proc), call(1, kInitProc), p[0x20] = c.baseByte; }
MSABI void s_setFlag(void* f, uint32_t bit) { need(f == c.flags), call(1, kSetFlag), val(1, bit); }
MSABI void s_clearFlag(void* f, uint32_t bit) { need(f == c.flags), call(1, kClearFlag), val(1, bit); }
MSABI void s_procFlags(void* p, uint32_t v) { need(p == c.proc), call(1, kProcFlags), val(1, v); }
MSABI uint32_t* s_handle(void* p, uint32_t* out) { return need(p == c.proc), *out = 0x777, out; }
MSABI void* s_event(void* sys, uint32_t id, uint32_t handle) {
  need(rva(sys) == 0xbb51c20 && handle == 0x777);
  call(1, kEvent), val(1, id);
  return c.effect;
}
MSABI void s_place(void* e, const void* pos, const void* basis) {
  need(e == c.effect && pos != nullptr && basis != nullptr);
  call(1, kPlace);
}
MSABI void s_restart(void* g, uint32_t z) { need(g == c.graph), call(1, kRestart), val(1, z); }
MSABI void s_b8(void* o) { need(o == c.b8), call(1, kB8); }
MSABI bool s_isA(void* n, const uint8_t* cls) {
  need(n == c.next);
  call(1, kIsA), val(1, rva(cls));
  return rva(cls) == 0xb24a730 ? c.isStrafe : c.isStrafeStand;
}
MSABI float s_time7a0(void* g, uint64_t z) {
  need(g == c.graph && uint32_t(z) == 0);
  return call(1, kTime7a0), c.gt7a0;
}
MSABI void s_setTime(void* g, float t, uint32_t z) { need(g == c.graph), call(1, kSetTime), val(1, t), val(1, z); }

// ---- the port's env: the same calls and answers ----
struct Port final : AnimMotionEnv {
  // LandTmEnv
  bool Tm6f8() override { return val(0, 0x85a6f299u), val(0, 0u), tm(0, 0x6f8); }
  bool Tm700() override { return val(0, 0u), val(0, 0u), val(0, 0u), tm(0, 0x700); }
  bool TmB0(const Vec3&) override { std::abort(); }
  bool Tm7c0() override { std::abort(); }
  bool Tm68(uint8_t a, uint8_t b, uint32_t anim) override {
    val(0, uint8_t(a)), val(0, 0u), val(0, 0u), val(0, uint8_t(b)), val(0, anim), val(0, uint64_t(0)), val(0, 1.0f);
    for (int i = 0; i < 4; ++i) val(0, uint8_t(0));
    val(0, 0.0f), val(0, uint8_t(0));
    return tm(0, 0x68);
  }
  bool Tm70(uint32_t mode) override {
    val(0, mode), val(0, 0u), val(0, 0u), val(0, uint8_t(0)), val(0, 0xccf0abb4u), val(0, 0xbc424c14u);
    val(0, 0x6c5e4010u), val(0, 0.0f), val(0, uint8_t(0)), val(0, 0u), val(0, 0.0f);
    return tm(0, 0x70);
  }

  // AnimMotionEnv
  void BaseOnEnter() override { call(0, kBaseEnter), c.drv[0x20] = c.baseByte, c.drv[0x17e] = c.baseByte; }
  uint64_t Tag(const char* name) override { return logTag(0, name), tagOf(name); }
  uint32_t GraphClip(uint32_t anim) override { return call(0, kGraphClip), val(0, anim), kClipH; }
  uint32_t GraphCurrent() override { return call(0, kCurrent), kCurH; }
  Clip Lookup(uint32_t h) override { return call(0, kLookup), val(0, h), c.clipOk ? c.clip : nullptr; }
  void ClipSetVar(Clip, uint32_t name, uint32_t v) override { call(0, kClipVar), val(0, name), val(0, v); }
  void ReleaseClip(uint32_t h) override { call(0, kRelease), val(0, h); }
  uint8_t* Camera() override { return get<uint8_t*>(c.cache + 0x108); }
  uint8_t* CacheD8() override { return get<uint8_t*>(c.cache + 0xd8); }
  void Subscribe() override {
    logSubscribe(0, uint64_t(c.base + 0x12c5b50), get<uint64_t>(c.base + 0xba46078));
    logSubscribe(0, uint64_t(c.base + 0x12c5b20), get<uint64_t>(c.base + 0xba46060));
  }
  float ClipRange(Clip cl, uint32_t key) override {
    return call(0, kRange), val(0, key), val(0, cl != nullptr), rangeOf(key);
  }
  bool ClipEvent(Clip, uint32_t key, float* start, ClipEventFields* ev) override {
    call(0, kFind), val(0, key);
    const int i = key == kJumpKey ? 0 : 1;
    if (!c.rngOk[i]) return false;
    *start = get<float>(c.rng[i] + 8);
    *ev = c.payload[i] ? c.dec[i] : c.def[i];
    return true;
  }
  float GraphTime() override { return call(0, kGraphTime), c.gt; }
  bool GraphA0() override { return c.graph[0xa0] & 1; }
  bool GraphA8() override { return c.graph[0xa8] & 1; }
  Vec3 MoverVelocity() override { return call(0, kVel), val(0, uint8_t(1)), c.vel; }
  const state::MoverStandard& Mover() override { return *reinterpret_cast<const state::MoverStandard*>(c.mover); }
  Vec3 ActorPosition() override { return call(0, kActorPos), c.apos; }
  bool RequestJumpLand(const JumpLandData& d) override { return call(0, kReqJL), logJumpLand(0, &d), c.reqOk; }
  bool TmB0Fall(const Vec3& v, const FallRequest& r) override {
    return put_bytes(0, &v, 12), val(0, 0u), logFall(0, &r), tm(0, 0xb0);
  }
  bool Tm810() override { return val(0, 0u), val(0, 0u), val(0, 0u), tm(0, 0x810) || c.strafe; }
  bool Lock128() override {
    const uint8_t* l = get<uint8_t*>(c.cache + 0x128);
    return l && get<int32_t>(l + 0x68) != 0;
  }
  bool Tm6f0(const StrafeStandData& s) override { return logStrafe(0, &s), tm(0, 0x6f0); }
  bool Tm270() override { return tm(0, 0x270); }
  bool Indoors() override { return call(0, kIndoors), c.indoors; }
  bool Tm2a8(uint8_t type, uint32_t flags, const SwingJumpData* data) override {
    val(0, type), val(0, flags), val(0, false), val(0, data != nullptr), val(0, 0.2f);
    if (data) logJumpData(0, data);
    return tm(0, 0x2a8);
  }
  void DriverVf19(Clip cl) override { call(0, kVf19), val(0, cl == c.clip); }
  bool DriverVf20(bool ended, float t) override { return call(0, kVf20), val(0, uint8_t(ended)), val(0, t), c.vf20; }
  bool DriverVf21() override { return call(0, kVf21), c.vf21; }
  bool DriverVf22() override { return call(0, kVf22), c.vf22; }
  bool DriverVf23(bool a) override { return call(0, kVf23), val(0, uint8_t(a)), c.vf23; }
  void InitDriver() override { call(0, kInitDriver), c.drv[0x20] = c.baseByte; }
  void BaseLocalOnExit() override { call(0, kBaseExit), c.drv[0x20] = c.baseByte; }
  void CameraTag(const char* name) override { call(0, kCamTag), logTag(0, name); }
  void SubscribeRollLand() override {
    logSubscribe(0, uint64_t(c.base + 0x12fc9e0), get<uint64_t>(c.base + 0xba46048));
    for (uint32_t key : {0xba80238u, 0xba80248u}) logSubscribe(0, uint64_t(c.base + 0x12fca00), get<uint64_t>(c.base + key));
  }
};

struct PortProc final : AnimMotionProcEnv {
  void BaseOnEnter() override { call(0, kStateEnter), c.proc[0x20] = c.baseByte; }
  void BaseOnExit() override { call(0, kProcExit), c.proc[0x20] = c.baseByte; }
  void SetGraphVar(uint32_t name, uint32_t v) override { call(0, kGraphVar), val(0, name), val(0, v); }
  void SetGraphFloat(uint32_t name, float v) override { call(0, kGraphFloat), val(0, name), val(0, v); }
  void GraphRequest(uint32_t anim) override {
    call(0, kRequest), val(0, anim), val(0, 0u), val(0, -1.0f), val(0, uint64_t(0));
  }
  void SetGraphRate(float rate) override { call(0, kRate), val(0, rate), val(0, 0u); }
  uint8_t* Mover() override { return get<uint8_t*>(c.cache + 0xf8); }
  void InitProcessor() override { call(0, kInitProc), c.proc[0x20] = c.baseByte; }
  void SetFlag(uint32_t bit) override { call(0, kSetFlag), val(0, bit); }
  void ClearFlag(uint32_t bit) override {
    if (get<void*>(c.cache + 0xa8)) call(0, kClearFlag), val(0, bit);
  }
  void SetProcFlags(uint32_t v) override { call(0, kProcFlags), val(0, v); }
  void LandEffect() override { call(0, kEvent), val(0, 0xaf820ebbu), call(0, kPlace); }
  void GraphRestart() override { call(0, kRestart), val(0, 0u); }
  void CacheB8() override {
    if (get<void*>(c.cache + 0xb8)) call(0, kB8);
  }
  bool NextIsA(uint32_t cls) override {
    call(0, kIsA), val(0, uint64_t(cls));
    return cls == 0xb24a730 ? c.isStrafe : c.isStrafeStand;
  }
  bool HasGraph() override { return get<void*>(c.cache + 0x50); }
  float GraphTime7a0() override { return call(0, kTime7a0), c.gt7a0; }
  void SetGraphTime(float t) override { call(0, kSetTime), val(0, t), val(0, 0u); }
  void Event(uint32_t hash) override { call(0, kEvent), val(0, hash); }
};

ClipEventFields fields(Rng& r) {
  return {r.chance(40) ? 0u : uint32_t(r.next()), uint8_t(r.chance(50) ? 0 : r.next()),
          uint8_t(r.chance(50) ? 0 : r.next())};
}

// f: the function under test (its unchecked pointers always exist).
void randomize(Rng& r, int f) {
  for (auto& b : c.drv) b = uint8_t(r.next());
  put64(c.drv, c.drvVt);
  put64(c.drv + 0x10, c.actorObj);
  put64(c.drv + 0x48, c.reqObj);
  put64(c.drv + 0x110, c.tm);
  put64(c.drv + 0x128, c.cache);
  const float t = r.uni(-0.2f, 2.0f);
  c.gt = r.chance(5) ? ext(r) : t;
  for (uint32_t off : {0x168u, 0x16cu, 0x170u}) put(c.drv + off, near(r, t, 0.5f));
  for (int i = 0x174; i <= 0x17c; ++i) c.drv[i] = r.chance(60) ? 0 : uint8_t(r.next());
  c.drv[0x188] = r.chance(60) ? 0 : uint8_t(r.next());
  c.drv[0x189] = r.chance(40) ? 0 : uint8_t(r.next());
  if (r.chance(50)) put(c.drv + 0x158, 0u);
  if (r.chance(50)) put(c.drv + 0x15c, 0u);
  if (r.chance(50)) put(c.drv + 0x164, 0u);
  for (int i = 0; i < 3; ++i) put(c.drv + 0x140 + 4 * i, val(r, -5, 5));

  for (auto& b : c.proc) b = uint8_t(r.next());
  put64(c.proc + 0x10, c.actorObj);
  put64(c.proc + 0xf0, c.cache);

  for (auto& b : c.data) b = uint8_t(r.next());
  if (r.chance(30)) put(c.data + 0x24, 0u);
  const int nv = int(r.next() % 5), nf = int(r.next() % 5);
  for (int i = 0; i < 4; ++i) {
    if (i == nv) put(c.data + 0x28 + 4 * i, 0u);
    if (i == nf) put(c.data + 0x58 + 4 * i, 0u);
    put(c.data + 0x48 + 4 * i, val(r, -2, 2));
  }
  put<uint16_t>(c.data + 0x80, uint16_t(r.next()));

  put64(c.tm, c.tmVt);
  put64(c.mover, c.moverVt);
  put64(c.reqObj, c.reqVt);
  put64(c.flags, c.flagsVt);
  put64(c.b8, c.b8Vt);
  put64(c.cache + 0x50, f != 21 || r.chance(80) ? c.graph : nullptr);
  put64(c.cache + 0xa8, f == 20 || r.chance(80) ? c.flags : nullptr);
  put64(c.cache + 0xb8, r.chance(70) ? c.b8 : nullptr);
  put64(c.cache + 0xd8, c.d8);
  put64(c.cache + 0xf8, (f != 19 && f != 21) || r.chance(80) ? c.mover : nullptr);
  put64(c.cache + 0x108, c.cam);
  put64(c.cache + 0x128, r.chance(80) ? c.lock128 : nullptr);
  put<int32_t>(c.lock128 + 0x68, r.chance(50) ? 0 : int32_t(r.next()));
  for (auto& b : c.graph) b = uint8_t(r.next());
  for (auto& b : c.cam) b = uint8_t(r.next());
  for (int i = 0x740; i < 0x748; ++i) c.d8[i] = uint8_t(r.next());
  for (int off : {0x154, 0x77c}) put(c.mover + off, uint32_t(r.next()));
  for (int off = 0x2d4; off < 0x2f8; off += 4) put(c.mover + off, r.chance(25) ? ext(r) : r.uni(-10, 10));
  for (int off : {0x304, 0x308, 0x30c, 0x3c4, 0x3c8, 0x3cc}) put(c.mover + off, r.chance(25) ? ext(r) : r.uni(-10, 10));
  put(c.mover + 0x44c, r.chance(20) ? 0.0f : val(r, 0, 0.05f));
  for (auto& b : c.clip) b = uint8_t(r.next());
  put(c.clip + 0x400, near(r, t, 0.5f));
  for (int i = 0; i < 2; ++i) {
    c.rngOk[i] = r.chance(60), c.payload[i] = r.chance(50);
    put<uint64_t>(c.rng[i], (r.next() & ~1ull) | (c.payload[i] ? 1 : 0));
    c.rngStart[i] = near(r, t, 0.5f);
    put(c.rng[i] + 8, c.rngStart[i]);
    c.def[i] = fields(r), c.dec[i] = fields(r);
  }
  for (auto& x : c.range) x = r.chance(30) ? -1.0f : val(r, -1, 2);
  for (auto& b : c.ev) b = uint8_t(r.next());
  if (r.chance(30)) put(c.ev + 0x144, 0u);
  for (int off : {0x138, 0x139, 0x148, 0x149}) c.ev[off] = r.chance(50) ? 0 : uint8_t(r.next());
  for (int i = 0; i < 16; ++i) put(c.xform + 4 * i, val(r, -1, 1));
  put64(c.actorObj, f == 20 || r.chance(90) ? c.xform : nullptr);

  const int n = sizeof kSlots / sizeof kSlots[0];
  c.taker = r.chance(25) ? kNoSlot : int(kSlots[r.next() % n]);
  c.clipOk = r.chance(85), c.strafe = r.chance(30), c.vf20 = r.chance(50), c.vf21 = r.chance(10), c.vf22 = r.chance(20);
  c.vf23 = r.chance(50), c.reqOk = r.chance(30), c.indoors = r.chance(30);
  c.isStrafe = r.chance(30), c.isStrafeStand = r.chance(30);
  c.gt7a0 = val(r, 0, 2);
  c.evType = r.chance(50) ? 0x2d62526c : uint32_t(r.next());
  c.baseByte = uint8_t(r.next());
  c.vel = {val(r, -10, 10), val(r, -10, 10), val(r, -10, 10)};
  c.apos = {val(r, -5, 5), val(r, -5, 5), val(r, -5, 5)};
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_anim_motion_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);
  const LandGlobals g{o.exe.ref<uint32_t>(0xb246b6c), o.exe.ref<uint32_t>(0xb250c3c), o.exe.ref<uint32_t>(0xb2431dc),
                      0.04f};

  const std::pair<uint32_t, const void*> patches[] = {
      {0x3678b70, (const void*)&s_baseEnterD}, {0x3505f00, (const void*)&s_tag},
      {0x28ce180, (const void*)&s_graphClip},  {0x28d2480, (const void*)&s_handleGet},
      {0x28b6720, (const void*)&s_registry},   {0x7de3e0, (const void*)&s_clipX},
      {0x28f3b50, (const void*)&s_clipVar},    {0x28cc150, (const void*)&s_release},
      {0x29b9ef0, (const void*)&s_subscribe},  {0x3257000, (const void*)&s_range},
      {0x3256dd0, (const void*)&s_find},       {0x20dd490, (const void*)&s_ctorJump},
      {0x20dd3e0, (const void*)&s_ctorIdle},   {0x309fe10, (const void*)&s_nop},
      {0x30a38f0, (const void*)&s_decode},     {0x20eccc0, (const void*)&s_nop},
      {0x20df460, (const void*)&s_nop},        {0x20ecc70, (const void*)&s_nop},
      {0x20df430, (const void*)&s_nop},        {0x28cc750, (const void*)&s_graphTime},
      {0x29ba760, (const void*)&s_actorPos},   {0x11389b0, (const void*)&s_indoors},
      {0x119f2a0, (const void*)&s_initDriver}, {0x119f330, (const void*)&s_baseExit},
      {0x1062590, (const void*)&s_camTag},     {0x3673ab0, (const void*)&s_stateEnter},
      {0x3674a80, (const void*)&s_procExit},   {0x28ce990, (const void*)&s_graphVar},
      {0x28cebc0, (const void*)&s_graphFloat}, {0x28c7080, (const void*)&s_request},
      {0x28ce590, (const void*)&s_rate},       {0x119deb0, (const void*)&s_initProc},
      {0x119e120, (const void*)&s_procFlags},  {0x29ba730, (const void*)&s_handle},
      {0x2a3eea0, (const void*)&s_event},      {0x311e700, (const void*)&s_nop},
      {0x36ea610, (const void*)&s_place},      {0x28cb150, (const void*)&s_restart},
      {0x29ba530, (const void*)&s_isA},        {0x28cc7a0, (const void*)&s_time7a0},
      {0x28ce770, (const void*)&s_setTime},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.drvVt[0x98 / 8] = (const void*)&s_vf19;
  c.drvVt[0xa0 / 8] = (const void*)&s_drvVf20;
  c.drvVt[0xa8 / 8] = (const void*)&s_drvVf21;
  c.drvVt[0xb0 / 8] = (const void*)&s_drvVf22;
  c.drvVt[0xb8 / 8] = (const void*)&s_drvVf23;
  c.moverVt[0x80 / 8] = (const void*)&s_vel;
  c.reqVt[0x50 / 8] = (const void*)&s_reqJL;
  c.flagsVt[0x50 / 8] = (const void*)&s_setFlag;
  c.flagsVt[0x58 / 8] = (const void*)&s_clearFlag;
  c.b8Vt[0x828 / 8] = (const void*)&s_b8;
  c.evVt[0x38 / 8] = (const void*)&s_zero;
  c.evVt[0x48 / 8] = (const void*)&s_zero;
  c.evVt[0x50 / 8] = (const void*)&s_nop;
  const std::pair<uint32_t, const void*> tms[] = {
      {0x6f8, (const void*)&s_tm6f8}, {0x700, (const void*)&s_tm700}, {0xb0, (const void*)&s_tmb0},
      {0x70, (const void*)&s_tm70},   {0x68, (const void*)&s_tm68},   {0x6f0, (const void*)&s_tm6f0},
      {0x810, (const void*)&s_tm810}, {0x270, (const void*)&s_tm270}, {0x2a8, (const void*)&s_tm2a8},
  };
  for (auto [off, fn] : tms) c.tmVt[off / 8] = fn;
  c.msgVt[1] = (const void*)&s_evType;

  using DrvFn = MSABI uint64_t (*)(void*);
  const char* names[] = {"0x12c4ee0", "0x12c4bc0", "0x12c53a0", "0x12c5620", "0x12c5680", "0x12c5b50",
                         "0x12c5b20", "0x12fc530", "0x12fc560", "0x12fc6c0", "0x12fc710", "0x12fc740",
                         "0x12fc780", "0x12fc810", "0x12fc9e0", "0x12fca00", "0x12fc6b0", "0x12c55f0",
                         "0x12c4760", "0x12c48a0", "0x12fc160", "0x12fc340"};
  constexpr int kFns = sizeof names / sizeof names[0];
  static Port port;
  static PortProc pp;
  int n_true = 0;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomize(r, f);
      const bool a = r.chance(50), hasNext = r.chance(80);
      const float tArg = r.chance(50) ? c.gt : near(r, get<float>(c.drv + 0x168), 0.3f);
      const uint8_t* clipArg = r.chance(85) ? c.clip : nullptr;
      if (f == 15) put64(c.ev, c.msgVt);
      alignas(16) uint8_t drv0[sizeof c.drv], proc0[sizeof c.proc], cam0[sizeof c.cam], d80[0x10], mover0[0x780];
      std::memcpy(drv0, c.drv, sizeof drv0);
      std::memcpy(proc0, c.proc, sizeof proc0);
      std::memcpy(cam0, c.cam, sizeof cam0);
      std::memcpy(d80, c.d8 + 0x740, sizeof d80);
      std::memcpy(mover0, c.mover, sizeof mover0);
      for (auto& l : c.log) l.clear();
      uint32_t want = 0, got = 0;
      void* const d = c.drv;
      switch (f) {
        case 0: want = uint8_t(o.fn<DrvFn>(0x12c4ee0)(d)); break;
        case 1: o.fn<MSABI void (*)(void*, void*)>(0x12c4bc0)(d, c.data); break;
        case 2: o.fn<MSABI void (*)(void*, const void*)>(0x12c53a0)(d, clipArg); break;
        case 3: want = uint8_t(o.fn<DrvFn>(0x12c5620)(d)); break;
        case 4: want = uint8_t(o.fn<MSABI uint64_t (*)(void*, uint8_t)>(0x12c5680)(d, a)); break;
        case 5: o.fn<MSABI void (*)(void*, void*)>(0x12c5b50)(d, c.ev); break;
        case 6: o.fn<MSABI void (*)(void*, void*)>(0x12c5b20)(d, c.ev); break;
        case 7: o.fn<MSABI void (*)(void*)>(0x12fc530)(d); break;
        case 8: o.fn<MSABI void (*)(void*, void*)>(0x12fc560)(d, c.data); break;
        case 9: o.fn<MSABI void (*)(void*, const void*)>(0x12fc6c0)(d, clipArg); break;
        case 10: want = uint8_t(o.fn<MSABI uint64_t (*)(void*, uint8_t, float)>(0x12fc710)(d, a, tArg)); break;
        case 11: want = uint8_t(o.fn<DrvFn>(0x12fc740)(d)); break;
        case 12: want = uint8_t(o.fn<DrvFn>(0x12fc780)(d)); break;
        case 13: want = uint8_t(o.fn<MSABI uint64_t (*)(void*, uint8_t)>(0x12fc810)(d, a)); break;
        case 14: o.fn<MSABI void (*)(void*, void*)>(0x12fc9e0)(d, c.ev); break;
        case 15: o.fn<MSABI void (*)(void*, void*)>(0x12fca00)(d, c.ev); break;
        case 16: o.fn<MSABI void (*)(void*)>(0x12fc6b0)(d); break;
        case 17: want = uint8_t(o.fn<MSABI uint64_t (*)(void*, uint8_t, float)>(0x12c55f0)(d, a, tArg)); break;
        case 18: o.fn<MSABI void (*)(void*, void*)>(0x12c4760)(c.proc, c.data); break;
        case 19: o.fn<MSABI void (*)(void*)>(0x12c48a0)(c.proc); break;
        case 20: o.fn<MSABI void (*)(void*)>(0x12fc160)(c.proc); break;
        case 21: o.fn<MSABI void (*)(void*, void*)>(0x12fc340)(c.proc, hasNext ? c.next : nullptr); break;
      }
      alignas(16) uint8_t drvW[sizeof c.drv], procW[sizeof c.proc], camW[sizeof c.cam], d8W[0x10], moverW[0x780];
      std::memcpy(drvW, c.drv, sizeof drvW);
      std::memcpy(procW, c.proc, sizeof procW);
      std::memcpy(camW, c.cam, sizeof camW);
      std::memcpy(d8W, c.d8 + 0x740, sizeof d8W);
      std::memcpy(moverW, c.mover, sizeof moverW);
      std::memcpy(c.drv, drv0, sizeof drv0);
      std::memcpy(c.proc, proc0, sizeof proc0);
      std::memcpy(c.cam, cam0, sizeof cam0);
      std::memcpy(c.d8 + 0x740, d80, sizeof d80);
      std::memcpy(c.mover, mover0, sizeof mover0);
      auto& am = *reinterpret_cast<AnimMotionDriver*>(c.drv);
      auto& rl = *reinterpret_cast<RollLandDriver*>(c.drv);
      const auto& data = *reinterpret_cast<const AnimMotionData*>(c.data);
      const uint8_t* ev = c.ev;
      switch (f) {
        case 0: got = AnimMotionCheckTransitions(am, g, port); break;
        case 1: AnimMotionDriverOnEnter(am, data, port); break;
        case 2: AnimMotionVf19(am, clipArg, port); break;
        case 3: got = AnimMotionVf22(am, port); break;
        case 4: got = AnimMotionVf23(am, a, port); break;
        case 5: AnimMotionRunEvent(am, ev[0x138], ev[0x139]); break;
        case 6: AnimMotionIdleEvent(am, get<uint32_t>(ev + 0x144), ev[0x148], ev[0x149]); break;
        case 7: RollLandDriverReset(rl, port); break;
        case 8: RollLandDriverOnEnter(rl, data, port); break;
        case 9: RollLandVf19(rl, clipArg, port); break;
        case 10: got = RollLandVf20(rl, a, tArg); break;
        case 11: got = RollLandVf21(port); break;
        case 12: got = RollLandVf22(rl, port); break;
        case 13: got = RollLandVf23(a, port); break;
        case 14: RollLandJumpEvent(rl, get<uint32_t>(ev + 0x144)); break;
        case 15: RollLandEvent(rl, c.evType, get<uint32_t>(ev + 0x144), ev[0x138]); break;
        case 16: RollLandDriverOnExit(port); break;
        case 17: got = AnimMotionVf20(am, a, tArg); break;
        case 18: AnimMotionProcOnEnter(data, pp); break;
        case 19: AnimMotionProcOnExit(pp); break;
        case 20: RollLandProcReset(pp); break;
        case 21: RollLandProcOnExit(hasNext, pp); break;
      }
      char what[64];
      std::snprintf(what, sizeof what, "%s result", names[f]);
      k.eq_u32(got, want, what, i);
      std::snprintf(what, sizeof what, "%s calls", names[f]);
      k.eq_bytes(c.log[0], c.log[1], what, i);
      std::snprintf(what, sizeof what, "%s driver", names[f]);
      k.eq_bytes({c.drv, sizeof c.drv}, {drvW, sizeof drvW}, what, i);
      std::snprintf(what, sizeof what, "%s processor", names[f]);
      k.eq_bytes({c.proc, sizeof c.proc}, {procW, sizeof procW}, what, i);
      std::snprintf(what, sizeof what, "%s camera", names[f]);
      k.eq_bytes({c.cam, sizeof c.cam}, {camW, sizeof camW}, what, i);
      std::snprintf(what, sizeof what, "%s cache d8", names[f]);
      k.eq_bytes({c.d8 + 0x740, 0x10}, {d8W, sizeof d8W}, what, i);
      std::snprintf(what, sizeof what, "%s mover", names[f]);
      k.eq_bytes({c.mover, sizeof c.mover}, {moverW, sizeof moverW}, what, i);
      if (f == 0) n_true += want;
    }
  }
  std::fprintf(stderr, "%d cases, check %d true; original's calls: %d JumpLand requests, %d finds, %d clip vars, "
               "%d vf23, %d requests\n", n, n_true, c.cnt[kReqJL], c.cnt[kFind], c.cnt[kClipVar], c.cnt[kVf23],
               c.cnt[kRequest]);
  std::fprintf(stderr, "TM slots taken:");
  for (uint32_t s : kSlots) std::fprintf(stderr, " %x:%d", s, c.took[s / 8]);
  std::fprintf(stderr, "\n");
  return k.report();
}
