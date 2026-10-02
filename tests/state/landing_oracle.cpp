// Oracle test of the air drivers' landings (port/state/landing.cpp): HeroStateFallLocal vf28 0x12d3d70 with its
// landed step 0x12d4b40, and HeroStateJumpLocal vf28 0x12ea100, on random driver, processor, transform, mover, TM
// and callee answers. The originals run from Spider-Man2.exe with the HeroStateFall processor's own vtable (vf27,
// vf49, vf50, vf51 real), 0x119fac0, 0x1138820, 0x144c070, 0x378800, 0x1137960, Normalize and BasisFromDirectionPos
// real, and a fake TEB for the static guards. Every other callee is a logging stub: the stick, the tracker mode,
// the processor lookup, the time in state, the configs, 0x1138750, the state requests (with their data bytes), the
// transform set, the actor handle and events, driver vf37, the dive impact and its query, the tracker prediction,
// the camera, the stat, TM vf218 and the parkour event. Compares the result, the call logs and the driver bytes.
// Needs the game files. Usage: state_landing_oracle <recordings dir> <test set file> [cases]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_landing.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN, 1e-41f};
  return k[r.next() % 11];
}
float val(Rng& r, float a, float b) { return r.chance(5) ? ext(r) : r.uni(a, b); }
// Around a threshold t, with exact hits.
float near(Rng& r, float t, float w) { return r.chance(10) ? t : r.chance(5) ? ext(r) : r.uni(t - w, t + w); }

enum Call : uint32_t {
  kStick, kMode, kTis, kDiveCfg, kLandMax, kC750, kRequest, kSetXf, kEvent, kVf37, kImpact, kPred, kPredReset,
  kCam, kStat, kTm6d0, kProcVf27, kParkourEvent, kCount
};

constexpr uint32_t kClipHandle = 0x5150;

