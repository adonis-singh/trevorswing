// Oracle test of the HeroStateSprintMountLocal / HeroStateSprintMountToVaultLocal drivers
// (port/state/sprint_mount.cpp): the originals OnEnter 0x131b150 / 0x131dce0, batch A 0x131cbe0 (0x131d2a0, base
// update 0x1220dd0, input 0x131d5e0, probe read 0x131d0a0, IssueDismountCollision 0x131cdb0, 0x144ce30),
// CheckTransitions 0x131b6a0 / 0x131dd40, OnExit 0x131b5c0 and vf19 0x131c500 from Spider-Man2.exe with the real
// vtables (0x5459ed8, 0x545a200), the clip tables 0x144d010 / 0x144d0b0 / 0x144d1b0, the jump data constructor
// 0xf3b840 and the math (AngleBetween, QuatFromAxisAngle, RotateVector, SlerpDir, Normalize, Mat4_Mul). The
// ScaledAnimToLedge driver functions, the processor queries, the anim graph, input, collision, entities,
// components, the camera manager and every TM call are logging stubs on fake objects. The port runs on a copy of
// the same driver with a SprintMountDriverWorld that logs the same way. Compares the whole 0x2b8-byte driver, the
// look component and the call logs, on random states.
// Needs the game files. Usage: state_sprint_mount_driver_oracle <recordings> <test set> [cases]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_sprint_mount.h"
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
float pick(Rng& r, float lo, float hi) { return r.chance(3) ? ext(r) : r.uni(lo, hi); }
float near(Rng& r, float at, float lo, float hi) {
  if (r.chance(10)) return at;
  if (r.chance(5)) return std::nextafter(at, r.chance(50) ? INFINITY : -INFINITY);
  return pick(r, lo, hi);
}
template <size_t N>
float near_any(Rng& r, const float (&at)[N], float lo, float hi) {
  return near(r, at[r.next() % N], lo, hi);
}
uint8_t flag(Rng& r) { return r.chance(50) ? 0 : r.chance(80) ? 1 : uint8_t(r.next()); }

const uint32_t kAnims[] = {
    0x157809e7, 0x3b360b5b, 0x712efe2a, 0x47ff383c, 0x59b6ce8a, 0x5f60fc96, 0xbdf0055f, 0x77f8cc36, 0x88a63795,
    0xa6e83529, 0xbc41fbf5, 0xd01f8b92, 0xdb318ed2, 0xf57f8c6e, 0xfe51892e, 0x14ab83b5, 0xadc63069, 0x838832d5,
    0xeea4bed6, 0x0cc72261, 0x228920dd, 0x42f12de9, 0x6cbf2f55, 0x4cb814b8, 0x1ef98d21, 0xe4f6b042, 0, 0x12345678};
uint32_t rand_anim(Rng& r) { return r.chance(90) ? kAnims[r.next() % (sizeof kAnims / 4)] : uint32_t(r.next()); }

enum Call : uint32_t {
  kBaseEnter = 1, kBaseUpdA, kLandRead, kLandProbe, kCamBlend, kBaseExit, kBasis, kRoot, kActorEvent, kActorDt,
  kPhase, kInState, kClipEvent, kClipFor, kClipDone, kSample, kTime, kDur, kVarGet, kVar, kButton, kSprint, kStick,
  kSweep, kResult, kF0f150, kTrackReset, kTrackTarget, kTrackMarkup, kHunter, kC60, kLookAt, kLookOff, kMoverUp,
  kCamDir, kCamRelease, kCamTarget, kResolve, kFacingUpdate, kFacingCreate, kGround, kF0c150, kTm1139b70, kTmA98,
  kTm113a470, kTm11396a0, kTm178, kTm2a8, kTm3e0, kTm6d8, kTm6f0, kTm68, kTm358, kTm348, kTm350, kTm310, kTm6e8,
  kTm70, kTmB0, kTm320, kJumpLand, kVault, kNumCalls
};
// TM call kinds with an answer mask.
enum Tm { tA98, t178, t2a8, t3e0, t6d8, t6f0, t68, t358, t348, t350, t310, t6e8, t70, tB0, t320, tJump, tVault, tN };

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t cache[0x260] = {}, graph[0x100] = {}, mover[0x720] = {}, cm[0x230] = {}, tm[0x7d0] = {};
  alignas(16) uint8_t tmSub[0xe40] = {}, actorObj[0x100] = {}, xform[0x80] = {}, entL[0x100] = {}, entT[0x100] = {};
  alignas(16) uint8_t ledgeComp[0x90] = {}, markupL[0x10] = {}, markupT[0x140] = {}, tracker[0x10] = {};
  alignas(16) uint8_t hunter[0x10] = {}, obj60[0x10] = {}, look[2][0x4a0] = {}, inputHold[0x60] = {};
  alignas(16) uint8_t input[0x10] = {}, btn[3][0x10] = {}, mod[0x10] = {}, cfg[0x10] = {}, worldObj[0x10] = {};
  alignas(16) uint8_t camInfo[0x30] = {}, entry[0x410] = {};
  const void* tmVt[0x100] = {};
  const void* camVt[0x20] = {};
  const void* moverVt[0x20] = {};
  const void* vt60[0x20] = {};
  const void* modVt[0x20] = {};
  const void* evVt[0x20] = {};
  AnimClip clips[4] = {};  // current, ClipFor results
  uint8_t* de = nullptr;
  SprintMountProc proc{};
  Mat4 basis{}, sample{}, identity{};
  Vec3 root{}, stick{}, up{}, hits[16]{};
  float lt[3] = {}, dur = 0, adt = 0, tip = 0, tis = 0, stickMag = 0, ground = 0, varVal = 0, ev[2] = {};
  uint32_t hCur = 0, hFor = 0, hNull = 0, forMask = 0, sweepBase = 0, resMask = 0, newFacing = 0, camHandle = 0;
  uint32_t tmMask[tN] = {};
  uint64_t ledgeHandle = 0;
  SprintMountEvent evDef{}, evParsed{};
  uint8_t pathKind = 0, markupByte = 0;
  bool hasCur = false, graphOn = false, ledgeExists = false, ledgeCompOn = false, pathBit = false, markupLOn = false;
  bool f0f150 = false, trackerOn = false, tEntOn = false, markupTOn = false, hunterOn = false, on60 = false;
  bool lookOn = false, moverOn = false, camOn = false, inputOn = false, btnOn[3] = {}, held[3] = {};
  bool sprintOn = false, modOn = false, modIsA = false, cfgOn = false, cfgParse = false, varOn = false;
  bool groundOk = false, f0c150 = false, tmE38 = false, tm7c4 = false, layerDone = false;
  const void* clsPath = nullptr;
  const void* clsMarkup = nullptr;
  const void* clsFacing = nullptr;
  const void* clsJumpLand = nullptr;
  const void* clsVault = nullptr;
  int ltN[2] = {}, forN[2] = {}, sweepN[2] = {}, tmN[2][tN] = {};
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
int reached[kNumCalls];
void call(int who, Call k) {
  val(who, uint32_t(k));
  reached[k] += who;
}
void need(bool ok) {
  if (!ok) std::abort();
}
bool tm_answer(int who, Tm t) { return (c.tmMask[t] >> (c.tmN[who][t]++ & 31)) & 1; }
const uint32_t kBtn[3] = {0xd69724b0, 0x8eed688b, 0x83646ce7};
int btn_index(uint32_t hash) {
  for (int i = 0; i < 3; ++i)
    if (kBtn[i] == hash) return i;
  std::abort();
}
uint64_t result_of(uint32_t h) { return (c.resMask >> (h & 15)) & 1 ? (h & 15) + 1 : 0; }
uint32_t ent_id(const uint8_t* e) {
  uint16_t a;
  uint32_t b;
  std::memcpy(&a, e + 8, 2);
  std::memcpy(&b, e + 0xc, 4);
  return (uint32_t(a & 0x7ff) << 20) | (b & 0xfffff);
}
const void* sample_actor() {
  void* x;
  std::memcpy(&x, c.actorObj, 8);
  if (!x) return nullptr;
  return c.xform[0x5f] == 0 ? c.xform : nullptr;
}
void log_jd(int who, const SwingJumpData* jd) {
  val(who, uint8_t(jd != nullptr));
  if (!jd) return;
  put_bytes(who, jd, 0x3f);
  put_bytes(who, reinterpret_cast<const uint8_t*>(jd) + 0x40, 0x18);
}

