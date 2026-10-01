// Oracle test of the HeroStateSprintMount / HeroStateSprintMountToVault processor (port/state/sprint_mount.cpp):
// the originals OnEnter 0x1318650 / 0x131da30, update 0x131a550, OnExit 0x1319690, chooser vf26 0x13198c0 /
// 0x131daf0 and its turn helper 0x131a320 from Spider-Man2.exe with the real vtables (0x5459d58, 0x545a100) and
// the math running for real (Mat4_Mul, BasisFromDirectionPos, Normalize, LinearStep, 0x3127b50, RotateVector,
// 0x3129720). The ScaledAnimToLedge base (0x121bc90, 0x121c520, 0x121cd20, 0x121cc80, 0x121d320, 0x121c130),
// the anim graph, collision queries, entity and component lookups, events and the mover are logging stubs.
// The port runs on a copy of the same processor with a SprintMountWorld that logs the same way. Compares the
// whole 0x318-byte processor, the three clip instances, the camera target component, the chooser outputs and
// the call logs, on random states.
// Needs the game files. Usage: state_sprint_mount_oracle <recordings> <test set> [cases]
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
    0x4cb814b8, 0x14ab83b5, 0x47ff383c, 0xadc63069, 0xdb318ed2, 0x838832d5, 0xb6b729db, 0xbdf0055f, 0xeea4bed6,
    0xf57f8c6e, 0x0cc72261, 0x228920dd, 0x6cbf2f55, 0x42f12de9, 0xbc41fbf5, 0xfe51892e, 0x88a63795, 0xa6e83529,
    0xd01f8b92, 0xdfaef7c8, 0xafd5ec47, 0x3b360b5b, 0x157809e7, 0xad486500, 0x1ef98d21, 0x57475863, 0xe4f6b042,
    0x7d4e8578, 0x8741b81b, 0x59b6ce8a, 0x77f8cc36, 0x1605bdfa, 0xec0a8099, 0xc230c642, 0xdbf08a6f, 0x69a11c35,
    0x47ef1e89, 0xb8014dc8, 0x420e70ab, 0, 0x12345678};
uint32_t rand_anim(Rng& r) { return r.chance(90) ? kAnims[r.next() % (sizeof kAnims / 4)] : uint32_t(r.next()); }

enum Call : uint32_t {
  kBaseEnter = 1, kClipSetup, kBasis, kWorld, kBaseUpdate, kBaseExit, kPos, kActorWorld, kLow, kOption, kRequest,
  kReset, kVar, kWarp, kRate, kTime, kDur, kEvents, kPhase, kFlags, kFlags2, kMove, kClipRoot, kRay, kExists,
  kCamColl, kClipFor, kClipDone, kSample, kSweep, kSweepCount, kSweepHit, kIgnored, kIgnore, kUnignore, kLedgeEnt,
  kColId, kTravEnter, kTravExit, kEvent, kVariantClip, kVariant, kNext, kPending, kLedgePoint, kPeek
};

constexpr uint32_t kCamId = 0xcafe0001;

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t cache[0x260] = {}, graph[0x600] = {}, mover[0x700] = {}, cm[0x200] = {};
  alignas(16) uint8_t actorObj[0x100] = {}, xform[0x80] = {}, entL[0x100] = {}, entC[0x100] = {};
  alignas(16) uint8_t camComp[2][0x380] = {}, ledgeComp[0x10] = {}, localComp[0x10] = {}, optObj[0x10] = {};
  alignas(16) uint8_t lowObj[0x10] = {}, sm[0x60] = {}, smInner[0x10] = {}, trav[0x10] = {}, hunter[0x10] = {};
  alignas(16) uint8_t worldObj[0x10] = {}, collObj[0x10] = {}, rayRes[0x10] = {}, sweepRes[0x10] = {};
  alignas(16) uint8_t hits[5][0x10] = {}, varObj[0x30] = {}, pend[0xa0] = {}, nextObj[0x10] = {};
  uint32_t varTable[16] = {};
  const void* localVt[0x10] = {};
  const void* optVt[0x10] = {};
  AnimClip clips[2][3] = {};  // [port, original][current, requested, ClipFor]
  uint8_t* pe = nullptr;
  Mat4 basis{}, world{}, aworld[2]{}, sample[2]{}, identity{};
  Vec3 apos[2]{}, hitPos{}, lpt{}, rootT{};
  Quat rootQ{};
  float lt = 0, dur = 0, tip = 0, times[4] = {};
  double frameTime = 0;
  uint32_t nTimes = 0, hCur = 0, hReq = 0, hFor = 0, hNull = 0, reqMask = 0, ledgeEnt = 0, colId = 0;
  uint64_t ledgeHandle = 0;
  int32_t nHits = 0;
  int lowVal = 0, pendKind = 0;
  bool hasCur = false, forOk = false, xformOn = false, rayHit = false, camExists = false, camCompOn = false;
  bool ledgeExists = false, ledgeCompOn = false, hasObj = false, sweepOn = false, hitOn[5] = {}, ignored = false;
  bool lowOn = false, optOn = false, opt = false, travOn = false, next = false, hasLocal = false, smOn = false;
  bool vf60 = false;
  const void* compCls[3] = {};  // camera target, LedgePath, SprintMountLocal
  const void* pendCls[4] = {};  // ScaledAnimToLedgeLocal, SprintMount, 0xb2462b0, 0xb247bb0
  int posN[2] = {}, worldN[2] = {}, sampleN[2] = {}, reqN[2] = {}, peeks = 0;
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
int clip_index(int who, const void* p) {
  for (int i = 0; i < 3; ++i)
    if (p == &c.clips[who][i]) return i;
  need(p == nullptr);
  return -1;
}
uint32_t hit_id(int i) {
  uint16_t a;
  uint32_t b;
  std::memcpy(&a, c.hits[i] + 8, 2);
  std::memcpy(&b, c.hits[i] + 0xc, 4);
  return (uint32_t(a & 0x7ff) << 20) | (b & 0xfffff);
}
bool entity(uint32_t id) { return (id == c.ledgeEnt && c.ledgeExists) || (id == kCamId && c.camExists); }
const void* sample_actor() {
  if (!c.xformOn) return nullptr;
  return c.xform[0x5f] == 0 ? c.xform : nullptr;
}

