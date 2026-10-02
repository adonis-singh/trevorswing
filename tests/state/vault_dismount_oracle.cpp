// Oracle test of HeroStateVaultDismount (port/state/vault_dismount.cpp): the processor's OnEnter 0x133cf90, OnExit
// 0x133d230 and batch 0x133d320 (UpdateCollision 0x133d710), and the driver's OnEnter 0x133de80 (0x133e4f0),
// CheckTransitions 0x133e050, OnExit 0x133dfe0, batch 0x133e410 and camera batch 0x133e710, run from
// Spider-Man2.exe with Mat4_Mul and the strafe data constructor 0x1134ec0 real; every other callee is a logging
// stub on fake objects. The port runs on a copy of the same state with worlds that log the same way. Compares the
// state bytes, the camera manager bytes, the call logs and the results on random states.
// Needs the game files. Usage: state_vault_dismount_oracle <recordings> <test set> [cases]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_vault_dismount.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float pick(Rng& r, float lo, float hi) { return r.chance(3) ? ext(r) : r.uni(lo, hi); }
float near(Rng& r, float at, float lo, float hi) {
  if (r.chance(10)) return at;
  if (r.chance(5)) return std::nextafter(at, r.chance(50) ? INFINITY : -INFINITY);
  return pick(r, lo, hi);
}
uint8_t flag(Rng& r) { return r.chance(50) ? 0 : r.chance(80) ? 1 : uint8_t(r.next()); }
uint32_t rand_anim(Rng& r) { return r.chance(20) ? 0 : uint32_t(r.next()); }

enum Call : uint32_t {
  kBaseEnter = 1, kBaseExit, kActorPos, kProcFlags, kRequest, kClipFor, kClipDone, kRange, kMoverFlags, kFallMode,
  kTravEnter, kTravExit, kHandle, kMessage, kReady, kResult, kRootDelta, kVar, kSweep, kMove, kDBaseEnter,
  kDBaseExit, kCamTarget0, kCamDir, kCamTarget, kRegister, kClipEvent, kTime, kStick, kLook, kLandIdle, kLand,
  kTm70, kTm6f0, kTm68, kTmB0, kInState, kTm113a470, kSample, kCamRelease, kResolve, kFacingUpdate, kFacingCreate,
  kNumCalls
};
enum Tm { t70, t6f0, t68, tB0, tLandIdle, tLand, tN };
constexpr uint32_t kRangeHash[3] = {0x3bff28c9, 0xaf644be4, 0x372bbe14};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t cache[0x300] = {}, graph[0x600] = {}, mover[0x720] = {}, cm[0x230] = {}, tm[0x10] = {};
  alignas(16) uint8_t actorObj[0x10] = {}, xform[0x80] = {}, tracker[0x10] = {}, trav[0x10] = {}, look[0x10] = {};
  alignas(16) uint8_t strafe[0x70] = {}, worldObj[0x10] = {}, mod[0x10] = {}, cfg[0x10] = {}, camInfo[0x40] = {};
  const void* tmVt[0x100] = {};
  const void* camVt[0x30] = {};
  const void* modVt[0x20] = {};
  const void* evVt[0x20] = {};
  AnimClip clips[4] = {};  // current, ClipFor results
  uint8_t* pe = nullptr;   // the processor or driver the original runs on
  VaultDismountProc proc{};
  Mat4 sample{}, identity{};
  Vec3 actorPos{}, rest{}, hits[16]{};
  float range[3] = {}, lt = 0, tis = 0;
  uint32_t hCur = 0, hFor = 0, hNull = 0, forMask = 0, sweepBase = 0, resMask = 0, readyMask = 0;
  uint32_t newFacing = 0, camHandle = 0, msgHandle = 0, lookHash = 0;
  uint32_t tmMask[tN] = {};
  SprintMountEvent evDef{}, evParsed{};
  bool hasCur = false, graphOn = false, camOn = false, travOn = false, strafeOn = false, modOn = false;
  bool modIsA = false, cfgOn = false, cfgParse = false, stick = false;
  const void* clsFacing = nullptr;
  const void* clsOther = nullptr;
  const void* clsLandIdle = nullptr;
  const void* clsLand = nullptr;
  const void* camBatch = nullptr;
  const uint8_t* bus = nullptr;
  int forN[2] = {}, sweepN[2] = {}, tmN[2][tN] = {};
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
uint64_t result_of(uint32_t h) { return (c.resMask >> (h & 15)) & 1 ? (h & 15) + 1 : 0; }
bool ready_of(uint32_t h) { return (c.readyMask >> (h & 31)) & 1; }
float range_of(uint32_t hash) {
  for (int i = 0; i < 3; ++i)
    if (kRangeHash[i] == hash) return c.range[i];
  std::abort();
}
const void* sample_actor() {
  void* x;
  std::memcpy(&x, c.actorObj, 8);
  if (!x) return nullptr;
  return c.xform[0x5f] == 0 ? c.xform : nullptr;
}
Mat4 actor_matrix() {
  void* x;
  std::memcpy(&x, c.actorObj, 8);
  return x ? *reinterpret_cast<const Mat4*>(c.xform) : c.identity;
}
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}