// The original's side.
MSABI void s_base_enter(void* d, const void*) {
  need(d == c.de);
  call(1, kBaseEnter);
}
MSABI void s_base_upd(void* d, float dt) {
  need(d == c.de);
  call(1, kBaseUpdA), val(1, dt);
}
MSABI void s_land_read(void* d) {
  need(d == c.de);
  call(1, kLandRead);
}
MSABI void s_land_probe(void* d) {
  need(d == c.de);
  call(1, kLandProbe);
}
MSABI void s_cam_blend(void* d) {
  need(d == c.de);
  call(1, kCamBlend);
}
MSABI void s_base_exit(void* d, void*, void*) {
  need(d == c.de);
  call(1, kBaseExit);
}
MSABI void* s_proc(void* d) {
  need(d == c.de);
  return &c.proc;
}
MSABI Mat4* s_basis(void* p, Mat4* out) {
  need(p == &c.proc);
  call(1, kBasis);
  *out = c.basis;
  return out;
}
MSABI const Vec3* s_root(void* a) {
  need(a == c.actorObj);
  call(1, kRoot);
  return &c.root;
}
MSABI float s_actor_event(void* a, uint32_t hash, uint32_t z) {
  need(a == c.actorObj && z == 0);
  call(1, kActorEvent), val(1, hash);
  return hash == 0x3bff28c9 ? c.ev[0] : c.ev[1];
}
MSABI float s_actor_dt(void* a) {
  need(a == c.actorObj);
  call(1, kActorDt);
  return c.adt;
}
MSABI float s_phase(void* d, uint32_t z) {
  need(d == c.de && z == 0);
  call(1, kPhase);
  return c.tip;
}
MSABI float s_in_state(void* d) {
  need(d == c.de);
  call(1, kInState);
  return c.tis;
}
MSABI void* s_find_cfg(void* a, const void* entry, uint32_t hash) {
  need(a == c.actorObj && entry == (c.hasCur ? &c.clips[0] : nullptr) && hash == 0x91a6e23c);
  call(1, kClipEvent);
  return c.cfgOn ? c.cfg : nullptr;
}
void put_event(uint8_t* ev, const SprintMountEvent& e) {
  std::memcpy(ev + 0x144, &e.clipExit, 4);
  std::memcpy(ev + 0x154, &e.clipIdle, 4);
  std::memcpy(ev + 0x164, &e.clipPath, 4);
  ev[0x169] = e.land, ev[0x16a] = e.noFall;
}
MSABI void s_ev_ctor(uint8_t* ev) {
  const void* vt = c.evVt;
  std::memcpy(ev, &vt, 8);
  put_event(ev, c.evDef);
}
MSABI void* s_ev_vf(void*) { return nullptr; }
MSABI void s_ev_parse(uint8_t* ev, void*, void*, void*) { put_event(ev, c.evParsed); }
MSABI void s_nop() {}
MSABI uint64_t s_zero() { return 0; }
MSABI uint32_t* s_handle(void* at, uint32_t* out, uint64_t z) {
  need(at == c.graph + 0x70 && z == 0);
  *out = c.hCur;
  return out;
}
MSABI void* s_lookup(void*, uint32_t h) {
  if (h == c.hCur) return c.hasCur ? &c.clips[0] : nullptr;
  if (h >= c.hFor && h < c.hFor + 3) return &c.clips[1 + (h - c.hFor)];
  need(h == c.hNull);
  return nullptr;
}
MSABI uint32_t* s_clip_for(void* graph, uint32_t* out, uint32_t a, uint64_t z) {
  need(graph == c.graph && z == 0);
  call(1, kClipFor), val(1, a);
  const int n = c.forN[1]++;
  *out = (c.forMask >> (n & 31)) & 1 ? c.hFor + uint32_t(n % 3) : c.hNull;
  return out;
}
MSABI void s_clip_done(void* graph, uint32_t h) {
  need(graph == c.graph);
  call(1, kClipDone), val(1, h);
}
MSABI Mat4* s_sample(void* clip, Mat4* out, const void* actor, float t, uint32_t bone, uint64_t z) {
  need(actor == sample_actor() && z == 0);
  call(1, kSample), val(1, int32_t(static_cast<AnimClip*>(clip) - c.clips)), val(1, t), val(1, bone);
  *out = c.sample;
  return out;
}
MSABI float s_time(void* graph, uint64_t z) {
  need(graph == c.graph && z == 0);
  call(1, kTime);
  return c.lt[c.ltN[1]++ % 3];
}
MSABI float s_dur(void* graph, uint64_t z) {
  need(graph == c.graph && z == 0);
  call(1, kDur);
  return c.dur;
}
MSABI void s_var_get(void* at, float* v, uint32_t hash, uint8_t one) {
  need(at == c.graph + 0x70 && one == 1);
  call(1, kVarGet), val(1, hash), val(1, *v);
  if (c.varOn) *v = c.varVal;
}
MSABI void s_var(void* graph, uint32_t hash, float v) {
  need(graph == c.graph);
  call(1, kVar), val(1, hash), val(1, v);
}
MSABI void* s_btn(void* in, const uint8_t* key) {
  need(in == c.input);
  void* p;
  std::memcpy(&p, key, 8);
  need(p == c.input);
  uint32_t hash;
  std::memcpy(&hash, key + 0x14, 4);
  const int i = btn_index(hash);
  return c.btnOn[i] ? c.btn[i] : nullptr;
}
MSABI bool s_held(void* in, const uint8_t* b, const float* prm) {
  need(in == c.input && b >= c.btn[0] && b < c.btn[2]);
  call(1, kButton), val(1, kBtn[(b - c.btn[0]) / 0x10]);
  put_bytes(1, prm, 20);
  return c.held[(b - c.btn[0]) / 0x10];
}
MSABI bool s_analog(void* in, const uint8_t* b, uint32_t z) {
  need(in == c.input && b == c.btn[2] && z == 0);
  call(1, kSprint);
  return c.sprintOn;
}
MSABI Vec3* s_stick(Vec3* out, void* actor, float* mag, uint32_t a, uint8_t b, float f1, float f2, uint64_t q,
                    uint32_t h1, uint32_t h2, uint8_t b1, uint8_t b2, uint32_t z) {
  need(actor == c.actorObj && a == 0 && b == 1 && f1 == 0.0f && f2 == 0.0f && q == 0 && h1 == 0x4453c00 &&
       h2 == 0x73420c96 && b1 == 0 && b2 == 1 && z == 0);
  call(1, kStick);
  *out = c.stick;
  *mag = c.stickMag;
  return out;
}
MSABI uint32_t* s_sweep(void* world, uint32_t* out, void*, const Vec3* from, const Vec3* to, float radius,
                        uint8_t kind, const char*) {
  need(world == c.worldObj && kind == 2);
  call(1, kSweep), val(1, *from), val(1, *to), val(1, radius);
  *out = c.sweepBase + uint32_t(c.sweepN[1]++);
  return out;
}
MSABI uint64_t s_result(uint32_t* h) {
  call(1, kResult), val(1, *h);
  const uint64_t r = result_of(*h);
  *h = 0xffff;
  return r;
}
MSABI const Vec3* s_hit_pos(uint64_t r, int i) {
  need(r >= 1 && r <= 16 && i == 0);
  return &c.hits[r - 1];
}
MSABI void* s_resolve(const uint64_t* h) {
  need(*h == c.ledgeHandle);
  return c.ledgeExists ? c.entL : nullptr;
}
MSABI void* s_comp(uint8_t* list, const void* cls) {
  auto owner = [&](uint8_t* e) {
    uint16_t n;
    std::memcpy(&n, e + 0x88, 2);
    return list == (n ? e + 0x80 : e + 0x58);
  };
  if (cls == c.clsPath) {
    need(owner(c.entL));
    return c.ledgeCompOn ? c.ledgeComp : nullptr;
  }
  need(cls == c.clsMarkup);
  if (owner(c.entL)) return c.markupLOn ? c.markupL : nullptr;
  need(owner(c.entT));
  return c.markupTOn ? c.markupT : nullptr;
}
MSABI void* s_f0f150(void* comp, uint32_t z) {
  need(comp == c.markupL && z == 0);
  call(1, kF0f150);
  return c.f0f150 ? c.markupL : nullptr;
}
MSABI void s_track_reset(void* t) {
  need(t == c.tracker);
  call(1, kTrackReset);
}
MSABI void s_track_target(void* t, uint32_t id) {
  need(t == c.tracker);
  call(1, kTrackTarget), val(1, id);
}
MSABI void* s_track_markup(void* t) {
  need(t == (c.trackerOn ? c.tracker : nullptr));
  call(1, kTrackMarkup);
  return c.tEntOn ? c.entT : nullptr;
}
MSABI void s_hunter(void* h) {
  need(h == c.hunter);
  call(1, kHunter);
}
MSABI void s_60_on(void* o, uint32_t a, uint32_t b, float f) {
  need(o == c.obj60 && a == 0x3b && b == 2 && f == 0.0f);
  call(1, kC60), val(1, uint8_t(1));
}
MSABI void s_60_off(void* o, uint32_t a, uint32_t b) {
  need(o == c.obj60 && a == 0x3b && b == 2);
  call(1, kC60), val(1, uint8_t(0));
}
MSABI Vec3* s_mover_up(void* m, Vec3* buf) {
  need(m == c.mover);
  call(1, kMoverUp);
  *buf = c.up;
  return buf;
}
MSABI uint8_t* s_cam_dir(void* cm, void*) {
  need(cm == c.cm);
  call(1, kCamDir);
  return c.camInfo;
}
MSABI void s_cam_release(void* cm, uint64_t a, uint64_t b) {
  need(cm == (c.camOn ? c.cm : nullptr) && a == 0 && b == 0);
  call(1, kCamRelease);
}
MSABI void s_cam_target(void* cm, uint32_t z, const Vec3* p, uint32_t one) {
  need(cm == (c.camOn ? c.cm : nullptr) && z == 0 && one == 1);
  call(1, kCamTarget), val(1, *p);
}
MSABI void* s_mod(const uint32_t* h) {
  call(1, kResolve), val(1, *h);
  return c.modOn ? c.mod : nullptr;
}
MSABI const void* s_mod_cls(void* m) {
  need(m == c.mod);
  return c.modIsA ? c.clsFacing : c.clsPath;
}
MSABI bool s_isa(const void* cls, const void* target) { return cls == target; }
MSABI void s_facing_update(void* m, const Vec3* dir) {
  need(m == c.mod);
  call(1, kFacingUpdate), val(1, *dir);
}
MSABI uint32_t* s_facing_create(void* cm, uint32_t* out, uint64_t z, const uint8_t* prm) {
  need(cm == (c.camOn ? c.cm : nullptr) && z == 0);
  float a, b;
  std::memcpy(&a, prm + 0xc, 4);
  std::memcpy(&b, prm + 0x30, 4);
  need(a == 360.0f && b == -1.0f);
  call(1, kFacingCreate);
  put_bytes(1, prm, 12);
  *out = c.newFacing;
  return out;
}
MSABI bool s_ground(void* actor, float* h, void*, float a, float b) {
  need(actor == c.actorObj && a == 2.0f && b == 0.5f);
  call(1, kGround);
  if (c.groundOk) *h = c.ground;
  return c.groundOk;
}
MSABI bool s_f0c150(float a, float b, void* actor) {
  need(actor == c.actorObj && a == 7.0f && b == 5.0f);
  call(1, kF0c150);
  return c.f0c150;
}
MSABI void s_tm1139b70(void* t) {
  need(t == c.tm);
  call(1, kTm1139b70);
}
MSABI bool s_tma98(void* t) {
  need(t == c.tm);
  call(1, kTmA98);
  return tm_answer(1, tA98);
}
MSABI void s_tm113a470(void* t, float f) {
  need(t == c.tm);
  call(1, kTm113a470), val(1, f);
}
MSABI void s_tm11396a0(void* t, float f) {
  need(t == c.tm);
  call(1, kTm11396a0), val(1, f);
}
MSABI bool s_tm178(void* t) {
  need(t == c.tm);
  call(1, kTm178);
  return tm_answer(1, t178);
}
MSABI bool s_tm2a8(void* t, uint8_t a, uint32_t b, const Vec3* dir, const SwingJumpData* jd, float f) {
  need(t == c.tm && f == 0.2f);
  call(1, kTm2a8), val(1, a), val(1, b), val(1, *dir);
  log_jd(1, jd);
  return tm_answer(1, t2a8);
}
MSABI bool s_tm3e0(void* t, uint32_t mask, uint64_t a, uint64_t b) {
  need(t == c.tm && a == 0 && b == 0);
  call(1, kTm3e0), val(1, mask);
  return tm_answer(1, t3e0);
}
MSABI bool s_tm6d8(void* t, void* ent, float tt, uint32_t anim, uint32_t k, float z) {
  need(t == c.tm && ent == (c.ledgeExists ? c.entL : nullptr) && k == 0x10 && z == 0.0f);
  call(1, kTm6d8), val(1, tt), val(1, anim);
  return tm_answer(1, t6d8);
}
MSABI bool s_tm6f0(void* t, const uint8_t* data) {
  need(t == c.tm && data[0] == 1);
  call(1, kTm6f0);
  return tm_answer(1, t6f0);
}
MSABI bool s_tm68(void* t, uint32_t a, uint64_t b, uint64_t d, uint8_t has, uint32_t anim, uint64_t q, float one,
                  uint8_t b1, uint8_t b2, uint8_t b3, uint8_t b4, float z, uint8_t b5) {
  need(t == c.tm && (a & 0xff) == 0 && b == 0 && d == 0 && q == 0 && one == 1.0f && !b1 && !b2 && !b3 && !b4 &&
       z == 0.0f && !b5);
  call(1, kTm68), val(1, has), val(1, anim);
  return tm_answer(1, t68);
}
MSABI bool s_tm358(void* t, void* comp, uint32_t clip) {
  need(t == c.tm);
  const bool have = c.tEntOn && c.markupTOn;
  need(comp == (have ? c.markupT : nullptr));
  call(1, kTm358), val(1, uint8_t(have)), val(1, clip);
  return tm_answer(1, t358);
}
MSABI bool s_tm348(void* t, uint8_t z, uint8_t a, uint8_t b, uint8_t one, void* ent, uint8_t z2) {
  need(t == c.tm && z == 0 && one == 1 && z2 == 0 && ent == (c.ledgeExists ? c.entL : nullptr));
  call(1, kTm348), val(1, a), val(1, b);
  return tm_answer(1, t348);
}
MSABI bool s_tm350(void* t, void* ent, void* ledge) {
  need(t == c.tm && ent == (c.ledgeExists ? c.entL : nullptr));
  void* l;
  std::memcpy(&l, c.de + 0x140, 8);
  need(ledge == l);
  call(1, kTm350);
  return tm_answer(1, t350);
}
MSABI bool s_tm310(void* t, uint8_t a, uint8_t b, uint8_t d, const Vec3* dir) {
  need(t == c.tm && a == 1 && b == 1 && d == 1);
  call(1, kTm310), val(1, *dir);
  return tm_answer(1, t310);
}
MSABI bool s_tm6e8(void* t, uint8_t a, uint64_t b, uint64_t d, uint8_t e, uint8_t f) {
  need(t == c.tm && a == 1 && b == 0 && d == 0 && e == 0 && f == 0);
  call(1, kTm6e8);
  return tm_answer(1, t6e8);
}
MSABI bool s_tm70(void* t, uint32_t type, uint32_t z, uint8_t one, uint8_t has, uint32_t a1, uint32_t a2,
                  uint32_t h, float f, uint8_t b, uint32_t z2, float z3) {
  need(t == c.tm && z == 0 && one == 1 && a1 == a2 && h == 0x6c5e4010 && f == 0.01f && b == 0 && z2 == 0 &&
       z3 == 0.0f);
  call(1, kTm70), val(1, type), val(1, has), val(1, a1);
  return tm_answer(1, t70);
}
MSABI bool s_tmb0(void* t, const Vec3* v, uint8_t a, uint64_t z) {
  need(t == c.tm && z == 0);
  call(1, kTmB0), val(1, *v), val(1, a);
  return tm_answer(1, tB0);
}
MSABI bool s_tm320(void* t, const uint8_t* data) {
  need(t == c.tm);
  call(1, kTm320);
  put_bytes(1, data, 0x1b);
  return tm_answer(1, t320);
}
MSABI void s_jl_ctor(uint8_t* data) { std::memset(data, 0, 0x5c); }
MSABI void s_vault_ctor(uint8_t* data) { std::memset(data, 0xab, 0x40); }
MSABI bool s_request(void* d, const void* cls, const uint8_t* data) {
  need(d == c.de);
  if (cls == c.clsJumpLand) {
    call(1, kJumpLand);
    put_bytes(1, data + 0x46, 2);
    put_bytes(1, data + 0x48, 12);
    val(1, data[0x58]);
    return tm_answer(1, tJump);
  }
  need(cls == c.clsVault);
  call(1, kVault);
  put_bytes(1, data + 0x30, 8);
  val(1, uint8_t(data[0x38]));
  uint8_t sentinel[12];
  std::memset(sentinel, 0xab, 12);
  const bool dir = std::memcmp(data + 0x24, sentinel, 12) != 0;
  val(1, uint8_t(dir));
  if (dir) put_bytes(1, data + 0x24, 12);
  return tm_answer(1, tVault);
}