// The original's side.
MSABI void s_base_enter(void* p, const void*) {
  need(p == c.pe);
  call(1, kBaseEnter);
}
MSABI void s_clip_setup(void*) { call(1, kClipSetup); }
MSABI Mat4* s_basis(void*, Mat4* out) {
  call(1, kBasis);
  *out = c.basis;
  return out;
}
MSABI Mat4* s_world(void*, Mat4* out) {
  call(1, kWorld);
  *out = c.world;
  return out;
}
MSABI void s_base_update(void*, float dt) { call(1, kBaseUpdate), val(1, dt); }
MSABI void s_base_exit(void*) { call(1, kBaseExit); }
MSABI const Vec3* s_pos(void*) {
  call(1, kPos);
  return &c.apos[c.posN[1]++ & 1];
}
MSABI Mat4* s_actor_world(void* actor, Mat4* out) {
  need(actor == c.actorObj);
  call(1, kActorWorld);
  *out = c.aworld[c.worldN[1]++ & 1];
  return out;
}
MSABI int s_low(void* o) {
  need(o == c.lowObj);
  call(1, kLow);
  return c.lowVal;
}
MSABI bool s_option(void* o, uint32_t bit) {
  need(o == c.optObj);
  call(1, kOption), val(1, bit);
  return c.opt;
}
MSABI uint32_t* s_handle(void* at, uint32_t* out, uint64_t z) {
  need(at == c.graph + 0x70 && z == 0);
  *out = c.hCur;
  return out;
}
MSABI void* s_lookup(void*, uint32_t h) {
  if (h == c.hCur) return c.hasCur ? &c.clips[1][0] : nullptr;
  if (h == c.hReq) return &c.clips[1][1];
  if (h == c.hFor) return &c.clips[1][2];
  need(h == c.hNull);
  return nullptr;
}
MSABI uint32_t* s_request(void* graph, uint32_t* out, uint32_t a, uint64_t b, float d, uint64_t e) {
  need(graph == c.graph && b == 0 && d == -1.0f && e == 0);
  call(1, kRequest), val(1, a);
  *out = (c.reqMask >> (c.reqN[1]++ & 31)) & 1 ? c.hReq : c.hNull;
  return out;
}
MSABI void s_reset(void* graph, uint64_t z) {
  need(graph == c.graph && z == 0);
  call(1, kReset);
}
MSABI void s_var(void* graph, uint32_t hash, float v) {
  need(graph == c.graph);
  call(1, kVar), val(1, hash), val(1, v);
}
MSABI void s_warp(void* at, void* actor, void* clip, uint64_t a, uint64_t b) {
  need(at == c.pe + 0x1fc && actor == c.actorObj && a == 0 && b == 0);
  call(1, kWarp), val(1, clip_index(1, clip));
}
MSABI void s_rate(void* graph, float rate, uint64_t z) {
  need(graph == c.graph && z == 0);
  call(1, kRate), val(1, rate);
}
MSABI float s_time(void* graph, uint64_t z) {
  need(graph == c.graph && z == 0);
  call(1, kTime);
  return c.lt;
}
MSABI float s_dur(void* graph, uint64_t z) {
  need(graph == c.graph && z == 0);
  call(1, kDur);
  return c.dur;
}
MSABI uint32_t s_events(void* actor, uint32_t hash, float* t, uint32_t max, uint32_t z) {
  need(actor == c.actorObj && z == 0);
  call(1, kEvents), val(1, hash), val(1, max);
  std::memcpy(t, c.times, sizeof c.times);
  return c.nTimes;
}
MSABI float s_phase(void* p, uint64_t z) {
  need(p == c.pe && (z & 0xffffffff) == 0);
  call(1, kPhase);
  return c.tip;
}
MSABI void s_flags(void*, int k) { call(1, kFlags), val(1, k); }
MSABI void s_flags2(void*, int a, int b, int d) {
  call(1, kFlags2), val(1, uint8_t(a)), val(1, uint8_t(b)), val(1, uint8_t(d));
}
MSABI void s_move(void* mover, const Vec3* step, const Vec3* dir, uint8_t a, uint8_t b) {
  need(mover == c.mover && b == 0);
  call(1, kMove), val(1, *step), val(1, *dir), val(1, a);
}
MSABI void s_clip_root(void* clip, uint8_t* out, float t0, float t1, uint64_t) {
  call(1, kClipRoot), val(1, clip_index(1, clip)), val(1, t0), val(1, t1);
  std::memcpy(out + 4, &c.rootQ, 16);
  std::memcpy(out + 0x14, &c.rootT, 12);
}
MSABI void s_nop() {}
MSABI void* s_coll_obj(void* actor) {
  need(actor == c.actorObj);
  return c.hasObj ? c.collObj : nullptr;
}
MSABI void* s_ray(void* world, void*, const Vec3* from, const Vec3* to, const char*) {
  need(world == c.worldObj);
  call(1, kRay), val(1, *from), val(1, *to);
  return c.rayHit ? c.rayRes : nullptr;
}
MSABI const Vec3* s_hit_pos(void* res, int i) {
  need(res == c.rayRes && i == 0);
  return &c.hitPos;
}
MSABI void* s_exists(const uint32_t* id) {
  call(1, kExists), val(1, *id);
  if (*id == c.ledgeEnt && c.ledgeExists) return c.entL;
  if (*id == kCamId && c.camExists) return c.entC;
  return nullptr;
}
MSABI void* s_comp(uint8_t* list, const void* cls) {
  auto owner = [&](uint8_t* e) {
    uint16_t n;
    std::memcpy(&n, e + 0x88, 2);
    return list == (n ? e + 0x80 : e + 0x58);
  };
  if (cls == c.compCls[0]) {
    need(owner(c.entC));
    return c.camCompOn ? c.camComp[1] : nullptr;
  }
  if (cls == c.compCls[1]) {
    need(owner(c.entL));
    return c.ledgeCompOn ? c.ledgeComp : nullptr;
  }
  need(cls == c.compCls[2] && owner(c.actorObj));
  return c.hasLocal ? c.localComp : nullptr;
}
MSABI uint32_t* s_col_id(void* comp, uint32_t* out) {
  need(comp == c.ledgeComp);
  call(1, kColId);
  *out = c.colId;
  return out;
}
MSABI uint32_t* s_ledge_ent(const uint64_t* h, uint32_t* out) {
  need(*h == c.ledgeHandle);
  call(1, kLedgeEnt);
  *out = c.ledgeEnt;
  return out;
}
MSABI void* s_sweep(void* world, void*, const Vec3* from, const Vec3* to, float radius, const char*) {
  need(world == c.worldObj);
  call(1, kSweep), val(1, *from), val(1, *to), val(1, radius);
  return c.sweepOn ? c.sweepRes : nullptr;
}
MSABI int32_t s_sweep_count(void* res) {
  need(res == c.sweepRes);
  call(1, kSweepCount);
  return c.nHits;
}
MSABI void* s_sweep_hit(void* res, uint32_t i) {
  need(res == c.sweepRes && i < 5);
  call(1, kSweepHit), val(1, i);
  return c.hitOn[i] ? c.hits[i] : nullptr;
}
MSABI bool s_ignored(void* obj, uint32_t id) {
  need(obj == c.collObj);
  call(1, kIgnored), val(1, id);
  return c.ignored;
}
MSABI void s_ignore(void* obj, uint32_t id) {
  need(obj == c.collObj);
  call(1, kIgnore), val(1, id);
}
MSABI void s_unignore(void* obj, uint32_t id) {
  need(obj == c.collObj);
  call(1, kUnignore), val(1, id);
}
MSABI void s_cam_coll(void* cm, uint8_t on) {
  need(cm == c.cm);
  call(1, kCamColl), val(1, on);
}
MSABI uint32_t* s_clip_for(void* graph, uint32_t* out, uint32_t a, uint64_t z) {
  need(graph == c.graph && z == 0);
  call(1, kClipFor), val(1, a);
  *out = c.forOk ? c.hFor : c.hNull;
  return out;
}
MSABI void s_clip_done(void* graph, uint32_t h) {
  need(graph == c.graph);
  call(1, kClipDone), val(1, h);
}
MSABI void* s_zero() { return nullptr; }
MSABI Mat4* s_sample(void* clip, Mat4* out, const void* actor, float t, uint32_t bone, void*) {
  need(actor == sample_actor());
  call(1, kSample), val(1, clip_index(1, clip)), val(1, t), val(1, bone);
  *out = c.sample[c.sampleN[1]++ & 1];
  return out;
}
MSABI void s_trav_enter(void* t) {
  need(t == (c.travOn ? c.trav : nullptr));
  call(1, kTravEnter);
}
MSABI void s_trav_exit(void* t) {
  need(t == c.trav);
  call(1, kTravExit);
}
MSABI uint32_t* s_self(void*, uint32_t* out) {
  *out = 0x1234;
  return out;
}
MSABI void s_event(void*, uint32_t hash, uint32_t id, const void* ptr, uint32_t a20, uint8_t, uint64_t, uint32_t,
                   uint8_t a40) {
  call(1, kEvent), val(1, hash), val(1, id), val(1, uint8_t(ptr != nullptr)), val(1, a20), val(1, a40);
}
MSABI void s_variant_clip(void* clip, uint32_t hash, uint8_t on) {
  call(1, kVariantClip), val(1, clip_index(1, clip)), val(1, hash), val(1, on);
}
MSABI void s_variant(void* graph, uint32_t hash, uint32_t v) {
  need(graph == c.graph);
  call(1, kVariant), val(1, hash), val(1, v);
}
MSABI void* s_next(void* h, uint8_t a, uint8_t b) {
  need(h == c.hunter && a == 1 && b == 1);
  call(1, kNext);
  return c.next ? c.nextObj : nullptr;
}
MSABI bool s_local_vf60(void* comp) {
  need(comp == c.localComp);
  return c.vf60;
}
MSABI void s_peek(void* at, uint8_t on) {
  need(at == c.smInner);
  call(1, kPeek), val(1, on);
}
MSABI void s_pending(void* at, const void** cls, const uint8_t** data) {
  need(at == c.smInner);
  call(1, kPending);
  c.peeks++;
  *cls = c.pendCls[c.pendKind];
  *data = c.pend;
}
MSABI void s_ledge_point(uint8_t* l, uint64_t handle, float t, uint8_t f, const Vec3* off) {
  call(1, kLedgePoint), val(1, handle), val(1, t), val(1, f), val(1, *off);
  std::memcpy(l + 4, &c.lpt, 12);
}