struct Ctx {
  const uint8_t* base = nullptr;
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  int part;
  int landings[2][3] = {};  // per part: RollLand, JumpLand, JumpLandIdle requests of the original
  // Answers.
  Vec3 dir;
  float mag, tis, diveCfg, landMax;
  int32_t mode[4];
  int modeN = 0;
  bool c750, reqOk, pred, statOn, tm6d0, procVf27, clipOk, cfgOn, xfSet;
  uint32_t runParsed, idleParsed;
  const void* drvVt[0x40] = {};
  const void* procVt[0x40] = {};
  const void* tmVt[0xe0] = {};
  const void* ssmVt[0x10] = {};
  const void* evVt[0x10] = {};
  alignas(16) uint8_t drv[0x3c0] = {}, proc[0x4e8] = {}, actor[0x100] = {}, xf[0x80] = {}, tm[0x900] = {},
                      cache[0x300] = {}, ssm[0x10] = {}, owner[0x10] = {}, travcfg[0x1d00] = {}, mover[0x6e0] = {},
                      lock128[0x70] = {}, trk[0x10] = {}, cam[0x10] = {}, c1c0[0x10] = {}, g[0x80] = {},
                      clipObj[0x10] = {}, cfg[0x10] = {}, event[0x200] = {}, impact[0x200] = {}, stat[0x10] = {};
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
uint32_t rva(const void* p) { return uint32_t((const uint8_t*)p - c.base); }
int32_t mode() { return c.mode[c.modeN++ & 3]; }

// The request data with the bytes the constructors leave unwritten cleared.
void logRequest(int who, uint32_t cls, const void* d) {
  uint8_t b[0x84] = {};
  size_t n = 0;
  if (who) c.landings[c.part][cls == 0xb248310 ? 0 : cls == 0xb246af0 ? 1 : 2]++;
  if (cls == 0xb248310) {
    n = 0x84, std::memcpy(b, d, n), b[0x23] = 0, b[0x82] = b[0x83] = 0;
  } else if (cls == 0xb246af0) {
    n = 0x5c, std::memcpy(b, d, n), std::memset(b + 0x3b, 0, 4), b[0x5b] = 0;
  } else {
    need(cls == 0xb250bc0);
    n = 0x54, std::memcpy(b, d, n), b[0x3e] = b[0x3f] = 0, b[0x52] = b[0x53] = 0;
  }
  std::memset(b + 0x1d, 0, 4);
  call(who, kRequest), val(who, cls), put_bytes(who, b, n);
}
void logEvent(int who, uint32_t id) { call(who, kEvent), val(who, id); }

// ---- the original's callees ----
MSABI float* s_stick(float* out, void* actor, float* mag) {
  need(actor == c.actor);
  call(1, kStick);
  std::memcpy(out, &c.dir, 12);
  *mag = c.mag;
  return out;
}
MSABI int32_t s_mode(void* trk) { return need(trk == get<void*>(c.cache + 0x250)), call(1, kMode), mode(); }
MSABI void* s_proc(void* drv) { return need(drv == c.drv), c.proc; }
MSABI float s_tis(void* drv) { return need(drv == c.drv), call(1, kTis), c.tis; }
MSABI void* s_travcfg(void* owner) { return need(owner == c.owner), call(1, kDiveCfg), c.travcfg; }
MSABI void s_landMax(void* owner, float* h, float* p2) {
  need(owner == c.owner && h && !p2);
  call(1, kLandMax), *h = c.landMax;
}
MSABI bool s_c750(void* tm) { return need(tm == c.tm), call(1, kC750), c.c750; }
MSABI bool s_request(void* ssm, const void* cls, const void* d) {
  need(ssm == c.ssm);
  logRequest(1, rva(cls), d);
  return c.reqOk;
}
MSABI void s_setXf(void* xf, const float* m, void* p) {
  need(xf == get<void*>(c.actor) && p == (uint8_t*)xf + 0x70);
  call(1, kSetXf), put_bytes(1, m, 64);
}
MSABI uint32_t* s_handle(void* drv, uint32_t* out) { return need(drv == c.drv), *out = 0x777, out; }
MSABI void* s_event(void* sys, uint32_t id, uint32_t handle) {
  need(rva(sys) == 0xbb51c20 && handle == 0x777);
  logEvent(1, id);
  return c.event;
}
MSABI void s_vf37(void* drv, void* ev) { need(drv == c.drv && ev == c.event), call(1, kVf37); }
MSABI void s_nop() {}
MSABI void* s_impact(void* sys, const float* sphere, float r) {
  need(rva(sys) == 0xa053210 && r == 7.0f);
  call(1, kImpact), put_bytes(1, sphere, 16);
  return c.impact;
}
MSABI bool s_pred(void* trk) { return need(trk == c.trk), call(1, kPred), c.pred; }
MSABI void s_predReset(void* trk, float a, float b) {
  need(trk == c.trk && a == 1e30f && b == 1e30f);
  call(1, kPredReset);
}
MSABI void s_cam(void* cam, const void* p) { need(cam == c.cam && rva(p) == 0x5455048), call(1, kCam); }
MSABI void* s_statComp(void*) { return c.statOn ? c.stat : nullptr; }
MSABI void s_stat(void* comp, uint32_t, float dist) { need(comp == c.stat), call(1, kStat), val(1, dist); }
MSABI bool s_tm6d0(void* tm, uint8_t a) { return need(tm == c.tm), call(1, kTm6d0), val(1, uint32_t(a)), c.tm6d0; }
MSABI bool s_procVf27(void* p) { return need(p == c.proc), call(1, kProcVf27), c.procVf27; }
MSABI uint32_t* s_handleGet(const uint8_t* at, uint32_t* out, uint64_t) {
  *out = at == c.g + 0x70 ? kClipHandle : 0;
  return out;
}
MSABI void* s_registry(void*, uint32_t h) { return c.clipOk && h == kClipHandle ? c.clipObj : nullptr; }
MSABI void* s_findCfg(const void* actor, const void* clip, uint32_t hash) {
  call(1, kParkourEvent), val(1, uint32_t(actor == c.actor && clip == c.clipObj)), val(1, hash);
  return c.cfgOn ? c.cfg : nullptr;
}
MSABI void s_evCtor(uint8_t* ev) {
  const void* vt = c.evVt;
  std::memcpy(ev, &vt, 8);
  put(ev + 0x144, 0u);
  put(ev + 0x154, 0u);
}
MSABI void* s_evVf(void*) { return nullptr; }
MSABI void s_evParse(uint8_t* ev, void*, void*, void*) { put(ev + 0x144, c.runParsed), put(ev + 0x154, c.idleParsed); }

// ---- the port's side ----
struct Port final : LandingEnv {
  const ActorTransformBounds* Transform() override { return get<const ActorTransformBounds*>(c.actor); }
  void Stick(Vec3* dir, float* mag) override { call(0, kStick), *dir = c.dir, *mag = c.mag; }
  int32_t TrackerMode() override { return call(0, kMode), mode(); }
  float TimeInState() override { return call(0, kTis), c.tis; }
  float DiveHardLandTime() override { return call(0, kDiveCfg), get<float>(c.travcfg + 0x1ce0); }
  bool HasCache1c0() override { return get<void*>(c.cache + 0x1c0) != nullptr; }
  float RunLandMaxFall() override { return call(0, kLandMax), c.landMax; }
  const state::MoverStandard& Mover() override { return *reinterpret_cast<const state::MoverStandard*>(c.mover); }
  uint32_t TmF7c0() override { return get<uint32_t>(c.tm + 0x7c0); }
  uint8_t TmF800() override { return c.tm[0x800] & 1; }
  bool Tm1138750() override { return call(0, kC750), c.c750; }
  const int32_t* Lock128F68() override {
    const uint8_t* l = get<const uint8_t*>(c.cache + 0x128);
    return l ? reinterpret_cast<const int32_t*>(l + 0x68) : nullptr;
  }
  bool RequestRollLand(const AnimMotionData& d) override { return logRequest(0, 0xb248310, &d), c.reqOk; }
  bool RequestJumpLand(const JumpLandData& d) override { return logRequest(0, 0xb246af0, &d), c.reqOk; }
  bool RequestJumpLandIdle(const JumpLandIdleData& d) override { return logRequest(0, 0xb250bc0, &d), c.reqOk; }
  void SetTransform(const Mat4& m) override { call(0, kSetXf), put_bytes(0, &m, 64); }
  void LandAnimEvent() override { logEvent(0, 0x168483f6); }
  bool PerchLanding() override { return call(0, kTm6d0), val(0, 1u), c.tm6d0; }
  bool ProcessorVf27() override { return call(0, kProcVf27), c.procVf27; }
  uint32_t ParkourClip(uint32_t field) override {
    if (!c.clipOk) return 0;
    call(0, kParkourEvent), val(0, 1u), val(0, 0x91a6e23cu);
    return c.cfgOn && (get<uint64_t>(c.cfg) & 1) ? field == 0x144 ? c.runParsed : c.idleParsed : 0;
  }
  bool HasTracker() override { return get<void*>(c.cache + 0x250) != nullptr; }
  void DiveImpact(const Vec4& s) override { call(0, kImpact), val(0, s); }
  bool TrackerPredicting() override { return call(0, kPred), c.pred; }
  void TrackerPredictReset() override { call(0, kPredReset); }
  void CameraLand() override { call(0, kCam); }
  void LandedEvent() override { logEvent(0, 0xb47a06a), call(0, kVf37); }
  void FallDistanceStat(float d) override {
    if (c.statOn) call(0, kStat), val(0, d);
  }
};

alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x200];
void* g_tlsvec[4];
// Static guards read gs:[0x58][tls index] +0x160; 0x7fffffff marks every guarded static as initialised.
void thread_setup() {
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  *(int32_t*)(g_tls + 0x160) = 0x7fffffff;
  for (auto& v : g_tlsvec) v = g_tls;
  void* tv = g_tlsvec;
  std::memcpy(g_teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

uint32_t landHash(Rng& r) {
  static const uint32_t k[] = {0, 0, 0, 0x1fc77309, 0x629b87a0, 0x31097f85, 0x41553f1f, 0x8eefe4cf};
  return r.chance(80) ? k[r.next() % 8] : uint32_t(r.next());
}

void randomize(Rng& r, bool fall) {
  for (auto& b : c.drv) b = uint8_t(r.next());
  put64(c.drv, c.drvVt);
  put64(c.drv + 0x10, c.actor);
  put64(c.drv + 0x48, c.ssm);
  put64(c.drv + 0x110, c.tm);
  put64(c.drv + 0x128, c.cache);
  const float heroY = r.uni(-10, 300);
  put(c.drv + 0x144, r.chance(20) ? Vec3{r.uni(-0.01f, 0.01f), r.uni(-0.01f, 0.01f), r.uni(-0.01f, 0.01f)}
                                  : Vec3{val(r, -15, 15), val(r, -15, 15), val(r, -15, 15)});
  put(c.drv + 0x25c, val(r, -40, 10));
  put(c.drv + 0x278, r.chance(60) ? -1.0f : val(r, -1, 2));
  put(c.drv + 0x300, r.chance(5) ? ext(r) : heroY + r.uni(-2, 40));
  put(c.drv + 0x354, uint32_t(r.next() % 0x40));
  put(c.drv + 0x358, uint32_t(r.next() % 0x40));
  c.drv[0x377] = uint8_t(r.chance(50) ? 0 : r.next());
  put(c.drv + 0x3a0, near(r, 0.6f, 0.6f));
  c.drv[0x3a8] = uint8_t(r.chance(60) ? 0 : r.next());
  put(c.drv + 0x3ac, landHash(r));
  c.drv[0x3ba] = uint8_t(r.chance(70) ? 0 : r.next());
  c.drv[0x3bb] = uint8_t(r.chance(50) ? 0 : r.next());

  for (auto& b : c.proc) b = uint8_t(r.next());
  put64(c.proc, fall ? (const void*)(c.base + 0x5454c48) : (const void*)c.procVt);
  const uint32_t land = r.chance(30) ? 0xa261b622 : landHash(r), a4ac = uint32_t(r.next());
  static const uint32_t a450[] = {0xaeed5231, 0x2eb2f752, 0, 0x1fc77309};
  const int k450 = int(r.next() % 6);
  put(c.proc + 0x450, k450 < 4 ? a450[k450] : k450 == 4 ? land : a4ac);
  put(c.proc + 0x4ac, a4ac);
  put(c.proc + 0x4b4, land);
  c.proc[0x4d0] = uint8_t(r.chance(50) ? 0 : r.next());
  c.proc[0x4d3] = uint8_t(r.chance(50) ? 0 : r.next());

  const bool hasXf = r.chance(90);
  put64(c.actor, hasXf ? c.xf : nullptr);
  put(c.actor + 0x88, uint16_t(r.chance(50) ? 0 : r.next()));
  for (auto& b : c.xf) b = uint8_t(r.next());
  for (int i = 0; i < 16; ++i) put(c.xf + 4 * i, val(r, -1, 1));
  put(c.xf + 0x34, heroY);
  for (int i = 0x40; i < 0x50; i += 4) put(c.xf + i, val(r, -1, 2));
  for (int i = 0x70; i < 0x7c; i += 4) put(c.xf + i, val(r, -2, 2));

  for (auto& b : c.tm) b = uint8_t(r.next());
  put64(c.tm, c.tmVt);
  put(c.tm + 0x7c0, uint32_t(r.chance(70) ? 0 : r.next()));
  put64(c.cache + 0x50, c.g);
  put64(c.cache + 0x80, c.owner);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x108, c.cam);
  put64(c.cache + 0x128, r.chance(70) ? c.lock128 : nullptr);
  put64(c.cache + 0x1c0, r.chance(60) ? c.c1c0 : nullptr);
  put64(c.cache + 0x250, r.chance(90) ? c.trk : nullptr);
  put<int32_t>(c.lock128 + 0x68, r.chance(70) ? 0 : int32_t(r.next()));
  put(c.travcfg + 0x1ce0, near(r, 0.6f, 0.6f));

  for (auto& b : c.mover) b = uint8_t(r.next());
  put(c.mover + 0x2d4, Vec3{val(r, -500, 500), val(r, -10, 300), val(r, -500, 500)});
  Vec3 prev;
  std::memcpy(&prev, c.mover + 0x2d4, 12);
  const float dt = r.chance(10) ? ext(r) : r.uni(0.01f, 0.05f);
  put(c.mover + 0x3c4, Vec3{prev.x - val(r, -0.5f, 0.5f), prev.y - val(r, -0.5f, 0.5f), prev.z - val(r, -0.5f, 0.5f)});
  put(c.mover + 0x304, r.chance(70) ? Vec3{0, 0, 0} : Vec3{val(r, -0.1f, 0.1f), val(r, -0.1f, 0.1f), val(r, -0.1f, 0.1f)});
  put(c.mover + 0x2e0, r.chance(70) ? Vec3{0, 1, 0} : Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}));
  put(c.mover + 0x44c, dt);

  // Answers.
  const float a = r.uni(-3.2f, 3.2f);
  c.dir = r.chance(10) ? Vec3{val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)} : Vec3{std::sin(a), 0.0f, std::cos(a)};
  c.mag = near(r, 0.04f, 0.1f);
  c.tis = near(r, 3.5f, 2.0f);
  const float drop = get<float>(c.drv + 0x300) - heroY;
  c.landMax = r.chance(50) ? near(r, drop, 1.0f) : val(r, 0, 30);
  for (auto& m : c.mode) m = r.chance(80) ? int32_t(r.next() % 7) : int32_t(r.next());
  if (r.chance(60)) c.mode[1] = c.mode[2] = c.mode[0];
  c.c750 = r.chance(30), c.reqOk = r.chance(80), c.pred = r.chance(50), c.statOn = r.chance(80);
  c.tm6d0 = r.chance(15), c.procVf27 = r.chance(40);
  c.clipOk = r.chance(70), c.cfgOn = r.chance(60), c.idleParsed = r.chance(30) ? 0 : uint32_t(r.next());
  c.runParsed = r.chance(30) ? 0 : uint32_t(r.next());
  put(c.cfg, uint64_t((r.next() & ~uint64_t(0xf)) | (r.next() & 1)));
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  thread_setup();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_landing_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x144e060, (const void*)&s_stick},    {0xf2fcd0, (const void*)&s_mode},      {0x119f3f0, (const void*)&s_proc},
      {0x3673d70, (const void*)&s_tis},      {0x107e070, (const void*)&s_travcfg}, {0x144c000, (const void*)&s_landMax},
      {0x1138750, (const void*)&s_c750},     {0x2cf66b0, (const void*)&s_setXf},   {0x29ba730, (const void*)&s_handle},
      {0x2a3eea0, (const void*)&s_event},    {0x2bcdee0, (const void*)&s_nop},     {0x2be4170, (const void*)&s_nop},
      {0x2bd6cd0, (const void*)&s_nop},      {0x2bd6bc0, (const void*)&s_nop},     {0x2bd6b90, (const void*)&s_nop},
      {0x3409f30, (const void*)&s_impact},   {0xf30f70, (const void*)&s_pred},     {0xf2f010, (const void*)&s_predReset},
      {0x1062590, (const void*)&s_cam},      {0x29bd860, (const void*)&s_statComp}, {0x29bea20, (const void*)&s_statComp},
      {0x2d38870, (const void*)&s_stat},     {0x28d2480, (const void*)&s_handleGet}, {0x28b6720, (const void*)&s_registry},
      {0x3256dd0, (const void*)&s_findCfg},  {0x23cbc70, (const void*)&s_evCtor},  {0x309fe10, (const void*)&s_nop},
      {0x30a38f0, (const void*)&s_evParse},  {0x23dc060, (const void*)&s_nop},     {0x23cdc80, (const void*)&s_nop},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  // Run-time values of the statics the originals read: the identity 0xa019980 and the no-transform position.
  const Mat4 id{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  o.exe.ref<Mat4>(0xa019980) = id;
  for (int i = 0; i < 3; ++i) o.exe.ref<float>(0xac3cc60 + 4 * i) = -1048576.0f;
  c.drvVt[0x128 / 8] = (const void*)&s_vf37;
  c.procVt[0xd8 / 8] = (const void*)&s_procVf27;
  c.tmVt[0x6d0 / 8] = (const void*)&s_tm6d0;
  c.ssmVt[0x50 / 8] = (const void*)&s_request;
  for (auto& v : c.evVt) v = (const void*)&s_evVf;
  put64(c.ssm, c.ssmVt);

  const LandGlobals g{o.exe.ref<uint32_t>(0xb246b6c), o.exe.ref<uint32_t>(0xb250c3c), o.exe.ref<uint32_t>(0xb2431dc),
                      o.exe.ref<float>(0x99c181c)};
  auto o_fall = o.fn<MSABI bool (*)(void*)>(0x12d3d70);
  auto o_jump = o.fn<MSABI bool (*)(void*)>(0x12ea100);
  static Port port;
  int n_true[2] = {};
  for (int part = 0; part < 2; ++part) {
    c.part = part;
    for (int i = 0; i < n; ++i) {
      randomize(r, part == 0);
      alignas(16) uint8_t drv[sizeof c.drv];
      std::memcpy(drv, c.drv, sizeof drv);
      for (auto& l : c.log) l.clear();
      c.modeN = 0;
      const bool want = part == 0 ? o_fall(c.drv) : o_jump(c.drv);
      c.modeN = 0;
      auto& d = *reinterpret_cast<JumpLocal*>(drv);
      const bool got = part == 0 ? FallLanding(d, *reinterpret_cast<FallLocalTail*>(drv + 0x3a0),
                                               *reinterpret_cast<const FallProc*>(c.proc), g, port)
                                 : JumpLanding(d, g, port);
      const char* name = part == 0 ? "0x12d3d70" : "0x12ea100";
      char what[64];
      std::snprintf(what, sizeof what, "%s result", name);
      k.eq_u32(got, want, what, i);
      std::snprintf(what, sizeof what, "%s calls", name);
      k.eq_bytes(c.log[0], c.log[1], what, i);
      std::snprintf(what, sizeof what, "%s driver", name);
      k.eq_bytes({drv, sizeof drv}, {c.drv, sizeof c.drv}, what, i);
      n_true[part] += want;
    }
  }
  std::fprintf(stderr, "%d cases per function; true: fall %d, jump %d; original's calls: %d requests, %d transform sets, "
               "%d events, %d dive impacts, %d stats, %d parkour events\n",
               n, n_true[0], n_true[1], c.cnt[kRequest], c.cnt[kSetXf], c.cnt[kEvent], c.cnt[kImpact], c.cnt[kStat],
               c.cnt[kParkourEvent]);
  std::fprintf(stderr, "requests RollLand/JumpLand/JumpLandIdle: fall %d/%d/%d, jump %d/%d/%d\n", c.landings[0][0],
               c.landings[0][1], c.landings[0][2], c.landings[1][0], c.landings[1][1], c.landings[1][2]);
  return k.report();
}