// The port's side.
struct Port final : SprintMountDriverWorld {
  void BaseOnEnter(const ScaledLedgeData&) override { call(0, kBaseEnter); }
  void BaseUpdateA(float dt) override { call(0, kBaseUpdA), val(0, dt); }
  void LandRead() override { call(0, kLandRead); }
  void LandProbe() override { call(0, kLandProbe); }
  void CameraBlend() override { call(0, kCamBlend); }
  void BaseOnExit() override { call(0, kBaseExit); }
  const SprintMountProc& Processor() override { return c.proc; }
  Mat4 TargetBasis() override {
    call(0, kBasis);
    return c.basis;
  }
  Mat4 ActorMatrix() override {
    void* x;
    std::memcpy(&x, c.actorObj, 8);
    return x ? *reinterpret_cast<const Mat4*>(c.xform) : c.identity;
  }
  Vec3 ActorRoot() override {
    call(0, kRoot);
    return c.root;
  }
  float ActorEvent(uint32_t hash) override {
    call(0, kActorEvent), val(0, hash);
    return hash == 0x3bff28c9 ? c.ev[0] : c.ev[1];
  }
  float ActorDt() override {
    call(0, kActorDt);
    return c.adt;
  }
  float TimeInPhase() override {
    call(0, kPhase);
    return c.tip;
  }
  float TimeInState() override {
    call(0, kInState);
    return c.tis;
  }
  bool ClipEvent(SprintMountEvent* e) override {
    call(0, kClipEvent);
    if (!c.cfgOn) return false;
    *e = c.cfgParse ? c.evParsed : c.evDef;
    return true;
  }
  bool Graph() override { return c.graphOn; }
  const AnimClip* CurrentClip() override { return c.hasCur ? &c.clips[0] : nullptr; }
  const AnimClip* ClipFor(uint32_t anim, uint32_t* h) override {
    call(0, kClipFor), val(0, anim);
    const int n = c.forN[0]++;
    if ((c.forMask >> (n & 31)) & 1) {
      *h = c.hFor + uint32_t(n % 3);
      return &c.clips[1 + n % 3];
    }
    *h = c.hNull;
    return nullptr;
  }
  void ClipDone(uint32_t h) override { call(0, kClipDone), val(0, h); }
  Mat4 SampleBone(const AnimClip* clip, float t, uint32_t bone) override {
    call(0, kSample), val(0, int32_t(clip - c.clips)), val(0, t), val(0, bone);
    return c.sample;
  }
  float LayerTime() override {
    call(0, kTime);
    return c.lt[c.ltN[0]++ % 3];
  }
  float LayerDuration() override {
    call(0, kDur);
    return c.dur;
  }
  bool LayerDone() override { return !(c.graph[0xa0] & 1) || (c.graph[0xa8] & 1); }
  float GraphVarGet(uint32_t hash) override {
    call(0, kVarGet), val(0, hash), val(0, 0.0f);
    return c.varOn ? c.varVal : 0.0f;
  }
  void GraphVar(uint32_t hash, float v) override { call(0, kVar), val(0, hash), val(0, v); }
  bool Button(uint32_t hash, float window) override {
    const int i = btn_index(hash);
    if (!c.inputOn || !c.btnOn[i]) return false;
    call(0, kButton), val(0, hash);
    const float prm[5] = {0.0f, window, 0.0f, 0.2f, 0.2f};
    put_bytes(0, prm, 20);
    return c.held[i];
  }
  bool SprintAnalog() override {
    if (!c.inputOn || !c.btnOn[2]) return false;
    call(0, kSprint);
    return c.sprintOn;
  }
  Vec3 Stick(float* mag) override {
    call(0, kStick);
    *mag = c.stickMag;
    return c.stick;
  }
  uint32_t DismountSweep(float radius, const Vec3& from, const Vec3& to) override {
    call(0, kSweep), val(0, from), val(0, to), val(0, radius);
    return c.sweepBase + uint32_t(c.sweepN[0]++);
  }
  uint64_t SweepResult(uint32_t* h) override {
    call(0, kResult), val(0, *h);
    const uint64_t r = result_of(*h);
    *h = 0xffff;
    return r;
  }
  Vec3 HitPosition(uint64_t r) override { return c.hits[r - 1]; }
  bool LedgeEntity() override { return c.ledgeExists; }
  uint8_t PathKind() override { return c.ledgeCompOn ? c.pathKind : 0; }
  bool PathComponent() override { return c.ledgeExists && c.ledgeCompOn; }
  bool PathBit16() override { return c.pathBit; }
  bool MarkupTarget() override {
    if (!c.markupLOn) return false;
    call(0, kF0f150);
    return c.f0f150;
  }
  bool Tracker() override { return c.trackerOn; }
  void TrackerReset() override { call(0, kTrackReset); }
  void TrackerTarget() override { call(0, kTrackTarget), val(0, ent_id(c.entL)); }
  int TrackerMarkup() override {
    call(0, kTrackMarkup);
    return c.tEntOn && c.markupTOn ? c.markupByte : -1;
  }
  void HunterReset() override {
    if (c.hunterOn) call(0, kHunter);
  }
  void Cache60(bool on) override {
    if (c.on60) call(0, kC60), val(0, uint8_t(on));
  }
  bool Look() override { return c.lookOn; }
  void LookAt(const Vec3& dir) override {
    std::memcpy(c.look[0] + 0x490, &dir, 12);
    c.look[0][0x49c] = 1;
  }
  void LookOff() override { c.look[0][0x49c] = 0; }
  bool Mover() override { return c.moverOn; }
  Vec3 MoverUp() override {
    call(0, kMoverUp);
    return c.up;
  }
  SprintMountMover MoverState() override {
    SprintMountMover m;
    std::memcpy(&m.pos, c.mover + 0x2d4, 12);
    std::memcpy(&m.normal, c.mover + 0x2e0, 12);
    std::memcpy(&m.up, c.mover + 0x2ec, 12);
    std::memcpy(&m.offset, c.mover + 0x304, 12);
    std::memcpy(&m.prev, c.mover + 0x3c4, 12);
    std::memcpy(&m.dt, c.mover + 0x44c, 4);
    m.f716 = c.mover[0x716];
    return m;
  }
  Vec3 CameraDirection() override {
    call(0, kCamDir);
    Vec3 v;
    std::memcpy(&v, c.camInfo + 0x18, 12);
    return v;
  }
  uint32_t CameraHandle() override { return c.camOn ? c.camHandle : 0; }
  void CameraRelease() override { call(0, kCamRelease); }
  void CameraTargetAt(const Vec3& p) override { call(0, kCamTarget), val(0, p); }
  bool FacingUpdate(uint32_t h, const Vec3& dir) override {
    call(0, kResolve), val(0, h);
    if (!c.modOn || !c.modIsA) return false;
    call(0, kFacingUpdate), val(0, dir);
    return true;
  }
  uint32_t FacingCreate(const Vec3& dir) override {
    call(0, kFacingCreate), val(0, dir);
    return c.newFacing;
  }
  bool GroundBelow(float* h) override {
    call(0, kGround);
    if (c.groundOk) *h = c.ground;
    return c.groundOk;
  }
  bool F0c150() override {
    call(0, kF0c150);
    return c.f0c150;
  }
  void Tm1139b70() override { call(0, kTm1139b70); }
  bool TmA98() override {
    call(0, kTmA98);
    return tm_answer(0, tA98);
  }
  void Tm113a470(float t) override { call(0, kTm113a470), val(0, t); }
  void Tm11396a0(float t) override { call(0, kTm11396a0), val(0, t); }
  bool TmE38() override { return c.tmE38; }
  bool Tm7c4() override { return c.tm7c4; }
  bool Tm178() override {
    call(0, kTm178);
    return tm_answer(0, t178);
  }
  bool Tm2a8(uint8_t a, uint32_t b, const Vec3& dir, const SwingJumpData* jd) override {
    call(0, kTm2a8), val(0, a), val(0, b), val(0, dir);
    log_jd(0, jd);
    return tm_answer(0, t2a8);
  }
  bool Tm3e0(uint32_t mask) override {
    call(0, kTm3e0), val(0, mask);
    return tm_answer(0, t3e0);
  }
  bool Tm6d8(float t, uint32_t anim) override {
    call(0, kTm6d8), val(0, t), val(0, anim);
    return tm_answer(0, t6d8);
  }
  bool Tm6f0() override {
    call(0, kTm6f0);
    return tm_answer(0, t6f0);
  }
  bool Tm68(uint32_t anim) override {
    call(0, kTm68), val(0, uint8_t(anim != 0)), val(0, anim);
    return tm_answer(0, t68);
  }
  bool Tm358(uint32_t clip) override {
    call(0, kTm358), val(0, uint8_t(c.tEntOn && c.markupTOn)), val(0, clip);
    return tm_answer(0, t358);
  }
  bool Tm348(uint8_t a, bool b) override {
    call(0, kTm348), val(0, a), val(0, uint8_t(b));
    return tm_answer(0, t348);
  }
  bool Tm350() override {
    call(0, kTm350);
    return tm_answer(0, t350);
  }
  bool Tm310(const Vec3& dir) override {
    call(0, kTm310), val(0, dir);
    return tm_answer(0, t310);
  }
  bool Tm6e8() override {
    call(0, kTm6e8);
    return tm_answer(0, t6e8);
  }
  bool Tm70(uint32_t type, uint32_t anim) override {
    call(0, kTm70), val(0, type), val(0, uint8_t(anim != 0)), val(0, anim);
    return tm_answer(0, t70);
  }
  bool TmB0(const Vec3& v, bool a) override {
    call(0, kTmB0), val(0, v), val(0, uint8_t(a));
    return tm_answer(0, tB0);
  }
  bool Tm320(const Vec3& dir, float dist, bool b19, bool b1a) override {
    call(0, kTm320);
    uint8_t data[0x1b] = {};
    std::memcpy(data + 4, &dir, 12);
    std::memcpy(data + 0x14, &dist, 4);
    data[0x19] = b19, data[0x1a] = b1a;
    put_bytes(0, data, 0x1b);
    return tm_answer(0, t320);
  }
  bool RequestJumpLand(uint32_t anim, float var, float speed) override {
    call(0, kJumpLand), val(0, uint16_t(0x40)), val(0, anim), val(0, var), val(0, speed), val(0, uint8_t(8));
    return tm_answer(0, tJump);
  }
  bool RequestVault(uint32_t anim, float f, uint8_t bits, const Vec3* dir) override {
    call(0, kVault), val(0, anim), val(0, f), val(0, uint8_t(0xa8 | bits)), val(0, uint8_t(dir != nullptr));
    if (dir) val(0, *dir);
    return tm_answer(0, tVault);
  }
};