struct Port final : SprintMountWorld {
  void BaseOnEnter(const ScaledLedgeData&) override { call(0, kBaseEnter); }
  void ClipSetup() override { call(0, kClipSetup); }
  Mat4 TargetBasis() override {
    call(0, kBasis);
    return c.basis;
  }
  Mat4 TargetWorld() override {
    call(0, kWorld);
    return c.world;
  }
  void BaseUpdate(float dt) override { call(0, kBaseUpdate), val(0, dt); }
  void BaseOnExit() override { call(0, kBaseExit); }
  Mat4 ActorMatrix() override {
    if (!c.xformOn) return c.identity;
    Mat4 m;
    std::memcpy(&m, c.xform, sizeof m);
    return m;
  }
  Mat4 ActorWorld() override {
    call(0, kActorWorld);
    return c.aworld[c.worldN[0]++ & 1];
  }
  Vec3 ActorPosition() override {
    call(0, kPos);
    return c.apos[c.posN[0]++ & 1];
  }
  float MoverF6dc() override {
    float v;
    std::memcpy(&v, c.mover + 0x6dc, 4);
    return v;
  }
  bool Low() override {
    if (!c.lowOn) return false;
    call(0, kLow);
    return c.lowVal == 0 || c.lowVal == 1;
  }
  bool CameraOption(uint32_t bit) override {
    if (!c.optOn) return false;
    call(0, kOption), val(0, bit);
    return c.opt;
  }
  double FrameTime() override { return c.frameTime; }
  AnimClip* CurrentClip() override { return c.hasCur ? &c.clips[0][0] : nullptr; }
  AnimClip* Request(uint32_t a) override {
    call(0, kRequest), val(0, a);
    return (c.reqMask >> (c.reqN[0]++ & 31)) & 1 ? &c.clips[0][1] : nullptr;
  }
  void GraphReset() override { call(0, kReset); }
  void GraphVar(uint32_t hash, float v) override { call(0, kVar), val(0, hash), val(0, v); }
  void Warp(const AnimClip* clip) override { call(0, kWarp), val(0, clip_index(0, clip)); }
  void Rate(float rate) override { call(0, kRate), val(0, rate); }
  float LayerTime() override {
    call(0, kTime);
    return c.lt;
  }
  float LayerDuration() override {
    call(0, kDur);
    return c.dur;
  }
  uint32_t EventTimes(uint32_t hash, float* t, uint32_t max) override {
    call(0, kEvents), val(0, hash), val(0, max);
    std::memcpy(t, c.times, sizeof c.times);
    return c.nTimes;
  }
  float TimeInPhase() override {
    call(0, kPhase);
    return c.tip;
  }
  void ProcFlags(int f) override { call(0, kFlags), val(0, f); }
  void ProcFlags2(bool a, bool b, bool d) override {
    call(0, kFlags2), val(0, uint8_t(a)), val(0, uint8_t(b)), val(0, uint8_t(d));
  }
  void Move(const Vec3& step, const Vec3& dir, bool a) override {
    call(0, kMove), val(0, step), val(0, dir), val(0, uint8_t(a));
  }
  launch::RootDelta GraphRoot() override {
    launch::RootDelta d;
    std::memcpy(&d.q, c.graph + 0x53c, 16);
    std::memcpy(&d.t, c.graph + 0x54c, 12);
    return d;
  }
  launch::RootDelta ClipRoot(const AnimClip* clip, float t0, float t1) override {
    call(0, kClipRoot), val(0, clip_index(0, clip)), val(0, t0), val(0, t1);
    return {c.rootQ, c.rootT};
  }
  bool GroundRay(const Vec3& from, const Vec3& to, Vec3* hit) override {
    call(0, kRay), val(0, from), val(0, to);
    if (!c.rayHit) return false;
    *hit = c.hitPos;
    return true;
  }
  bool CameraTarget() override {
    call(0, kExists), val(0, kCamId);
    return c.camExists && c.camCompOn;
  }
  void CameraTargetBlend(float v) override { std::memcpy(c.camComp[0] + 0x364, &v, 4); }
  Vec3 CameraTargetOffset() override {
    Vec3 v;
    std::memcpy(&v, c.camComp[0] + 0x300, 12);
    return v;
  }
  void CameraCollision(bool on) override { call(0, kCamColl), val(0, uint8_t(on)); }
  const AnimClip* ClipFor(uint32_t a, uint32_t* h) override {
    call(0, kClipFor), val(0, a);
    *h = c.forOk ? c.hFor : c.hNull;
    return c.forOk ? &c.clips[0][2] : nullptr;
  }
  void ClipDone(uint32_t h) override { call(0, kClipDone), val(0, h); }
  Mat4 SampleBone(const AnimClip* clip, float t, uint32_t bone) override {
    call(0, kSample), val(0, clip_index(0, clip)), val(0, t), val(0, bone);
    return c.sample[c.sampleN[0]++ & 1];
  }
  bool CameraSweep(const Vec3& from, const Vec3& to, float radius) override {
    call(0, kSweep), val(0, from), val(0, to), val(0, radius);
    return c.sweepOn;
  }
  int32_t SweepCount() override {
    call(0, kSweepCount);
    return c.nHits;
  }
  bool SweepHit(uint32_t i, uint32_t* id) override {
    call(0, kSweepHit), val(0, i);
    if (!c.hitOn[i]) return false;
    *id = hit_id(int(i));
    return true;
  }
  bool CollisionObject() override { return c.hasObj; }
  bool Ignored(uint32_t id) override {
    call(0, kIgnored), val(0, id);
    return c.ignored;
  }
  void Ignore(uint32_t id) override { call(0, kIgnore), val(0, id); }
  void Unignore(uint32_t id) override { call(0, kUnignore), val(0, id); }
  uint32_t LedgeEntity() override {
    call(0, kLedgeEnt);
    return c.ledgeEnt;
  }
  bool EntityExists(uint32_t id) override {
    call(0, kExists), val(0, id);
    return entity(id);
  }
  bool LedgeCollisionId(uint32_t, uint32_t* id) override {
    if (!c.ledgeCompOn) return false;
    call(0, kColId);
    *id = c.colId;
    return true;
  }
  void TraversalEnter() override { call(0, kTravEnter); }
  void TraversalExit() override {
    if (c.travOn) call(0, kTravExit);
  }
  uint32_t SelfId() override { return 0x1234; }
  void Event(uint32_t hash, uint32_t id, bool targeted, bool first) override {
    call(0, kEvent), val(0, hash), val(0, id), val(0, uint8_t(targeted)), val(0, uint32_t(targeted)),
        val(0, uint8_t(first));
  }
  void VaultVariant(int32_t i) override {
    if (c.hasCur) call(0, kVariantClip), val(0, 0), val(0, 0x6db5aa73u), val(0, uint8_t(1));
    call(0, kVariant), val(0, 0x6db5aa73u), val(0, c.varTable[i]);
  }
  bool NextTarget() override {
    call(0, kNext);
    return c.next;
  }
  SprintMountPending Pending() override {
    SprintMountPending p{};
    if (!c.hasLocal || !c.smOn) return p;
    call(0, kPeek), val(0, uint8_t(1));
    p.peeked = true;
    if (!c.vf60) return p;
    call(0, kPending);
    const SprintMountPending::Kind kinds[4] = {SprintMountPending::kNone, SprintMountPending::kSprintMount,
                                               SprintMountPending::kB2462b0, SprintMountPending::kB247bb0};
    p.kind = kinds[c.pendKind];
    p.mount = reinterpret_cast<const SprintMountData*>(c.pend);
    std::memcpy(&p.anim2c, c.pend + 0x2c, 4);
    p.b3d = c.pend[0x3d];
    std::memcpy(&p.anim38, c.pend + 0x38, 4);
    return p;
  }
  void EndPeek() override { call(0, kPeek), val(0, uint8_t(0)); }
  Vec3 LedgePoint(const ScaledLedgeData& d) override {
    uint64_t h;
    std::memcpy(&h, d.handle, 8);
    call(0, kLedgePoint), val(0, h), val(0, d.t), val(0, uint8_t(d.flag != 0)), val(0, d.offset);
    return c.lpt;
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
  if (r.chance(2)) m.r[3].x = at.x, m.r[3].z = at.z;
  return m;
}
void rand_clip(Rng& r, AnimClip& a) {
  for (size_t b = 0; b < sizeof a; ++b) reinterpret_cast<uint8_t*>(&a)[b] = uint8_t(r.next());
  a.hash = rand_anim(r);
  a.f3d0 = r.chance(20) ? -1.0f : pick(r, 0, 2);
  a.from = pick(r, -1, 1), a.to = r.chance(10) ? a.from : pick(r, -1, 1), a.blend = pick(r, 0, 1);
  a.phase = pick(r, 0, 1), a.duration = pick(r, 0, 3), a.rate = r.chance(50) ? 1.0f : pick(r, -30, 30);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_sprint_mount_oracle"};
  Rng r(1);

  const struct {
    uint64_t rva;
    const void* fn;
  } stubs[] = {
      {0x121bc90, (const void*)&s_base_enter}, {0x121c520, (const void*)&s_clip_setup},
      {0x121cd20, (const void*)&s_basis},      {0x121cc80, (const void*)&s_world},
      {0x121d320, (const void*)&s_base_update}, {0x121c130, (const void*)&s_base_exit},
      {0x29ba760, (const void*)&s_pos},        {0x3967b0, (const void*)&s_actor_world},
      {0x1069280, (const void*)&s_low},        {0x28d2480, (const void*)&s_handle},
      {0x28b6720, (const void*)&s_lookup},     {0x28c7080, (const void*)&s_request},
      {0x28cb150, (const void*)&s_reset},      {0x28cebc0, (const void*)&s_var},
      {0x32d1340, (const void*)&s_warp},       {0x28ce590, (const void*)&s_rate},
      {0x28cc750, (const void*)&s_time},       {0x28cc330, (const void*)&s_dur},
      {0x3256a00, (const void*)&s_events},     {0x3673d20, (const void*)&s_phase},
      {0x119e120, (const void*)&s_flags},      {0x119e8f0, (const void*)&s_flags2},
      {0x35145b0, (const void*)&s_move},       {0x28d79e0, (const void*)&s_clip_root},
      {0x2bcdee0, (const void*)&s_nop},        {0x2bd6cd0, (const void*)&s_nop},
      {0x2bd6bc0, (const void*)&s_nop},        {0x2bd6b90, (const void*)&s_nop},
      {0x2be4170, (const void*)&s_coll_obj},   {0x2c00720, (const void*)&s_ray},
      {0x2bf1a40, (const void*)&s_hit_pos},    {0x28a8970, (const void*)&s_exists},
      {0x29bd860, (const void*)&s_comp},       {0x29bea20, (const void*)&s_comp},
      {0xf9bf10, (const void*)&s_col_id},      {0x34d2e50, (const void*)&s_ledge_ent},
      {0x2c00950, (const void*)&s_sweep},      {0x2bf18b0, (const void*)&s_sweep_count},
      {0x2bf1720, (const void*)&s_sweep_hit},  {0x2bd7240, (const void*)&s_ignored},
      {0x2bd6dd0, (const void*)&s_ignore},     {0x2bd7490, (const void*)&s_unignore},
      {0x105f890, (const void*)&s_cam_coll},   {0x28ce180, (const void*)&s_clip_for},
      {0x28cc150, (const void*)&s_clip_done},  {0x2af4760, (const void*)&s_zero},
      {0x28da300, (const void*)&s_sample},     {0xfbadc0, (const void*)&s_trav_enter},
      {0xfbad50, (const void*)&s_trav_exit},   {0x29ba730, (const void*)&s_self},
      {0x2a3eea0, (const void*)&s_event},      {0x28daca0, (const void*)&s_variant_clip},
      {0x28ce990, (const void*)&s_variant},    {0x10a0920, (const void*)&s_next},
      {0x3678470, (const void*)&s_peek},        {0x3677680, (const void*)&s_pending},
      {0xfa5480, (const void*)&s_nop},         {0xfaa0a0, (const void*)&s_ledge_point},
  };
  for (const auto& s : stubs) o.exe.patch_jump(s.rva, s.fn);
  c.identity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  o.exe.ref<Mat4>(0xa019980) = c.identity;
  o.exe.ref<void*>(0x9f57530) = c.worldObj;
  o.exe.ref<void*>(0xa885c28) = c.varObj;
  void* vt = c.varTable;
  std::memcpy(c.varObj + 0x20, &vt, 8);
  c.compCls[0] = &o.exe.ref<uint8_t>(0xae73660);
  c.compCls[1] = &o.exe.ref<uint8_t>(0xb1f8b70);
  c.compCls[2] = &o.exe.ref<uint8_t>(0xb24a2e0);
  c.pendCls[0] = &o.exe.ref<uint8_t>(0xb2390e0);
  c.pendCls[1] = &o.exe.ref<uint8_t>(0xb24a1f0);
  c.pendCls[2] = &o.exe.ref<uint8_t>(0xb2462b0);
  c.pendCls[3] = &o.exe.ref<uint8_t>(0xb247bb0);
  c.localVt[0x60 / 8] = (const void*)&s_local_vf60;
  c.optVt[0x60 / 8] = (const void*)&s_option;
  const void* p0 = c.localVt;
  std::memcpy(c.localComp, &p0, 8);
  p0 = c.optVt;
  std::memcpy(c.optObj, &p0, 8);
  auto put = [](uint8_t* at, const void* p) { std::memcpy(at, &p, 8); };
  put(c.cache + 0x50, c.graph);
  put(c.cache + 0xf8, c.mover);
  put(c.cache + 0x108, c.cm);
  put(c.cache + 0x240, c.hunter);
  put(c.sm + 0x50, c.smInner);
  const uint8_t* const vtables[2] = {&o.exe.ref<uint8_t>(0x5459d58), &o.exe.ref<uint8_t>(0x545a100)};

  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x1318650);
  auto o_enter_vault = o.fn<MSABI void (*)(void*, const void*)>(0x131da30);
  auto o_update = o.fn<MSABI void (*)(void*, float)>(0x131a550);
  auto o_exit = o.fn<MSABI void (*)(void*)>(0x1319690);
  auto o_choose = o.fn<MSABI void (*)(void*, const SprintMountPick*, SprintMountClips*)>(0x13198c0);
  auto o_choose_vault = o.fn<MSABI void (*)(void*, const SprintMountPick*, SprintMountClips*)>(0x131daf0);
  auto o_turn = o.fn<MSABI void (*)(void*, uint32_t, uint8_t, uint8_t*, uint32_t*, float*)>(0x131a320);