// ---- the original's side ----
MSABI void s_base_enter(void* p, const void*) {
  need(p == c.pe);
  call(1, kBaseEnter);
}
MSABI void s_base_exit(void* p, const void*, const void*) {
  need(p == c.pe);
  call(1, kBaseExit);
}
MSABI const Vec3* s_actor_pos(void* p) {
  need(p == c.pe);
  call(1, kActorPos);
  return &c.actorPos;
}
MSABI void s_proc_flags(void* p, uint32_t f) {
  need(p == c.pe);
  call(1, kProcFlags), val(1, uint8_t(f));
}
MSABI void* s_request(void* g, void* out, uint32_t anim, uint64_t a4, float a5, uint64_t a6) {
  need(g == c.graph);
  call(1, kRequest), val(1, anim), val(1, a4), val(1, a5), val(1, a6);
  return out;
}
MSABI uint32_t* s_clip_for(void* graph, uint32_t* out, uint32_t a, uint64_t z) {
  need(graph == c.graph && z == 0);
  call(1, kClipFor), val(1, a);
  const int n = c.forN[1]++;
  *out = (c.forMask >> (n & 31)) & 1 ? c.hFor + uint32_t(n % 3) : c.hNull;
  return out;
}
MSABI void* s_lookup(void*, uint32_t h) {
  if (h == c.hCur) return c.hasCur ? &c.clips[0] : nullptr;
  if (h >= c.hFor && h < c.hFor + 3) return &c.clips[1 + (h - c.hFor)];
  need(h == c.hNull);
  return nullptr;
}
MSABI uint32_t* s_handle_get(void* at, uint32_t* out, uint64_t z) {
  need(at == c.graph + 0x70 && z == 0);
  *out = c.hCur;
  return out;
}
MSABI void s_clip_done(void* graph, uint32_t h) {
  need(graph == c.graph);
  call(1, kClipDone), val(1, h);
}
MSABI float s_range(void* actor, const AnimClip* clip, uint32_t hash) {
  need(actor == c.actorObj);
  call(1, kRange), val(1, int32_t(clip - c.clips)), val(1, hash);
  return range_of(hash);
}
MSABI void s_mover_flags(void* p, uint8_t a, uint8_t b, uint8_t d) {
  need(p == c.pe);
  call(1, kMoverFlags), val(1, a), val(1, b), val(1, d);
}
MSABI void s_fall_mode(void* t, uint32_t m, uint64_t a, uint64_t b) {
  need(t == c.tracker && a == 0 && b == 0);
  call(1, kFallMode), val(1, m);
}
MSABI void s_trav_enter(void* t) {
  need(t == (c.travOn ? c.trav : nullptr));
  call(1, kTravEnter);
}
MSABI void s_trav_exit(void* t) {
  need(t == c.trav);
  call(1, kTravExit);
}
MSABI uint32_t* s_msg_handle(void* p, uint32_t* out) {
  need(p == c.pe);
  call(1, kHandle);
  *out = c.msgHandle;
  return out;
}
MSABI void s_message(void* bus, uint32_t hash, uint32_t h, const uint32_t* hp, uint32_t one) {
  need(bus == c.bus);
  call(1, kMessage), val(1, hash), val(1, h), val(1, *hp), val(1, one);
}
MSABI bool s_ready(const uint32_t* h) {
  call(1, kReady), val(1, *h);
  return ready_of(*h);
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
MSABI void* s_root_delta(void* g, uint8_t* out, float t0, float t1) {
  need(g == c.graph);
  call(1, kRootDelta), val(1, t0), val(1, t1);
  std::memcpy(out + 0x14, &c.rest, 12);
  return out;
}
MSABI void s_var(void* graph, uint32_t hash, float v) {
  need(graph == c.graph);
  call(1, kVar), val(1, hash), val(1, v);
}
MSABI uint32_t* s_sweep(void* world, uint32_t* out, void*, const Vec3* from, const Vec3* to, float radius,
                        uint8_t kind, const char*) {
  need(world == c.worldObj && kind == 2);
  call(1, kSweep), val(1, *from), val(1, *to), val(1, radius);
  *out = c.sweepBase + uint32_t(c.sweepN[1]++);
  return out;
}
MSABI void s_move(void* p, const Vec3* step, const Vec3* facing, uint64_t z) {
  need(p == c.pe && z == 0);
  call(1, kMove), val(1, *step), val(1, *facing);
}
MSABI void s_nop() {}
MSABI uint64_t s_zero() { return 0; }

MSABI void s_d_base_enter(void* d, const void*) {
  need(d == c.pe);
  call(1, kDBaseEnter);
}
MSABI void s_d_base_exit(void* d, void*, void*) {
  need(d == c.pe);
  call(1, kDBaseExit);
}
MSABI uint8_t* s_cam_target0(void* cm, void*, uint64_t z) {
  need(cm == c.cm && z == 0);
  call(1, kCamTarget0);
  return c.camInfo;
}
MSABI uint8_t* s_cam_dir(void* cm, void*) {
  need(cm == c.cm);
  call(1, kCamDir);
  return c.camInfo;
}
MSABI void s_cam_target(void* cm, uint32_t z, const Vec3* p, uint32_t blend) {
  need(cm == c.cm && z == 0);
  call(1, kCamTarget), val(1, *p), val(1, uint8_t(blend));
}
MSABI void s_register(void* d, const uint8_t* desc) {
  need(d == c.pe);
  call(1, kRegister), val(1, uint8_t(get<const void*>(desc) == c.camBatch));
}
MSABI void* s_find_cfg(void* a, const void* clip, uint32_t hash) {
  need(a == c.actorObj && hash == 0x91a6e23c);
  call(1, kClipEvent), val(1, int32_t(static_cast<const AnimClip*>(clip) - c.clips));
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
MSABI float s_time(void* graph, uint64_t z) {
  need(graph == c.graph && z == 0);
  call(1, kTime);
  return c.lt;
}
MSABI bool s_stick(void* t, uint64_t z) {
  need(t == c.tm && z == 0);
  call(1, kStick);
  return c.stick;
}
MSABI uint32_t s_look(void* l) {
  need(l == c.look);
  call(1, kLook);
  return c.lookHash;
}
MSABI void s_data_ctor(uint8_t* data) { std::memset(data, 0, 0x5c); }
MSABI bool s_transition(void* d, const void* cls, const uint8_t* data) {
  need(d == c.pe);
  if (cls == c.clsLandIdle) {
    call(1, kLandIdle), val(1, data[0x33]), put_bytes(1, data + 0x40, 12), val(1, data[0x4c]);
    return tm_answer(1, tLandIdle);
  }
  need(cls == c.clsLand);
  call(1, kLand), val(1, data[0x45]), put_bytes(1, data + 0x46, 2), put_bytes(1, data + 0x48, 12);
  val(1, data[0x58]);
  return tm_answer(1, tLand);
}
MSABI bool s_tm70(void* t, uint8_t type, uint64_t z1, uint64_t z2, uint8_t b0, uint32_t a1, uint32_t a2, uint32_t h,
                  float f, uint8_t b1, uint32_t z3, float z4) {
  need(t == c.tm && z1 == 0 && z2 == 0 && b0 == 0 && a1 == a2 && h == 0x6c5e4010 && f == 0.0f && b1 == 0 &&
       z3 == 0 && z4 == 0.0f);
  call(1, kTm70), val(1, type), val(1, a1);
  return tm_answer(1, t70);
}
// 0x1134ec0 zeroes +0 (word), +4, +8 (word), +0xc (qword) and +0x14 (word).
MSABI bool s_tm6f0(void* t, const uint8_t* data) {
  need(t == c.tm && get<uint16_t>(data) == 0 && get<uint32_t>(data + 4) == 0 && get<uint16_t>(data + 8) == 0 &&
       get<uint32_t>(data + 0xc) == 0 && get<uint16_t>(data + 0x11) == 0 && get<uint16_t>(data + 0x14) == 0);
  call(1, kTm6f0), val(1, data[0x10]);
  return tm_answer(1, t6f0);
}
MSABI bool s_tm68(void* t, uint32_t a, uint64_t b, uint64_t d, uint8_t has, uint32_t anim, uint64_t q, float one,
                  uint8_t b1, uint8_t b2, uint8_t b3, uint8_t b4, float z, uint8_t b5) {
  need(t == c.tm && (a & 0xff) == 0 && b == 0 && d == 0 && q == 0 && one == 1.0f && !b1 && !b2 && !b3 && !b4 &&
       z == 0.0f && !b5);
  call(1, kTm68), val(1, has), val(1, anim);
  return tm_answer(1, t68);
}
MSABI bool s_tmb0(void* t, const Vec3* v, uint8_t a, uint64_t z) {
  need(t == c.tm && z == 0);
  call(1, kTmB0), val(1, *v), val(1, a);
  return tm_answer(1, tB0);
}
MSABI float s_in_state(void* d) {
  need(d == c.pe);
  call(1, kInState);
  return c.tis;
}
MSABI void s_tm113a470(void* t, float f) {
  need(t == c.tm);
  call(1, kTm113a470), val(1, f);
}
MSABI void* s_proc(void* d) {
  need(d == c.pe);
  return &c.proc;
}
MSABI Mat4* s_sample(void* clip, Mat4* out, const void* actor, float t, uint32_t bone, uint64_t z) {
  need(actor == sample_actor() && z == 0);
  call(1, kSample), val(1, int32_t(static_cast<AnimClip*>(clip) - c.clips)), val(1, t), val(1, bone);
  *out = c.sample;
  return out;
}
MSABI void s_cam_release(void* cm, uint64_t a, uint64_t b) {
  need(cm == (c.camOn ? c.cm : nullptr) && a == 0 && b == 0);
  call(1, kCamRelease);
}
// 0x29bd7b0: the processor's graph handle, or the driver's facing modifier.
MSABI void* s_resolve(const uint32_t* h) {
  if (reinterpret_cast<const uint8_t*>(h) == c.pe + 0x100) return c.graph;
  need(reinterpret_cast<const uint8_t*>(h) == c.pe + 0x140);
  call(1, kResolve), val(1, *h);
  return c.modOn ? c.mod : nullptr;
}
MSABI const void* s_mod_cls(void* m) {
  need(m == c.mod);
  return c.modIsA ? c.clsFacing : c.clsOther;
}
MSABI bool s_isa(const void* cls, const void* target) { return cls == target; }
MSABI void s_facing_update(void* m, const Vec3* dir) {
  need(m == c.mod);
  call(1, kFacingUpdate), val(1, *dir);
}
MSABI uint32_t* s_facing_create(void* cm, uint32_t* out, uint64_t z, const uint8_t* prm) {
  need(cm == c.cm && z == 0);
  need(get<float>(prm + 0xc) == 360.0f && get<float>(prm + 0x30) == -1.0f &&
       !std::strcmp(get<const char*>(prm + 0x38), "HeroStateVaultDismountLocal"));
  call(1, kFacingCreate), put_bytes(1, prm, 12);
  *out = c.newFacing;
  return out;
}

// ---- the port's side ----
struct ProcPort final : VaultDismountWorld {
  void BaseOnEnter() override { call(0, kBaseEnter); }
  void BaseOnExit() override { call(0, kBaseExit); }
  Vec3 ActorPosition() override {
    call(0, kActorPos);
    return c.actorPos;
  }
  Mat4 ActorMatrix() override { return actor_matrix(); }
  void SetProcFlags() override { call(0, kProcFlags), val(0, uint8_t(1)); }
  uint32_t GraphHandle() override { return get<uint32_t>(c.graph + 0x1c); }
  void Request(uint32_t anim) override {
    call(0, kRequest), val(0, anim), val(0, uint64_t(0)), val(0, -1.0f), val(0, uint64_t(0));
  }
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
  float Range(const AnimClip* clip, uint32_t hash) override {
    call(0, kRange), val(0, int32_t(clip - c.clips)), val(0, hash);
    return range_of(hash);
  }
  void MoverFlags(bool b0, bool b7, bool b5) override {
    call(0, kMoverFlags), val(0, uint8_t(b0)), val(0, uint8_t(b7)), val(0, uint8_t(b5));
  }
  void FallMode() override { call(0, kFallMode), val(0, 3u); }
  bool Traversal() override { return c.travOn; }
  void TraversalEnter() override { call(0, kTravEnter); }
  void TraversalExit() override { call(0, kTravExit); }
  void Message(uint32_t hash) override {
    call(0, kHandle);
    call(0, kMessage), val(0, hash), val(0, c.msgHandle), val(0, c.msgHandle), val(0, 1u);
  }
  Vec3 RootStep() override { return get<Vec3>(c.graph + 0x54c); }
  const AnimClip* CurrentClip() override { return c.hasCur ? &c.clips[0] : nullptr; }
  Vec3 RootDelta(float t0, float t1) override {
    call(0, kRootDelta), val(0, t0), val(0, t1);
    return c.rest;
  }
  void GraphVar(uint32_t hash, float v) override { call(0, kVar), val(0, hash), val(0, v); }
  bool SweepReady(uint32_t h) override {
    call(0, kReady), val(0, h);
    return ready_of(h);
  }
  uint64_t SweepResult(uint32_t* h) override {
    call(0, kResult), val(0, *h);
    const uint64_t r = result_of(*h);
    *h = 0xffff;
    return r;
  }
  Vec3 HitPosition(uint64_t r) override { return c.hits[r - 1]; }
  uint32_t Sweep(float radius, const Vec3& from, const Vec3& to) override {
    call(0, kSweep), val(0, from), val(0, to), val(0, radius);
    return c.sweepBase + uint32_t(c.sweepN[0]++);
  }
  void Move(const Vec3& step, const Vec3& facing) override { call(0, kMove), val(0, step), val(0, facing); }
};

struct DriverPort final : VaultDismountDriverWorld {
  void BaseOnEnter() override { call(0, kDBaseEnter); }
  void BaseOnExit() override { call(0, kDBaseExit); }
  const VaultDismountProc& Processor() override { return c.proc; }
  float TimeInState() override {
    call(0, kInState);
    return c.tis;
  }
  Mat4 ActorMatrix() override { return actor_matrix(); }
  void RegisterCamera() override { call(0, kRegister), val(0, uint8_t(1)); }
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
  float Range(const AnimClip* clip, uint32_t hash) override {
    call(0, kRange), val(0, int32_t(clip - c.clips)), val(0, hash);
    return range_of(hash);
  }
  bool ClipEvent(const AnimClip* clip, SprintMountEvent* e) override {
    call(0, kClipEvent), val(0, int32_t(clip - c.clips));
    if (!c.cfgOn) return false;
    *e = c.cfgParse ? c.evParsed : c.evDef;
    return true;
  }
  Mat4 SampleBone(const AnimClip* clip, float t, uint32_t bone) override {
    call(0, kSample), val(0, int32_t(clip - c.clips)), val(0, t), val(0, bone);
    return c.sample;
  }
  float LayerTime() override {
    call(0, kTime);
    return c.lt;
  }
  bool LayerDone() override { return !(c.graph[0xa0] & 1) || (c.graph[0xa8] & 1); }
  Vec3 CameraTarget() override {
    call(0, kCamTarget0);
    return get<Vec3>(c.camInfo + 0x30);
  }
  void CameraMode() override {
    const uint32_t m[2] = {3, 2};
    std::memcpy(c.cm + 0x80, m, 8);
  }
  Vec3 CameraDirection() override {
    call(0, kCamDir);
    return get<Vec3>(c.camInfo + 0x18);
  }
  void CameraTargetAt(const Vec3& p, bool blend) override { call(0, kCamTarget), val(0, p), val(0, uint8_t(blend)); }
  uint32_t CameraHandle() override { return c.camOn ? c.camHandle : 0; }
  void CameraRelease() override { call(0, kCamRelease); }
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
  uint8_t MoverF716() override { return c.mover[0x716]; }
  bool Strafe() override { return c.strafeOn && get<uint32_t>(c.strafe + 0x68) != 0; }
  uint32_t LookHash() override {
    call(0, kLook);
    return c.lookHash;
  }
  void Tm113a470(float t) override { call(0, kTm113a470), val(0, t); }
  bool TmStick() override {
    call(0, kStick);
    return c.stick;
  }
  bool Tm70(uint8_t type, uint32_t anim) override {
    call(0, kTm70), val(0, type), val(0, anim);
    return tm_answer(0, t70);
  }
  bool Tm6f0(bool strafe) override {
    call(0, kTm6f0), val(0, uint8_t(strafe));
    return tm_answer(0, t6f0);
  }
  bool Tm68(uint32_t anim) override {
    call(0, kTm68), val(0, uint8_t(anim != 0)), val(0, anim ? anim : 0xffffffffu);
    return tm_answer(0, t68);
  }
  bool TmB0() override {
    call(0, kTmB0), val(0, Vec3{0.0f, 0.0f, 0.0f}), val(0, uint8_t(1));
    return tm_answer(0, tB0);
  }
  bool RequestLandIdle(uint32_t anim, uint8_t f33) override {
    call(0, kLandIdle), val(0, f33), val(0, -5.0f), val(0, 1.0f), val(0, anim), val(0, uint8_t(1));
    return tm_answer(0, tLandIdle);
  }
  bool RequestLand(uint32_t anim, uint8_t f45) override {
    call(0, kLand), val(0, f45), val(0, uint16_t(0x40)), val(0, anim), val(0, 1.0f), val(0, -5.0f),
        val(0, uint8_t(1));
    return tm_answer(0, tLand);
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
  a.phase = pick(r, 0, 1), a.prevPhase = r.chance(80) ? a.phase - r.uni(0, 0.05f) : pick(r, 0, 1);
  a.duration = pick(r, 0, 3), a.rate = r.chance(50) ? 1.0f : pick(r, -3, 3);
}
uint32_t mask(Rng& r, int pct) {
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
  ts::Checker k{"state_vault_dismount_oracle"};
  Rng r(1);

  const struct {
    uint64_t rva;
    const void* fn;
  } stubs[] = {
      {0x3673ab0, (const void*)&s_base_enter},  {0x3674a80, (const void*)&s_base_exit},
      {0x29ba760, (const void*)&s_actor_pos},   {0x119e120, (const void*)&s_proc_flags},
      {0x28c7080, (const void*)&s_request},     {0x28ce180, (const void*)&s_clip_for},
      {0x28b6720, (const void*)&s_lookup},      {0x28d2480, (const void*)&s_handle_get},
      {0x28cc150, (const void*)&s_clip_done},   {0x3257000, (const void*)&s_range},
      {0x119e8f0, (const void*)&s_mover_flags}, {0xf329f0, (const void*)&s_fall_mode},
      {0xfbad30, (const void*)&s_trav_enter},   {0xfbad50, (const void*)&s_trav_exit},
      {0x29ba730, (const void*)&s_msg_handle},  {0x2a3eea0, (const void*)&s_message},
      {0x2beead0, (const void*)&s_ready},       {0x2beea10, (const void*)&s_result},
      {0x2bf1a40, (const void*)&s_hit_pos},     {0x28cbd60, (const void*)&s_root_delta},
      {0x28cebc0, (const void*)&s_var},         {0x2bcdee0, (const void*)&s_nop},
      {0x2be4170, (const void*)&s_zero},        {0x2bd6cd0, (const void*)&s_nop},
      {0x2bd6bc0, (const void*)&s_nop},         {0x2bd6b90, (const void*)&s_nop},
      {0x2c00900, (const void*)&s_sweep},       {0x119e880, (const void*)&s_move},
      {0x3678b70, (const void*)&s_d_base_enter}, {0x119f330, (const void*)&s_d_base_exit},
      {0x1061090, (const void*)&s_cam_target},  {0x29b9ef0, (const void*)&s_register},
      {0x3256dd0, (const void*)&s_find_cfg},    {0x23cbc70, (const void*)&s_ev_ctor},
      {0x309fe10, (const void*)&s_nop},         {0x30a38f0, (const void*)&s_ev_parse},
      {0x23dc060, (const void*)&s_nop},         {0x23cdc80, (const void*)&s_nop},
      {0x28cc750, (const void*)&s_time},        {0x1138380, (const void*)&s_stick},
      {0x1097d70, (const void*)&s_look},        {0x1365e90, (const void*)&s_data_ctor},
      {0x12e5f60, (const void*)&s_data_ctor},   {0x119fac0, (const void*)&s_transition},
      {0x3673d70, (const void*)&s_in_state},    {0x113a470, (const void*)&s_tm113a470},
      {0x119f3f0, (const void*)&s_proc},        {0x28da300, (const void*)&s_sample},
      {0x2af4760, (const void*)&s_zero},        {0x105c380, (const void*)&s_cam_release},
      {0x29bd7b0, (const void*)&s_resolve},     {0x29ba530, (const void*)&s_isa},
      {0x9ad7c0, (const void*)&s_facing_update}, {0x105fce0, (const void*)&s_facing_create},
  };
  for (const auto& s : stubs) o.exe.patch_jump(s.rva, s.fn);
  c.identity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  o.exe.ref<Mat4>(0xa019980) = c.identity;
  o.exe.ref<void*>(0x9f57530) = c.worldObj;
  c.clsFacing = &o.exe.ref<uint8_t>(0xae74670);
  c.clsOther = &o.exe.ref<uint8_t>(0xb1f8b70);
  c.clsLandIdle = &o.exe.ref<uint8_t>(0xb250bc0);
  c.clsLand = &o.exe.ref<uint8_t>(0xb246af0);
  c.camBatch = &o.exe.ref<uint8_t>(0x133e700);
  c.bus = &o.exe.ref<uint8_t>(0xbb51c20);
  c.tmVt[0x68 / 8] = (const void*)&s_tm68;
  c.tmVt[0x70 / 8] = (const void*)&s_tm70;
  c.tmVt[0xb0 / 8] = (const void*)&s_tmb0;
  c.tmVt[0x6f0 / 8] = (const void*)&s_tm6f0;
  c.camVt[0x78 / 8] = (const void*)&s_cam_dir;
  c.camVt[0x120 / 8] = (const void*)&s_cam_target0;
  c.modVt[0x48 / 8] = (const void*)&s_mod_cls;
  c.evVt[0x38 / 8] = c.evVt[0x48 / 8] = c.evVt[0x50 / 8] = (const void*)&s_ev_vf;
  put(c.tm, c.tmVt);
  put(c.cm, c.camVt);
  put(c.mod, c.modVt);

  auto o_p_enter = o.fn<MSABI void (*)(void*, const void*)>(0x133cf90);
  auto o_p_exit = o.fn<MSABI void (*)(void*, void*, void*)>(0x133d230);
  auto o_p_batch = o.fn<MSABI void (*)(void* const*, int, float)>(0x133d320);
  auto o_d_enter = o.fn<MSABI void (*)(void*, const void*)>(0x133de80);
  auto o_check = o.fn<MSABI bool (*)(void*)>(0x133e050);
  auto o_d_exit = o.fn<MSABI void (*)(void*, void*, void*)>(0x133dfe0);
  auto o_d_batch = o.fn<MSABI void (*)(void* const*, int, float)>(0x133e410);
  auto o_camera = o.fn<MSABI void (*)(void*, float)>(0x133e710);

  enum Mode { kPEnter, kPExit, kPBatch, kDEnter, kCheck, kDExit, kDBatch, kCamera, kModes };
  const char* names[kModes] = {"proc OnEnter", "proc OnExit", "proc batch", "OnEnter",
                               "CheckTransitions", "OnExit", "batch", "camera"};
  static VaultDismountProc p0, pe, pp;
  static VaultDismountDriver d0, de, dp;
  static uint8_t cm0[sizeof c.cm], cmWant[sizeof c.cm];
  int n_mode[kModes] = {}, n_true = 0, n_sweeps = 0, n_land = 0, n_release = 0;
  for (int i = 0; i < n; ++i) {
    const int mode = int(r.next() % kModes);
    n_mode[mode]++;

    // World.
    const Mat4 am = rand_pose(r, {r.uni(-50, 50), r.uni(-5, 30), r.uni(-50, 50)}, 0);
    const Vec3 at{am.r[3].x, am.r[3].y, am.r[3].z};
    for (size_t b = 0; b < sizeof c.xform; ++b) c.xform[b] = uint8_t(r.next());
    std::memcpy(c.xform, &am, sizeof am);
    if (r.chance(70)) c.xform[0x5f] = 0;
    put(c.actorObj, r.chance(95) ? c.xform : nullptr);
    c.actorPos = r.chance(90) ? at : rand_vec(r, -50, 50);
    c.sample = rand_pose(r, {0, 0, 0}, 2);
    for (Vec3& h : c.hits) h = {at.x + r.uni(-3, 3), at.y - near(r, 1.0f, -1, 4), at.z + r.uni(-3, 3)};
    c.lt = pick(r, 0, 2), c.tis = near(r, r.chance(50) ? 0.1f : 0.2f, 0, 0.5f);
    for (float& v : c.range) v = r.chance(25) ? -1.0f : pick(r, 0, 2);
    c.hCur = uint32_t(r.next()) | 1, c.hFor = c.hCur + 2, c.hNull = c.hCur + 6;
    c.forMask = r.chance(80) ? ~0u : uint32_t(r.next());
    c.sweepBase = uint32_t(r.next()), c.resMask = uint32_t(r.next()), c.readyMask = mask(r, 60);
    c.newFacing = uint32_t(r.next()), c.camHandle = uint32_t(r.next()), c.msgHandle = uint32_t(r.next());
    c.lookHash = r.chance(50) ? 0x248b72be : uint32_t(r.next());
    for (uint32_t& m : c.tmMask) m = mask(r, r.chance(30) ? 0 : 20);
    c.hasCur = r.chance(90), c.graphOn = mode != kCamera || r.chance(95);
    c.camOn = mode != kDExit || r.chance(90), c.travOn = r.chance(80), c.strafeOn = r.chance(70);
    c.modOn = r.chance(60), c.modIsA = r.chance(70), c.cfgOn = r.chance(70), c.cfgParse = r.chance(60);
    c.stick = r.chance(50);
    const uint64_t cfg0 = c.cfgParse ? 0x1001 : 0x1000;
    std::memcpy(c.cfg, &cfg0, 8);
    for (SprintMountEvent* e : {&c.evDef, &c.evParsed}) {
      e->clipExit = rand_anim(r), e->clipIdle = rand_anim(r), e->clipPath = rand_anim(r);
      e->land = r.chance(30), e->noFall = r.chance(30);
    }
    for (AnimClip& a : c.clips) rand_clip(r, a);
    c.rest = {pick(r, -1, 1), r.chance(10) ? (r.chance(50) ? 0.001f : -0.001f) : pick(r, -2, 1), pick(r, -1, 3)};
    const Vec3 step{pick(r, -0.1f, 0.1f), pick(r, -0.1f, 0.1f), pick(r, -0.1f, 0.1f)};
    std::memcpy(c.graph + 0x54c, &step, 12);
    const uint32_t gh = uint32_t(r.next());
    std::memcpy(c.graph + 0x1c, &gh, 4);
    c.graph[0xa0] = uint8_t(r.next()), c.graph[0xa8] = uint8_t(r.next());
    c.mover[0x716] = flag(r);
    const uint32_t s68 = r.chance(50) ? 0 : uint32_t(r.next());
    std::memcpy(c.strafe + 0x68, &s68, 4);
    for (uint8_t& b : c.camInfo) b = uint8_t(r.next());
    const Vec3 ct = rand_vec(r, -50, 50), cd = rand_dir(r);
    std::memcpy(c.camInfo + 0x30, &ct, 12);
    std::memcpy(c.camInfo + 0x18, &cd, 12);
    for (size_t b = 8; b < sizeof c.cm; ++b) c.cm[b] = uint8_t(r.next());
    std::memcpy(c.cm + 0x220, &c.camHandle, 4);
    put(c.cache + 0x50, c.graphOn ? c.graph : nullptr);
    put(c.cache + 0xf8, c.mover);
    put(c.cache + 0x108, c.camOn ? c.cm : nullptr);
    put(c.cache + 0x128, c.strafeOn ? c.strafe : nullptr);
    put(c.cache + 0x1f0, c.travOn ? c.trav : nullptr);
    put(c.cache + 0x250, c.tracker);
    put(c.cache + 0x2c8, c.look);

    // Processor (the driver's Processor() too).
    for (size_t b = 0; b < sizeof p0; ++b) reinterpret_cast<uint8_t*>(&p0)[b] = uint8_t(r.next());
    std::memset(p0.base, 0, sizeof p0.base);
    put(p0.base + 0x10, c.actorObj);
    put(p0.base + 0xf0, c.cache);
    const float scale = r.chance(80) ? 1.0f : pick(r, 0, 2);
    std::memcpy(p0.base + 0x18, &scale, 4);
    p0.base[0x25] = r.chance(85) ? 1 : uint8_t(r.next() & 3);
    p0.land = {at.x + r.uni(-2, 2), at.y - near(r, 1.0f, -1, 3), at.z + r.uni(-2, 2)};
    p0.rest = rand_vec(r, -2, 2);
    p0.radius = pick(r, 0, 0.5f);
    p0.exitT = r.chance(30) ? 1e30f : pick(r, 0, 2);
    p0.releaseT = r.chance(30)   ? 1e30f
                  : r.chance(20) ? c.clips[0].phase * c.clips[0].duration
                                 : near(r, c.clips[0].phase, 0, 2);
    p0.flags = uint8_t(r.next());
    c.proc = p0;

    // Driver.
    for (size_t b = 0; b < sizeof d0; ++b) reinterpret_cast<uint8_t*>(&d0)[b] = uint8_t(r.next());
    std::memset(d0.base, 0, sizeof d0.base);
    put(d0.base + 0x10, c.actorObj);
    std::memcpy(d0.base + 0x18, &scale, 4);
    d0.base[0x25] = p0.base[0x25];
    put(d0.base + 0x110, c.tm);
    put(d0.base + 0x128, c.cache);
    d0.facing = r.chance(50) ? c.camHandle : uint32_t(r.next());
    d0.dir = rand_dir(r), d0.camTarget = rand_vec(r, -50, 50);
    d0.exitT = r.chance(30) ? 1e30f : r.chance(5) ? NAN : near(r, c.lt, 0, 2);
    d0.idleT = r.chance(30) ? 1e30f : r.chance(5) ? NAN : near(r, c.lt, 0, 2);
    d0.clipExit = rand_anim(r), d0.clipIdle = rand_anim(r);
    d0.moveExit = flag(r), d0.camFacing = flag(r);

    VaultDismountData req;
    for (size_t b = 0; b < sizeof req; ++b) reinterpret_cast<uint8_t*>(&req)[b] = uint8_t(r.next());
    req.dir = rand_dir(r), req.anim = rand_anim(r);
    req.radius = r.chance(30) ? -1.0f : pick(r, -0.5f, 0.5f);
    const float dt = r.chance(5) ? ext(r) : r.uni(0.001f, 0.05f);

    // Run both: the original on pe / de, the port on pp / dp, each from the same camera manager bytes.
    pe = pp = p0, de = dp = d0;
    std::memcpy(cm0, c.cm, sizeof cm0);
    for (int who = 0; who < 2; ++who) {
      c.log[who].clear();
      c.forN[who] = c.sweepN[who] = 0;
      for (int& m : c.tmN[who]) m = 0;
    }
    const bool proc = mode <= kPBatch;
    c.pe = proc ? reinterpret_cast<uint8_t*>(&pe) : reinterpret_cast<uint8_t*>(&de);
    const bool active = !(c.pe[0x25] & 2) && (c.pe[0x25] & 1);
    void* const list[2] = {c.pe, c.pe};
    bool re = false;
    switch (mode) {
      case kPEnter: o_p_enter(&pe, &req); break;
      case kPExit: o_p_exit(&pe, nullptr, nullptr); break;
      case kPBatch: o_p_batch(list, 1, dt); break;
      case kDEnter: o_d_enter(&de, &req); break;
      case kCheck: re = o_check(&de); break;
      case kDExit: o_d_exit(&de, nullptr, nullptr); break;
      case kDBatch: o_d_batch(list, 1, dt); break;
      case kCamera: o_camera(&de, dt); break;
    }
    std::memcpy(cmWant, c.cm, sizeof cmWant);
    std::memcpy(c.cm, cm0, sizeof cm0);
    ProcPort pw;
    DriverPort dw;
    bool rp = false;
    switch (mode) {
      case kPEnter: VaultDismountOnEnter(pp, req, pw); break;
      case kPExit: VaultDismountOnExit(pw); break;
      case kPBatch:
        if (active) VaultDismountUpdate(pp, pw);
        break;
      case kDEnter: VaultDismountDriverOnEnter(dp, req, dw); break;
      case kCheck: rp = VaultDismountCheckTransitions(dp, dw); break;
      case kDExit: VaultDismountDriverOnExit(dp, dw); break;
      case kDBatch:
        if (active) VaultDismountDriverUpdate(dw);
        break;
      case kCamera: VaultDismountCamera(dp, dt, dw); break;
    }
    n_true += re;
    if (mode == kPBatch) {
      n_sweeps += (pe.flags & 4) != 0;
      n_land += (pe.flags & 1) && !(p0.flags & 1);
      n_release += (pe.flags & 2) && !(p0.flags & 2);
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
    if (proc) cmp(&pp, &pe, sizeof pe, "processor");
    else cmp(&dp, &de, sizeof de, "driver");
    cmp(c.cm, cmWant, sizeof cmWant, "camera manager");
    cmp(c.log[0].data(), c.log[1].data(), std::min(c.log[0].size(), c.log[1].size()), "call log");
    k.eq_u32(uint32_t(c.log[0].size()), uint32_t(c.log[1].size()), "call log size", i);
    if (mode == kCheck) k.eq_u32(uint32_t(rp), uint32_t(re), "result", i);
  }
  std::fprintf(stderr, "%d cases:", n);
  for (int m = 0; m < kModes; ++m) std::fprintf(stderr, " %d %s,", n_mode[m], names[m]);
  std::fprintf(stderr, " %d exits taken; batches sweeping %d, landing %d, releasing %d\n", n_true, n_sweeps, n_land,
               n_release);
  std::fprintf(stderr, "original calls by kind:");
  for (int kind = 1; kind < int(kNumCalls); ++kind) std::fprintf(stderr, " %d", reached[kind]);
  std::fprintf(stderr, "\n");
  return k.report();
}