Vec3 rand_vec(Rng& r, float lo, float hi) { return {pick(r, lo, hi), pick(r, lo, hi), pick(r, lo, hi)}; }
Vec3 rand_dir(Rng& r) {
  if (r.chance(3)) return {ext(r), ext(r), ext(r)};
  const float a = r.uni(-3.2f, 3.2f);
  return {std::cos(a), r.chance(50) ? 0.0f : r.uni(-0.3f, 0.3f), std::sin(a)};
}
Mat4 rand_pose(Rng& r, const Vec3& at, float span) {
  const float yaw = r.uni(-3.2f, 3.2f), pitch = r.chance(50) ? 0.0f : r.uni(-0.5f, 0.5f);
  const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
  Mat4 m{{{cy, 0, -sy, 0}, {sy * sp, cp, cy * sp, 0}, {sy * cp, -sp, cy * cp, 0}, {0, 0, 0, 1}}};
  m.r[3] = {at.x + r.uni(-span, span), at.y + r.uni(-span, span), at.z + r.uni(-span, span), 1};
  if (r.chance(3)) m.r[r.next() % 4].x = ext(r);
  return m;
}
void rand_clip(Rng& r, AnimClip& a) {
  for (size_t b = 0; b < sizeof a; ++b) reinterpret_cast<uint8_t*>(&a)[b] = uint8_t(r.next());
  a.hash = rand_anim(r);
  a.phase = pick(r, 0, 1), a.duration = pick(r, 0, 3), a.rate = r.chance(50) ? 1.0f : pick(r, -3, 3);
}
uint32_t tm_mask(Rng& r, int pct) {
  uint32_t m = 0;
  for (int b = 0; b < 32; ++b) m |= uint32_t(r.chance(pct)) << b;
  return m;
}
void put(uint8_t* at, const void* p) { std::memcpy(at, &p, 8); }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_sprint_mount_driver_oracle"};
  Rng r(1);

  const struct {
    uint64_t rva;
    const void* fn;
  } stubs[] = {
      {0x121f490, (const void*)&s_base_enter},  {0x1219370, (const void*)&s_base_upd},
      {0x1220ba0, (const void*)&s_land_read},   {0x1220840, (const void*)&s_land_probe},
      {0x1220520, (const void*)&s_cam_blend},   {0x121f740, (const void*)&s_base_exit},
      {0x119f3f0, (const void*)&s_proc},        {0x121cd20, (const void*)&s_basis},
      {0x378800, (const void*)&s_root},         {0x3256ed0, (const void*)&s_actor_event},
      {0x28a5370, (const void*)&s_actor_dt},    {0x3673d20, (const void*)&s_phase},
      {0x3673d70, (const void*)&s_in_state},    {0x3256dd0, (const void*)&s_find_cfg},
      {0x23cbc70, (const void*)&s_ev_ctor},     {0x309fe10, (const void*)&s_nop},
      {0x30a38f0, (const void*)&s_ev_parse},    {0x23dc060, (const void*)&s_nop},
      {0x23cdc80, (const void*)&s_nop},         {0x28d2480, (const void*)&s_handle},
      {0x28b6720, (const void*)&s_lookup},      {0x28ce180, (const void*)&s_clip_for},
      {0x28cc150, (const void*)&s_clip_done},   {0x28da300, (const void*)&s_sample},
      {0x2af4760, (const void*)&s_zero},        {0x28cc750, (const void*)&s_time},
      {0x28cc330, (const void*)&s_dur},         {0x28d2a10, (const void*)&s_var_get},
      {0x28cebc0, (const void*)&s_var},         {0x29e1050, (const void*)&s_btn},
      {0x29deee0, (const void*)&s_held},        {0x29df9b0, (const void*)&s_analog},
      {0x144e060, (const void*)&s_stick},       {0x2bcdee0, (const void*)&s_nop},
      {0x2be4170, (const void*)&s_zero},        {0x2bd6cd0, (const void*)&s_nop},
      {0x2bd6bc0, (const void*)&s_nop},         {0x2bd6b90, (const void*)&s_nop},
      {0x2c00900, (const void*)&s_sweep},       {0x2beea10, (const void*)&s_result},
      {0x2bf1a40, (const void*)&s_hit_pos},     {0x34d2d20, (const void*)&s_resolve},
      {0x29bd860, (const void*)&s_comp},        {0x29bea20, (const void*)&s_comp},
      {0xf0f150, (const void*)&s_f0f150},       {0xf2edb0, (const void*)&s_track_reset},
      {0xf32bb0, (const void*)&s_track_target}, {0xf2fde0, (const void*)&s_track_markup},
      {0x10a3130, (const void*)&s_hunter},      {0x105c380, (const void*)&s_cam_release},
      {0x1061090, (const void*)&s_cam_target},  {0x29bd7b0, (const void*)&s_mod},
      {0x29ba530, (const void*)&s_isa},         {0x9ad7c0, (const void*)&s_facing_update},
      {0x105fce0, (const void*)&s_facing_create}, {0xf0bf60, (const void*)&s_ground},
      {0xf0c150, (const void*)&s_f0c150},       {0x1139b70, (const void*)&s_tm1139b70},
      {0x1135fb0, (const void*)&s_tma98},       {0x113a470, (const void*)&s_tm113a470},
      {0x11396a0, (const void*)&s_tm11396a0},   {0x1134ec0, (const void*)&s_nop},
      {0x12e5f60, (const void*)&s_jl_ctor},     {0x133d560, (const void*)&s_vault_ctor},
      {0x119fac0, (const void*)&s_request},
  };
  for (const auto& s : stubs) o.exe.patch_jump(s.rva, s.fn);
  c.identity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  o.exe.ref<Mat4>(0xa019980) = c.identity;
  o.exe.ref<void*>(0x9f57530) = c.worldObj;
  c.clsPath = &o.exe.ref<uint8_t>(0xb1f8b70);
  c.clsMarkup = &o.exe.ref<uint8_t>(0xb1f0c00);
  c.clsFacing = &o.exe.ref<uint8_t>(0xae74670);
  c.clsJumpLand = &o.exe.ref<uint8_t>(0xb246af0);
  c.clsVault = &o.exe.ref<uint8_t>(0xb24ba40);
  const struct {
    size_t off;
    const void* fn;
  } tmSlots[] = {{0x68, (const void*)&s_tm68},   {0x70, (const void*)&s_tm70},   {0xb0, (const void*)&s_tmb0},
                 {0x178, (const void*)&s_tm178}, {0x2a8, (const void*)&s_tm2a8}, {0x310, (const void*)&s_tm310},
                 {0x320, (const void*)&s_tm320}, {0x348, (const void*)&s_tm348}, {0x350, (const void*)&s_tm350},
                 {0x358, (const void*)&s_tm358}, {0x3e0, (const void*)&s_tm3e0}, {0x6d8, (const void*)&s_tm6d8},
                 {0x6e8, (const void*)&s_tm6e8}, {0x6f0, (const void*)&s_tm6f0}};
  for (const auto& s : tmSlots) c.tmVt[s.off / 8] = s.fn;
  c.camVt[0x78 / 8] = (const void*)&s_cam_dir;
  c.moverVt[0x88 / 8] = (const void*)&s_mover_up;
  c.vt60[0x50 / 8] = (const void*)&s_60_on;
  c.vt60[0x58 / 8] = (const void*)&s_60_off;
  c.modVt[0x48 / 8] = (const void*)&s_mod_cls;
  c.evVt[0x38 / 8] = c.evVt[0x48 / 8] = c.evVt[0x50 / 8] = (const void*)&s_ev_vf;
  put(c.tm, c.tmVt);
  put(c.tm + 0x50, c.tmSub);
  put(c.cm, c.camVt);
  put(c.mover, c.moverVt);
  put(c.obj60, c.vt60);
  put(c.mod, c.modVt);
  const uint8_t* const vtables[2] = {&o.exe.ref<uint8_t>(0x5459ed8), &o.exe.ref<uint8_t>(0x545a200)};

  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x131b150);
  auto o_enter_vault = o.fn<MSABI void (*)(void*, const void*)>(0x131dce0);
  auto o_batch = o.fn<MSABI void (*)(void* const*, int, float)>(0x131cbe0);
  auto o_check = o.fn<MSABI bool (*)(void*)>(0x131b6a0);
  auto o_check_vault = o.fn<MSABI bool (*)(void*)>(0x131dd40);
  auto o_exit = o.fn<MSABI void (*)(void*, void*, void*)>(0x131b5c0);
  auto o_camera = o.fn<MSABI void (*)(void*, float)>(0x131c500);

  static SprintMountDriver d0, de, dp;
  static LedgeRef ledge;
  static uint8_t look0[0x4a0];
  SprintMountData req;
  const char* names[6] = {"OnEnter", "update", "CheckTransitions", "ToVault CheckTransitions", "OnExit", "vf19"};
  int n_mode[6] = {}, n_vault = 0, n_deep[2] = {}, n_true[2] = {}, n_turned = 0;
  for (int i = 0; i < n; ++i) {
    const int mode = int(r.next() % 6);
    const bool vault = mode == 3 || r.chance(25);
    n_mode[mode]++, n_vault += vault;

    // World.
    std::memset(&ledge, 0, sizeof ledge);
    ledge.point = {r.uni(-100, 100), r.uni(-10, 60), r.uni(-100, 100)};
    ledge.t = pick(r, 0, 1);
    c.ledgeHandle = r.next();
    std::memcpy(ledge.handle, &c.ledgeHandle, 8);
    c.basis = rand_pose(r, ledge.point, 0.2f);
    const Vec3 at{c.basis.r[3].x, c.basis.r[3].y, c.basis.r[3].z};
    const Mat4 am = rand_pose(r, {at.x + r.uni(-2, 2), at.y - near(r, 1.0f, -2, 3), at.z + r.uni(-2, 2)}, 0);
    for (size_t b = 0; b < sizeof c.xform; ++b) c.xform[b] = uint8_t(r.next());
    std::memcpy(c.xform, &am, sizeof am);
    if (r.chance(70)) c.xform[0x5f] = 0;
    put(c.actorObj, r.chance(95) ? c.xform : nullptr);
    for (uint8_t* e : {c.entL, c.entT}) {
      for (size_t b = 0; b < 0x10; ++b) e[b] = uint8_t(r.next());
      const uint16_t w88 = r.chance(50) ? 0 : uint16_t(1 + r.next() % 4);
      std::memcpy(e + 0x88, &w88, 2);
    }
    c.root = r.chance(90) ? Vec3{am.r[3].x, am.r[3].y, am.r[3].z} : rand_vec(r, -100, 100);
    c.sample = rand_pose(r, {0, 0, 0}, 2);
    c.stick = rand_dir(r);
    c.stickMag = near_any(r, (const float[]){0.04f, 0.05f}, 0, 1);
    c.up = r.chance(80) ? Vec3{0, 1, 0} : rand_dir(r);
    for (Vec3& h : c.hits) {
      const float hs[] = {-0.45f, -1.75f, 0.0f};
      const float dy = near_any(r, hs, -3, 1);
      h = {at.x + r.uni(-4, 4), at.y + dy, at.z + r.uni(-4, 4)};
      // The probe read compares hit y - target y with -0.45 and -1.75: find a hit y that gives dy exactly.
      for (int s = 0; s < 8 && h.y - at.y != dy; ++s)
        h.y = std::nextafter(h.y, h.y - at.y < dy ? INFINITY : -INFINITY);
    }
    for (float& t : c.lt) t = pick(r, 0, 2);
    c.dur = pick(r, 0, 2), c.adt = r.chance(5) ? ext(r) : r.uni(0, 0.05f);
    c.tip = pick(r, 0, 2), c.tis = near(r, 0.03f, 0, 0.3f);
    c.ev[0] = r.chance(20) ? -1.0f : pick(r, 0, 2), c.ev[1] = r.chance(20) ? -1.0f : pick(r, 0, 2);
    c.hCur = uint32_t(r.next()) | 1, c.hFor = c.hCur + 2, c.hNull = c.hCur + 6;
    c.forMask = r.chance(80) ? ~0u : uint32_t(r.next());
    c.sweepBase = uint32_t(r.next()), c.resMask = uint32_t(r.next());
    c.newFacing = uint32_t(r.next()), c.camHandle = uint32_t(r.next());
    for (int t = 0; t < tN; ++t) c.tmMask[t] = tm_mask(r, r.chance(30) ? 0 : 15);
    c.varOn = r.chance(80), c.varVal = pick(r, -1, 1);
    c.hasCur = mode == 0 || mode == 3 || r.chance(90);
    c.graphOn = mode != 5 || r.chance(95);
    c.ledgeExists = r.chance(85), c.ledgeCompOn = r.chance(80), c.pathBit = r.chance(20);
    const uint8_t kinds[] = {0, 3, 6, 1, 2};
    c.pathKind = kinds[r.next() % 5];
    c.ledgeComp[0x87] = c.pathKind;
    const uint32_t w78 = c.pathBit ? 0x10000u : uint32_t(r.next()) & ~0x10000u;
    std::memcpy(c.ledgeComp + 0x78, &w78, 4);
    c.markupLOn = r.chance(70), c.f0f150 = r.chance(70);
    c.trackerOn = r.chance(80), c.tEntOn = r.chance(70), c.markupTOn = r.chance(70);
    c.markupByte = r.chance(60) ? 0 : flag(r);
    c.markupT[0x131] = c.markupByte;
    // Only vf19 tests the graph. The originals do not test the camera manager in OnEnter or the mover in
    // CheckTransitions and vf19.
    c.hunterOn = r.chance(80), c.on60 = r.chance(80), c.lookOn = r.chance(80);
    c.moverOn = mode == 2 || mode == 3 || mode == 5 || r.chance(90);
    c.camOn = mode == 0 || r.chance(95), c.inputOn = r.chance(90);
    for (int b = 0; b < 3; ++b) c.btnOn[b] = r.chance(90), c.held[b] = r.chance(40);
    c.sprintOn = r.chance(40);
    c.modOn = r.chance(60), c.modIsA = r.chance(70);
    c.cfgOn = r.chance(70), c.cfgParse = r.chance(60);
    const uint64_t cfg0 = c.cfgParse ? 0x1001 : 0x1000;
    std::memcpy(c.cfg, &cfg0, 8);
    for (SprintMountEvent* e : {&c.evDef, &c.evParsed}) {
      e->clipExit = r.chance(50) ? 0 : rand_anim(r), e->clipIdle = r.chance(50) ? 0 : rand_anim(r);
      e->clipPath = r.chance(50) ? 0 : rand_anim(r), e->land = r.chance(30), e->noFall = r.chance(30);
    }
    c.groundOk = r.chance(60), c.ground = pick(r, -1, 2);
    c.f0c150 = r.chance(50);
    c.tmE38 = r.chance(30), c.tm7c4 = r.chance(20);
    c.tmSub[0xe38] = c.tmE38;
    c.tm[0x7c4] = c.tm7c4 ? uint8_t(1 | (r.next() & 0xfe)) : uint8_t(r.next() & 0xfe);
    c.graph[0xa0] = uint8_t(r.next()), c.graph[0xa8] = uint8_t(r.next());
    for (size_t b = 0x2d0; b < 0x720; ++b) c.mover[b] = uint8_t(r.next());
    for (const size_t off : {size_t(0x2d4), size_t(0x2e0), size_t(0x2ec), size_t(0x304), size_t(0x3c4)}) {
      const Vec3 v = off == 0x2ec || off == 0x2e0 ? (r.chance(80) ? Vec3{0, 1, 0} : rand_dir(r)) : rand_vec(r, -5, 5);
      std::memcpy(c.mover + off, &v, 12);
    }
    const float mdt = r.chance(10) ? 0.0f : pick(r, 0, 0.05f);
    std::memcpy(c.mover + 0x44c, &mdt, 4);
    c.mover[0x716] = flag(r);
    const Vec3 cd = rand_dir(r);
    std::memcpy(c.camInfo + 0x18, &cd, 12);
    std::memcpy(c.cm + 0x220, &c.camHandle, 4);
    put(c.cache + 0x50, c.graphOn ? c.graph : nullptr);
    put(c.cache + 0x60, c.on60 ? c.obj60 : nullptr);
    put(c.cache + 0xe8, c.lookOn ? c.look[1] : nullptr);
    put(c.cache + 0xf8, c.moverOn ? c.mover : nullptr);
    put(c.cache + 0x108, c.camOn ? c.cm : nullptr);
    put(c.cache + 0x240, c.hunterOn ? c.hunter : nullptr);
    put(c.cache + 0x250, c.trackerOn ? c.tracker : nullptr);
    put(c.inputHold + 0x50, c.inputOn ? c.input : nullptr);
    for (uint8_t& b : look0) b = uint8_t(r.next());

    // Processor.
    for (size_t b = 0x100; b < sizeof c.proc; ++b) reinterpret_cast<uint8_t*>(&c.proc)[b] = uint8_t(r.next());
    c.proc.s.anim = rand_anim(r);
    c.proc.s.rate = r.chance(50) ? 1.0f : pick(r, -3, 3);
    c.proc.s.tEnd = pick(r, 0, 2);
    c.proc.s.f2a1 = flag(r);
    c.proc.maxAngle = pick(r, 0, 90);
    c.proc.leadAnim = r.chance(30) ? 0 : rand_anim(r), c.proc.turnAnim = r.chance(40) ? 0 : rand_anim(r);
    c.proc.exitAnim = r.chance(40) ? 0 : rand_anim(r);
    c.proc.turn = pick(r, -1, 1);
    if (r.chance(10)) c.tip = c.proc.s.tEnd - 0.01f;

    // Clips.
    for (AnimClip& a : c.clips) rand_clip(r, a);
    {
      const uint32_t picks[] = {c.proc.s.anim, c.proc.exitAnim, c.proc.leadAnim, c.proc.turnAnim};
      if (r.chance(60)) c.clips[0].hash = picks[r.next() % 4];
    }

    // Driver.
    for (size_t b = 0; b < sizeof d0; ++b) reinterpret_cast<uint8_t*>(&d0)[b] = uint8_t(r.next());
    std::memset(d0.base, 0, sizeof d0.base);
    std::memcpy(d0.base, &vtables[vault], 8);
    put(d0.base + 0x10, c.actorObj);
    const float scale = r.chance(80) ? 1.0f : pick(r, 0, 2);
    std::memcpy(d0.base + 0x18, &scale, 4);
    d0.base[0x25] = r.chance(85) ? 1 : uint8_t(r.next() & 3);
    put(d0.base + 0x110, c.tm);
    put(d0.base + 0x128, c.cache);
    put(d0.base + 0x130, c.inputHold);
    {
      ScaledLedgeDriver& b = *reinterpret_cast<ScaledLedgeDriver*>(&d0);
      b.ledge = &ledge;
      b.vault = {at.x, at.y + near(r, 0.0f, -1, 1), at.z};
      b.anim = r.chance(70) ? c.proc.s.anim : rand_anim(r);
      b.exitTime = r.chance(30) ? -1.0f : pick(r, 0, 2);
      b.beam = flag(r);
    }
    for (uint32_t& s : d0.sweep) s = uint32_t(r.next());
    for (int b = 0; b < 12; ++b) {
      const float hs[] = {-0.45f, -1.75f};
      d0.dropHeight[b] = r.chance(10) ? 1e30f : near_any(r, hs, -3, 1);
      d0.dropAt[b] = r.chance(90) ? float(b + 1) * 0.375f : pick(r, 0, 5);
    }
    d0.dir = rand_dir(r);
    d0.wallDist = near(r, float(1 + r.next() % 12) * 0.375f, 0, 6);
    {
      const float dd[] = {1.1f, 3.0f, 0.85f, -1.0f};
      d0.dropDist = near_any(r, dd, -1, 4);
    }
    d0.drop = flag(r), d0.deepDrop = flag(r), d0.probes = flag(r);
    d0.facing = r.chance(50) ? c.camHandle : uint32_t(r.next());
    d0.camDir = rand_dir(r);
    // CheckTransitions reads the layer time for the step test, then for +0x24c, then for +0x250.
    d0.exitAt = r.chance(30) ? 1e30f : r.chance(5) ? NAN : near(r, c.lt[r.chance(70) ? 1 : 0], 0, 2);
    d0.chainAt = r.chance(30) ? 1e30f : r.chance(5) ? NAN : near(r, c.lt[r.chance(70) ? 2 : 1], 0, 2);
    d0.leadLen = pick(r, 0, 1), d0.turnLen = r.chance(40) ? 0.0f : pick(r, 0, 1);
    d0.mountLen = r.chance(40) ? 0.0f : pick(r, 0, 2), d0.exitLen = pick(r, 0, 1);
    d0.camTarget = rand_vec(r, -100, 100);
    d0.stick = rand_dir(r), d0.stickMag = near_any(r, (const float[]){0.04f, 0.05f}, 0, 1);
    {
      const float ss[] = {0.2f, 0.33f, 0.5f};
      d0.sinceA = near_any(r, ss, 0, 2), d0.sinceB = near_any(r, ss, 0, 2);
    }
    d0.sprint = flag(r), d0.pathKind = flag(r), d0.phaseEnd = flag(r);
    d0.vault = vault ? 1 : (r.chance(80) ? 0 : flag(r));
    d0.exited = flag(r), d0.f28d = flag(r);
    d0.eventClip = r.chance(50) ? reinterpret_cast<ScaledLedgeDriver*>(&d0)->anim : rand_anim(r);
    d0.clipExit = r.chance(50) ? 0 : rand_anim(r), d0.clipIdle = r.chance(50) ? 0 : rand_anim(r);
    d0.clipPath = r.chance(50) ? 0 : rand_anim(r);
    d0.land = r.chance(20), d0.noFall = r.chance(20), d0.camFacing = flag(r);
    d0.vaultAnim = rand_anim(r), d0.vaultF = pick(r, 0, 2), d0.vaultFlag = uint8_t(r.next());
    if (mode == 2 && r.chance(50)) {
      // Into the exit transitions: the clip playing is the mount or exit clip and it has ended or reached +0x24c.
      ScaledLedgeDriver& b = *reinterpret_cast<ScaledLedgeDriver*>(&d0);
      c.hasCur = true;
      c.clips[0].hash = c.proc.exitAnim ? c.proc.exitAnim : b.anim;
      if (r.chance(50)) {
        c.graph[0xa0] = 0;
      } else {
        c.graph[0xa0] = 1, c.graph[0xa8] = 0, c.dur = 1e30f;
        if (r.chance(50)) d0.exitAt = c.lt[1];
      }
      for (int t = 0; t < tN; ++t) c.tmMask[t] = tm_mask(r, 5);
      d0.pathKind = r.chance(70) ? 0 : d0.pathKind;
      c.tmE38 = r.chance(10);
      c.tmSub[0xe38] = c.tmE38;
    }
    if (mode == 3) c.clips[0].duration = near(r, c.lt[0] + c.adt * 0.5f, 0, 2);

    for (size_t b = 0; b < sizeof req; ++b) reinterpret_cast<uint8_t*>(&req)[b] = uint8_t(r.next());
    std::memcpy(req.d.handle, &c.ledgeHandle, 8);
    req.markup = flag(r), req.f89 = flag(r), req.f8a = flag(r), req.f8b = flag(r);
    const float dt = r.chance(5) ? ext(r) : r.uni(0.001f, 0.05f);

    // Run both.
    de = d0, dp = d0;
    c.de = reinterpret_cast<uint8_t*>(&de);
    for (int who = 0; who < 2; ++who) {
      c.log[who].clear();
      c.ltN[who] = c.forN[who] = c.sweepN[who] = 0;
      for (int& m : c.tmN[who]) m = 0;
      std::memcpy(c.look[who], look0, sizeof look0);
    }
    Port port;
    bool re = false, rp = false;
    if (mode == 0) {
      (vault ? o_enter_vault : o_enter)(&de, &req);
      SprintMountDriverOnEnter(dp, vault, req, port);
    } else if (mode == 1) {
      void* const list[2] = {&de, &de};
      o_batch(list, 1, dt);
      SprintMountDriverUpdate(dp, dt, port);
    } else if (mode == 2) {
      re = o_check(&de);
      rp = SprintMountCheckTransitions(dp, port);
    } else if (mode == 3) {
      re = o_check_vault(&de);
      rp = SprintMountToVaultCheckTransitions(dp, port);
    } else if (mode == 4) {
      o_exit(&de, nullptr, nullptr);
      SprintMountDriverOnExit(dp, port);
    } else {
      o_camera(&de, dt);
      SprintMountCameraMotion(dp, dt, port);
    }
    if (mode == 2 || mode == 3) n_true[mode - 2] += re;
    if (mode == 1) n_deep[0] += de.deepDrop == 1, n_deep[1] += de.drop == 1 && de.dropDist > 1.1f;
    if (mode == 5) n_turned += !de.vault && de.turnLen > 0.0f;

    char what[64];
    auto cmp = [&](const void* got, const void* want, size_t size, const char* part) {
      std::snprintf(what, sizeof what, "%s %s", names[mode], part);
      if (std::memcmp(got, want, size))
        for (size_t b = 0; b < size; ++b)
          if (static_cast<const uint8_t*>(got)[b] != static_cast<const uint8_t*>(want)[b]) {
            std::fprintf(stderr, "  case %d: %s first differs at +%#zx\n", i, what, b);
            break;
          }
      k.eq_bytes({static_cast<const uint8_t*>(got), size}, {static_cast<const uint8_t*>(want), size}, what, i);
    };
    cmp(&dp, &de, sizeof de, "driver");
    cmp(c.look[0], c.look[1], sizeof look0, "look");
    cmp(c.log[0].data(), c.log[1].data(), std::min(c.log[0].size(), c.log[1].size()), "call log");
    k.eq_u32(uint32_t(c.log[0].size()), uint32_t(c.log[1].size()), "call log size", i);
    if (mode == 2 || mode == 3) k.eq_u32(uint32_t(rp), uint32_t(re), "result", i);
  }
  std::fprintf(stderr,
               "%d cases: %d OnEnter, %d update, %d CheckTransitions (%d true), %d ToVault CheckTransitions (%d true), "
               "%d OnExit, %d vf19 (%d with a turn clip); %d as ToVault; updates ending with a deep drop %d, a far "
               "drop %d\n",
               n, n_mode[0], n_mode[1], n_mode[2], n_true[0], n_mode[3], n_true[1], n_mode[4], n_mode[5], n_turned,
               n_vault, n_deep[0], n_deep[1]);
  std::fprintf(stderr, "original calls by kind:");
  for (int kind = 1; kind < kNumCalls; ++kind) std::fprintf(stderr, " %d", reached[kind]);
  std::fprintf(stderr, "\n");
  return k.report();
}