  static SprintMountProc s0, pe, pp;
  static LedgeRef ledge;
  static AnimClip clip0[3];
  static uint8_t cam0[0x380];
  SprintMountData d;
  const char* names[5] = {"OnEnter", "update", "OnExit", "chooser", "turn"};
  int n_mode[5] = {}, n_vault = 0, n_mantle = 0, n_exit = 0, n_lead_end = 0, n_turn_end = 0;
  int n_sweep = 0, n_turn = 0;
  for (int i = 0; i < n; ++i) {
    const int mode = int(r.next() % 5);
    const bool vault = r.chance(30);
    n_mode[mode]++, n_vault += vault;

    // World.
    std::memset(&ledge, 0, sizeof ledge);
    ledge.point = {r.uni(-100, 100), r.uni(-10, 60), r.uni(-100, 100)};
    ledge.normal = rand_dir(r);
    c.ledgeHandle = r.next();
    std::memcpy(ledge.handle, &c.ledgeHandle, 8);
    c.basis = rand_pose(r, ledge.point, 0.2f);
    c.world = rand_pose(r, ledge.point, 1);
    const float dist = r.chance(10) ? r.uni(0, 0.06f) : r.uni(0, 6);
    const float da = r.uni(-3.2f, 3.2f);
    const Mat4 am = rand_pose(r, {c.basis.r[3].x + dist * std::cos(da), c.basis.r[3].y - near(r, 1.0f, -2, 3),
                                  c.basis.r[3].z + dist * std::sin(da)},
                              0);
    c.xformOn = r.chance(95);
    for (size_t b = 0; b < sizeof c.xform; ++b) c.xform[b] = uint8_t(r.next());
    std::memcpy(c.xform, &am, sizeof am);
    if (r.chance(70)) c.xform[0x5f] = 0;
    put(c.actorObj, c.xformOn ? c.xform : nullptr);
    for (uint8_t* e : {c.actorObj, c.entL, c.entC}) {
      const uint16_t w88 = r.chance(50) ? 0 : uint16_t(1 + r.next() % 4);
      std::memcpy(e + 0x88, &w88, 2);
    }
    const Vec3 ap{am.r[3].x, am.r[3].y, am.r[3].z};
    c.apos[0] = r.chance(90) ? ap : rand_vec(r, -100, 100);
    c.apos[1] = r.chance(90) ? c.apos[0] : rand_vec(r, -100, 100);
    c.aworld[0] = rand_pose(r, ap, 0), c.aworld[1] = r.chance(90) ? c.aworld[0] : rand_pose(r, ap, 0);
    c.sample[0] = rand_pose(r, {0, 0, 0}, 2), c.sample[1] = rand_pose(r, {0, 0, 0}, 2);
    c.hitPos = {ap.x, ap.y - near(r, 1.0f, 0, 6), ap.z};
    c.lpt = r.chance(80) ? Vec3{ledge.point.x + r.uni(-4, 4), ledge.point.y + near(r, 0.0f, -3, 3),
                                ledge.point.z + r.uni(-4, 4)}
                         : rand_vec(r, -100, 100);
    c.rootQ = r.chance(5) ? Quat{ext(r), 0, 0, 1} : Quat{0, std::sin(r.uni(-1, 1)), 0, 0};
    c.rootQ.w = std::sqrt(1 - c.rootQ.y * c.rootQ.y);
    c.rootT = rand_vec(r, -2, 2);
    for (size_t b = 0x538; b < 0x5b0; ++b) c.graph[b] = uint8_t(r.next());
    Quat gq{0, std::sin(r.uni(-1, 1)), 0, 0};
    gq.w = std::sqrt(1 - gq.y * gq.y);
    const Vec3 gt = rand_vec(r, -0.2f, 0.2f);
    std::memcpy(c.graph + 0x53c, &gq, 16);
    std::memcpy(c.graph + 0x54c, &gt, 12);
    const float m6dc = r.chance(30) ? 0.0f : pick(r, -1, 5);
    std::memcpy(c.mover + 0x6dc, &m6dc, 4);
    c.lt = pick(r, 0, 2), c.dur = r.chance(20) ? c.lt : pick(r, 0, 2), c.tip = pick(r, 0, 2);
    c.nTimes = uint32_t(r.next() % 5);
    for (float& t : c.times) t = r.chance(20) ? c.lt + 0.07f : pick(r, 0, 2);
    c.frameTime = r.chance(10) ? 0.005 : r.chance(5) ? double(ext(r)) : double(r.uni(0, 0.05f));
    c.hCur = uint32_t(r.next()) | 1, c.hReq = c.hCur + 2, c.hFor = c.hCur + 4, c.hNull = c.hCur + 6;
    c.reqMask = r.chance(90) ? ~0u : uint32_t(r.next());
    c.hasCur = mode == 0 || r.chance(90);
    c.forOk = r.chance(85);
    c.rayHit = r.chance(70);
    c.camExists = r.chance(85), c.camCompOn = r.chance(85);
    std::memcpy(c.cm + 0x1a8, &kCamId, 4);
    do c.ledgeEnt = r.chance(10) ? 0 : uint32_t(r.next());
    while (c.ledgeEnt == kCamId);
    c.ledgeExists = r.chance(80), c.ledgeCompOn = r.chance(80), c.colId = uint32_t(r.next());
    c.hasObj = r.chance(85), c.sweepOn = r.chance(80), c.ignored = r.chance(30);
    c.nHits = r.chance(10) ? int32_t(r.next() % 3) - 2 : int32_t(r.next() % 8);
    for (int h = 0; h < 5; ++h) {
      c.hitOn[h] = r.chance(90);
      for (uint8_t& b : c.hits[h]) b = uint8_t(r.next());
    }
    c.lowOn = r.chance(80), c.lowVal = int(r.next() % 4);
    c.optOn = r.chance(70), c.opt = r.chance(30);
    c.travOn = r.chance(85);
    c.next = r.chance(50);
    c.hasLocal = r.chance(85), c.smOn = r.chance(90), c.vf60 = r.chance(80);
    c.pendKind = int(r.next() % 4);
    for (uint8_t& b : c.pend) b = uint8_t(r.next());
    c.pend[0x85] = r.chance(70) ? 0 : 1;
    c.pend[0x3b] = flag(r), c.pend[0x3d] = flag(r);
    const uint32_t a2c = rand_anim(r), a38 = rand_anim(r);
    std::memcpy(c.pend + 0x2c, &a2c, 4);
    std::memcpy(c.pend + 0x38, &a38, 4);
    for (uint32_t& v : c.varTable) v = uint32_t(r.next());
    put(c.cache + 0x78, c.lowOn ? c.lowObj : nullptr);
    put(c.cache + 0xa8, c.optOn ? c.optObj : nullptr);
    put(c.cache + 0xb8, c.smOn ? c.sm : nullptr);
    put(c.cache + 0x1f0, c.travOn ? c.trav : nullptr);
    o.exe.ref<double>(0xc10e6e8) = c.frameTime;
    for (int ci = 0; ci < 3; ++ci) rand_clip(r, clip0[ci]);
    for (uint8_t& b : cam0) b = uint8_t(r.next());
    const Vec3 co = rand_vec(r, -1, 1);
    std::memcpy(cam0 + 0x300, &co, 12);

    // Processor and request.
    for (size_t b = 0x100; b < sizeof s0; ++b) reinterpret_cast<uint8_t*>(&s0)[b] = uint8_t(r.next());
    std::memset(s0.s.base, 0, sizeof s0.s.base);
    std::memcpy(s0.s.base, &vtables[vault], 8);
    put(s0.s.base + 0x10, c.actorObj);
    put(s0.s.base + 0xf0, c.cache);
    s0.s.ledge = &ledge;
    s0.s.anim = rand_anim(r);
    s0.s.rate = r.chance(50) ? 1.0f : pick(r, -30, 30);
    s0.leadEnd = pick(r, 0, 2), s0.maxAngle = pick(r, 0, 90);
    s0.leadAnim = rand_anim(r), s0.turnAnim = rand_anim(r), s0.exitAnim = r.chance(30) ? 0 : rand_anim(r);
    s0.turn = pick(r, -1, 1);
    s0.lead = flag(r), s0.turning = flag(r), s0.exitAlign = flag(r), s0.setRate = flag(r);
    s0.chainExit = flag(r), s0.chainSide = flag(r);
    for (uint32_t& id : s0.ignore) id = r.chance(50) ? 0 : uint32_t(r.next());
    s0.vaultA = rand_anim(r), s0.vaultB = rand_anim(r);
    if (r.chance(40)) clip0[0].hash = r.chance(50) ? s0.s.anim : s0.exitAnim;
    if (mode == 1 && r.chance(30)) c.dur = std::nextafter(c.lt + s0.s.rate * 0.01f, r.chance(50) ? 0.0f : 9.0f);
    for (size_t b = 0; b < sizeof d; ++b) reinterpret_cast<uint8_t*>(&d)[b] = uint8_t(r.next());
    std::memcpy(d.d.handle, &c.ledgeHandle, 8);
    d.next = r.chance(30) ? Vec3{0, 0, 0}
             : r.chance(5) ? Vec3{NAN, 0, 0}
                           : Vec3{c.basis.r[3].x + pick(r, -8, 8), c.basis.r[3].y + pick(r, -3, 3),
                                  c.basis.r[3].z + pick(r, -8, 8)};
    d.leadAnim = rand_anim(r), d.exitAnim = rand_anim(r), d.turnAnim = rand_anim(r);
    d.animSet = r.chance(25) ? flag(r) : 0;
    d.timed = flag(r), d.f87 = flag(r), d.f88 = flag(r), d.f89 = r.chance(80) ? 0 : flag(r);
    d.variant = r.chance(50) ? -1 : int32_t(r.next() % 16);
    const float dt = r.chance(5) ? ext(r) : r.uni(0.001f, 0.05f);

    SprintMountPick in;
    {
      const float hs[] = {0.7f, 1.3f, 1.2f, -1.0f, 0.0f};
      const float ds[] = {2.5f, 1.2f, 3.0f, 2.0f};
      const float ps[] = {0.5f, -0.5f};
      const float nds[] = {4.3f, 0.0f, -1.0f};
      for (size_t b = 0; b < sizeof in; ++b) reinterpret_cast<uint8_t*>(&in)[b] = uint8_t(r.next());
      in.prev = rand_anim(r);
      in.dist = near_any(r, ds, 0, 5), in.height = near_any(r, hs, -3, 3), in.phase = near_any(r, ps, -1, 1);
      in.ground = r.chance(30) ? 10.0f : near(r, 5.0f - in.height, 0, 6);
      in.align = near(r, r.chance(50) ? 0.7f : -0.7f, -1, 1);
      in.nextDist = near_any(r, nds, 0, 8), in.nextHeight = pick(r, -3, 3);
      in.forward = flag(r), in.f21 = flag(r), in.f22 = flag(r), in.f23 = r.chance(80) ? 0 : flag(r);
      if (r.chance(40)) {
        // Inside the mantle window: a running entry 0.7..1.3 high and under 2.5 away.
        in.prev = r.chance(50) ? (r.chance(50) ? 0xdfaef7c8 : 0xafd5ec47) : uint32_t(r.next());
        in.height = near(r, r.chance(50) ? 0.7f : 1.3f, 0.7f, 1.3f), in.dist = near(r, 2.5f, 0, 2.5f);
        in.ground = near(r, 5.0f - in.height, 0, 4);
        in.nextDist = r.chance(30) ? -1.0f : near(r, 4.3f, 4.3f, 8);
        in.nextHeight = pick(r, -2, 2), in.align = near(r, 0.7f, -0.7f, 0.7f);
        in.f21 = r.chance(70) ? 0 : flag(r), in.f22 = r.chance(70) ? 0 : flag(r), in.f23 = 0;
        if (in.prev != 0xdfaef7c8 && in.prev != 0xafd5ec47) {
          const float m = r.chance(80) ? 1.0f : 0.0f;
          std::memcpy(c.mover + 0x6dc, &m, 4);
        }
      }
    }
    if (mode == 1 && r.chance(40)) {
      // The mount clip ends this frame with a chainable exit clip.
      const uint32_t ex[] = {0xbdf0055f, 0xeea4bed6, 0x47ff383c, 0x14ab83b5};
      s0.exitAnim = ex[r.next() % 4];
      clip0[0].hash = s0.s.anim;
      c.hasCur = true;
      c.lt = r.uni(0, 1), c.dur = c.lt + r.uni(0, 0.01f);
      if (c.pendKind == 1) {
        const float h = c.lpt.y - c.apos[0].y;
        c.lpt.y = c.apos[0].y + (r.chance(50) ? -1.5f : h);
      }
    }
    SprintMountClips out0;
    for (size_t b = 0; b < sizeof out0; ++b) reinterpret_cast<uint8_t*>(&out0)[b] = uint8_t(r.next());
    const uint32_t tAnim = rand_anim(r);
    const uint8_t tFlag = flag(r), tSide = flag(r);
    const float turnAngle = r.uni(-3.2f, 3.2f);
    if (mode == 4 && r.chance(50)) {
      // Boundary: the angle at 60 degrees.
      const float a = (r.chance(50) ? 1.0f : -1.0f) * __builtin_bit_cast(float, 0x3f860a92u) + 1.5707964f;
      c.basis.r[3] = {ap.x + std::cos(a), c.basis.r[3].y, ap.z + std::sin(a), 1};
      Mat4 m = am;
      m.r[2] = {0, 0, 1, 0};
      std::memcpy(c.xform, &m, sizeof m);
    } else if (mode == 4) {
      c.basis.r[3] = {ap.x + std::cos(turnAngle), c.basis.r[3].y, ap.z + std::sin(turnAngle), 1};
    }

    // Run both.
    SprintMountClips oe = out0, op = out0;
    uint8_t sideE = tSide, sideP = tSide;
    uint32_t taE = 0x5a5a5a5a, taP = 0x5a5a5a5a;
    float tE = 7.0f, tP = 7.0f;
    pe = s0, pp = s0;
    c.pe = reinterpret_cast<uint8_t*>(&pe);
    for (int who = 0; who < 2; ++who) {
      c.log[who].clear();
      c.posN[who] = c.worldN[who] = c.sampleN[who] = c.reqN[who] = 0;
      for (int ci = 0; ci < 3; ++ci) c.clips[who][ci] = clip0[ci];
      std::memcpy(c.camComp[who], cam0, sizeof cam0);
    }
    Port port;
    if (mode == 0) {
      (vault ? o_enter_vault : o_enter)(&pe, &d);
      SprintMountOnEnter(pp, vault, d, port);
    } else if (mode == 1) {
      o_update(&pe, dt);
      SprintMountUpdate(pp, vault, dt, port);
    } else if (mode == 2) {
      o_exit(&pe);
      SprintMountOnExit(pp, port);
    } else if (mode == 3) {
      (vault ? o_choose_vault : o_choose)(&pe, &in, &oe);
      SprintMountChoose(pp, vault, in, &op, port);
    } else {
      o_turn(&pe, tAnim, tFlag, &sideE, &taE, &tE);
      SprintMountTurn(pp, tAnim, tFlag != 0, &sideP, &taP, &tP, port);
      n_turn += taE != 0;
    }
    if (mode == 0) n_sweep += c.camExists && c.camCompOn && c.forOk && c.sweepOn && c.hasObj;
    if (mode == 3 && !vault) n_mantle += oe.anim == 0x3b360b5b || oe.anim == 0x157809e7;
    if (mode == 1) {
      n_exit += pe.exitAlign == 1 && pe.setRate == 1 && pe.s.rate == 1.0f;
      n_lead_end += s0.lead && !pe.lead;
      n_turn_end += !s0.lead && s0.turning && !pe.turning;
    }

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
    cmp(&pp, &pe, sizeof pe, "processor");
    cmp(c.clips[0], c.clips[1], sizeof c.clips[0], "clips");
    cmp(c.camComp[0], c.camComp[1], sizeof c.camComp[0], "camera target");
    cmp(c.log[0].data(), c.log[1].data(), std::min(c.log[0].size(), c.log[1].size()), "call log");
    k.eq_u32(uint32_t(c.log[0].size()), uint32_t(c.log[1].size()), "call log size", i);
    if (mode == 3) cmp(&op, &oe, 0x1b, "out");
    if (mode == 4) {
      cmp(&sideP, &sideE, 1, "side");
      cmp(&taP, &taE, 4, "turn clip");
      cmp(&tP, &tE, 4, "turn");
    }
  }
  std::fprintf(stderr,
               "%d cases: %d OnEnter, %d update, %d OnExit, %d chooser, %d turn helper; %d as ToVault; %d mantle "
               "picks, %d camera sweeps, %d turn clips, %d exit clips started, %d pending-transition peeks, %d lead-in "
               "ends, %d turn ends\n",
               n, n_mode[0], n_mode[1], n_mode[2], n_mode[3], n_mode[4], n_vault, n_mantle, n_sweep, n_turn, n_exit,
               c.peeks, n_lead_end, n_turn_end);
  return k.report();
}
