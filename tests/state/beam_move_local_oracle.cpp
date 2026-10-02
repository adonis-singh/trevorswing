// Oracle test of the HeroStateBeamMove Local (port/state/beam_move.cpp): the inputs 0x1210620 with 0x1204470,
// 0x1138380 and Normalize 0x38a3d0 native in the exe, the clip events 0x120f500 and the gait and speed 0x120ee00. The exe runs on a fake Local, TM, actor, cache and finder; its
// engine calls (the Local's vf+0xb0 stick, InputQueryByHash, the config, 0x10bac40, the sprint binding and
// Input_AnalogAbove, the finder 0x29bd7b0 / 0xf93d70 / 0xf93c60, the camera yaw, State_TimeInPhase,
// 0x144ec00, 0x3676890) go to stubs that answer and append to a call log, and the port's env appends the same
// records. Per case: a random Local and answers; the Local bytes and the logs must match. Needs the game files.
//
//   state_beam_move_local_oracle [cases]
#include <immintrin.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_beam_move.h"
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
  float any(float range) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return std::nanf("");
      case 3: return -std::nanf("");
      default: return uni(-range, range);
    }
  }
};

Vec3 unit(Rng& r) {
  const Vec3 v{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return l > 1e-3f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{1, 0, 0};
}

// A direction: unit, flat, tiny, zero or with a NaN.
Vec3 dir(Rng& r) {
  switch (r.next() % 10) {
    case 0: return {0.0f, 0.0f, 0.0f};
    case 1: return {r.uni(-1e-4f, 1e-4f), r.uni(-1e-4f, 1e-4f), r.uni(-1e-4f, 1e-4f)};
    case 2: return {r.any(1), r.any(1), r.any(1)};
    case 3: {
      const float a = r.uni(0.0f, 6.2831853f);
      return {std::cos(a), 0.0f, std::sin(a)};
    }
    default: return unit(r);
  }
}

enum Id {
  kStick = 1, kMag, kMover, kSprint, kAhead, kEnd, kYaw, kPhaseT, kEnv, kPhaseSince, kStop, kEvent,
  kMoverVel, kRoot, kClipT, kPlatform, kMoveRef, kTurn, kSetMatrix, kFacing, kCombat, kMode12, kPhaseClock, kNearEnd,
  kStopClip, kStance, kVariant, kStart, kGraphMsg, kAlign, kAlignDir, kAlignOn, kRelease, kReleaseDir, kBaseA, kNextBeam,
  kHeroMoverMode, kVar, kSend, kLook, kDriver, kHeader, kSendUpdate, kTis, kBaseEnter, kSetRef, kRefHandle, kSides,
  kEnsure, kBaseExit, kPos, kLookupMsg, kProcSend, kBaseInit, kClock
};
struct Call {
  int id;
  uint32_t a, b;
  float f;
  bool operator==(const Call& o) const {
    return id == o.id && a == o.a && b == o.b && !std::memcmp(&f, &o.f, 4);
  }
};
std::vector<Call> g_log;
std::vector<uint8_t> g_sets;
void log(int id, uint32_t a = 0, uint32_t b = 0, float f = 0.0f) { g_log.push_back({id, a, b, f}); }

struct Answers {
  Vec3 stick, raw;
  float mag;
  int32_t moverMode;
  bool input, binding, analog, ahead, end, env;
  float yaw, phaseT, since;
  bool comp, asset;
  float range, events[4];
  Vec3 moverVel, root, shift;
  float clipT;
  bool platform, turned, writes;
  Quat q;
  Vec3 facing;
  bool layer, playable, starts, combat, mode12, nearEnd, stance, aheadNear, nextBeam;
  uint32_t stopClip;
  float now, tis;
  uint32_t refHandle;
  Vec3 pos;
  bool has2d8;
  uint32_t clock;
} g_a;
const uint32_t kEvents[4] = {0x3889fb34, 0x54638a5f, 0x372bbe14, 0xdaec0b0d};

alignas(16) uint8_t g_loc[0x2b0], g_tm[0x800], g_actor[0x100], g_comp[0x10], g_asset[0x420], g_block[0x40], g_cache[0x300], g_owner[0x10];
alignas(16) uint8_t g_speedCfg[0x60], g_cfg[0x200], g_finder[0x10], g_ref[0x44], g_ahead[0x44], g_aheadNear[0x44], g_nextBeam[0x44], g_cam[0x10], g_ptrs[0x60],
    g_input[0x10], g_mover[0x80], g_graph[0x80], g_plat[0x10], g_mgr[0x10], g_proc[0x10], g_msgDef[0x20], g_varIdx[0x40],
    g_big[0xd000];
uint64_t g_resolved;
void* g_locVt[0x20];
const void* g_driverTable;
const void* g_beamCollision;
const void* g_msgNames[2];
alignas(16) uint8_t g_req[0x44], g_c2d8[0x250], g_msgs[2][8];
void* g_camVt[0x20];
void* g_moverVt[0x20];
void* g_platVt[0x20];

void need(bool ok) {
  if (!ok) std::abort();
}

MSABI float* s_stick(const void* self, float* out, float dz) {
  need(self == g_loc);
  log(kStick, 0, 0, dz);
  const Vec3& v = dz == 0.0f ? g_a.raw : g_a.stick;
  std::memcpy(out, &v, 12);
  return out;
}
MSABI float s_mag(const void* actor, float, uint32_t a, uint32_t b, uint32_t c) {
  need(actor == g_actor && a == 0x4453c00 && b == 0x73420c96 && c == 0xcf8dea56);
  log(kMag);
  return g_a.mag;
}
MSABI const void* s_finder(const void* h) {
  need(h == g_loc + 0x148);
  return g_finder;
}
MSABI const void* s_config(const void* owner) {
  need(owner == g_owner);
  return g_cfg;
}
MSABI const void* s_speedConfig(const void* owner, uint32_t i) {
  need(owner == g_owner && i == 10);
  return g_speedCfg;
}
MSABI int32_t s_moverMode(const void*) {
  log(kMover);
  return g_a.moverMode;
}
MSABI const void* s_binding(const void* input, const uint64_t* slot) {
  need(input == g_input && slot[0] == uint64_t(uintptr_t(g_input)));
  log(kSprint);
  return g_a.binding ? g_input + 8 : nullptr;
}
MSABI bool s_analog(const void* input, const void* entry, uint32_t) {
  need(input == g_input && entry == g_input + 8);
  return g_a.analog;
}
MSABI const void* s_ahead(const void* finder, float d, uint8_t f) {
  need(finder == g_finder && (d == 3.0f || d == 0.66f) && f == 1);
  log(kAhead, 0, 0, d);
  if (d == 0.66f) return g_a.aheadNear ? g_aheadNear : nullptr;
  return g_a.ahead ? g_ahead : nullptr;
}
MSABI void* s_entryCtor(void* e) { return e; }
MSABI bool s_end(const void* finder, const void*, float d) {
  need(finder == g_finder && d == 2.0f);
  log(kEnd);
  return g_a.end;
}
MSABI float s_yaw(const void* cam) {
  need(cam == g_cam);
  log(kYaw);
  return g_a.yaw;
}
MSABI float s_timeInPhase(const void* self, uint32_t i) {
  need(self == g_loc && i == 0);
  log(kPhaseT);
  return g_a.phaseT;
}
MSABI bool s_env(const void* actor, const float*) {
  need(actor == g_actor);
  log(kEnv);
  return g_a.env;
}
MSABI float s_since(const void* sv) {
  need(sv == g_loc + 0x1c8);
  log(kPhaseSince);
  return g_a.since;
}

MSABI const void* s_comp(const void* at, const void* cls) {
  need((at == g_actor + 0x80 || at == g_actor + 0x58) && cls == ts::Oracle::get().exe.at(0xba9e3a0));
  return g_a.comp ? g_comp : nullptr;
}
MSABI const int32_t* s_clipId(const void* comp, int32_t* out, int32_t clip, uint8_t one) {
  need((comp == g_comp || comp == g_graph) && one == 1);
  *out = clip * 3 + 1;
  return out;
}
MSABI const void* s_asset(const void* cls, int32_t id) {
  need(cls == ts::Oracle::get().exe.at(0xba9da60));
  std::memcpy(g_asset, &id, 4);
  if (id == 77) return g_a.layer ? g_asset : nullptr;
  return g_a.asset ? g_asset : nullptr;
}
MSABI float s_range(const void* actor, const void* asset, uint32_t hash) {
  need(actor == g_actor && asset == g_asset && hash == 0x3bff28c9);
  int32_t id;
  std::memcpy(&id, g_asset, 4);
  log(kStop, uint32_t(id));
  return g_a.range;
}
MSABI float s_event(const void* actor, uint32_t hash, uint32_t z) {
  need(actor == g_actor && z == 0);
  log(kEvent, hash);
  for (int i = 0; i < 4; i++)
    if (hash == kEvents[i]) return g_a.events[i];
  std::abort();
}

MSABI float* s_moverVel(const void* self, float* out, uint8_t excludePlatform) {
  need(self == g_mover && excludePlatform <= 1);
  log(kMoverVel, excludePlatform);
  std::memcpy(out, &g_a.moverVel, 12);
  return out;
}
MSABI void* s_root(const void* graph, uint8_t* buf) {
  need(graph == g_graph);
  log(kRoot);
  std::memcpy(buf + 0x14, &g_a.root, 12);
  return buf;
}
MSABI float s_clipT(const void* graph, uint32_t z) {
  need(graph == g_graph && z == 0);
  log(kClipT);
  return g_a.clipT;
}
MSABI const void* s_resolve(const uint64_t* h) {
  g_resolved = *h;
  return &g_resolved;
}
// Handles with low bits 0 have no platform; the others move by shift times those bits.
Vec3 platformShift(uint64_t h, const Vec3& p) {
  log(kPlatform, uint32_t(h), 0, p.x);
  const float k = float(h & 3);
  return {g_a.shift.x * k, g_a.shift.y * k, g_a.shift.z * k};
}
MSABI float* s_platform(float* out, const uint64_t* ent, const float* p) {
  need(ent == &g_resolved);
  const Vec3 v = platformShift(*ent, {p[0], p[1], p[2]});
  std::memcpy(out, &v, 12);
  return out;
}
// Moves the entry along its tangent by dist.
void walk(ledge::Entry& e, float dist) {
  log(kMoveRef, uint32_t(e.handle), 0, dist);
  e.point = {e.point.x + e.tangent.x * dist, e.point.y + e.tangent.y * dist, e.point.z + e.tangent.z * dist};
  e.t = e.t + dist * 0.1f;
}
MSABI float s_moveRef(ledge::Entry* e, const uint64_t* q, float dist, uint8_t dyn, const Vec3* dir, float maxAngle) {
  need(e == reinterpret_cast<ledge::Entry*>(g_ref) && *q == 0x80 && dyn == 1 &&
       dir == reinterpret_cast<const Vec3*>(g_loc + 0x18c) && maxAngle == 1.58824956f);
  walk(*e, dist);
  return dist;
}

uint32_t hash(const void* p, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) h = (h ^ static_cast<const uint8_t*>(p)[i]) * 16777619u;
  return h;
}
MSABI const void* s_platObj(const uint64_t* ent) {
  need(ent == &g_resolved);
  return g_a.platform ? g_plat : nullptr;
}
MSABI Quat* s_turn(const void* plat, Quat* out, const Vec3* p, int32_t frame) {
  need(plat == g_plat && frame == -1);
  log(kTurn, uint32_t(g_resolved), 0, p->x);
  *out = g_a.q;
  return out;
}
MSABI uint32_t* s_clipHandle(const void* h, uint32_t* out, uint32_t z) {
  need(h == g_graph + 0x70 && z == 0);
  *out = 77;
  return out;
}
MSABI void s_setMatrix(const void* xf, const Mat4* m, const void* at) {
  need(xf == *reinterpret_cast<void**>(g_actor) && at == static_cast<const uint8_t*>(xf) + 0x70);
  log(kSetMatrix, hash(m, sizeof *m));
}
uint8_t facingAnswer(Vec3* dir, const wallrun::FacingRequest& r) {
  log(kFacing, hash(&r, 0x1b), hash(dir, 12));
  if (g_a.writes) *dir = g_a.facing;
  return g_a.turned;
}
MSABI uint8_t s_facing(const void* graph, Vec3* dir, const wallrun::FacingRequest* r) {
  need(graph == g_graph);
  return facingAnswer(dir, *r);
}

MSABI bool s_combat(const void* mgr) {
  need(mgr == g_mgr);
  log(kCombat);
  return g_a.combat;
}
MSABI bool s_mode12(const void* mgr) {
  need(mgr == g_mgr);
  log(kMode12);
  return g_a.mode12;
}
MSABI void s_baseInit(const void* self) {
  need(self == g_loc);
  log(kBaseInit);
}
MSABI uint32_t* s_clock(const void* self, uint32_t* out) {
  need(self == g_loc);
  log(kClock);
  *out = g_a.clock;
  return out;
}
MSABI void s_setPhase(uint8_t* sv, uint8_t v) {
  need(sv == g_loc + 0x1c8);
  log(kPhaseClock);
  g_sets.push_back(v);
  if (sv[0] != v) sv[1] = sv[0];
  sv[2] |= 1;
  std::memcpy(sv + 4, &g_a.now, 4);
  sv[0] = v;
}
MSABI bool s_nearEnd(const void* graph, float window, uint32_t z) {
  need(graph == g_graph && z == 0);
  log(kNearEnd, 0, 0, window);
  return g_a.nearEnd;
}
MSABI const void* s_proc(const void* self) {
  need(self == g_loc);
  return g_proc;
}
MSABI uint32_t s_stopClip(const void* proc) {
  need(proc == g_proc);
  log(kStopClip);
  return g_a.stopClip;
}
MSABI bool s_stance(const void* actor) {
  need(actor == g_actor);
  log(kStance);
  return g_a.stance;
}
MSABI void s_variant(const void* clip, int32_t v, uint32_t hash) {
  need(clip == g_asset && hash == 0xbcb74ebf);
  log(kVariant, uint32_t(v));
}
MSABI uint32_t s_start(const void* clip, uint32_t z) {
  need(clip == g_asset && z == 0);
  uint32_t id;
  std::memcpy(&id, g_asset, 4);
  log(kStart, id);
  return g_a.starts ? 0x101 : 0;
}
MSABI void s_graphMsg(const void* self) {
  need(self == g_loc);
  log(kGraphMsg);
}

MSABI void s_align(const uint8_t* cm, const Vec3* side, const Vec3* tangent) {
  need(cm == g_cam + 0x868);
  log(kAlign, hash(side, 12), hash(tangent, 12));
}
MSABI void s_alignDir(const uint8_t* cm, const Vec3* dir) {
  need(cm == g_cam + 0x868);
  log(kAlignDir, hash(dir, 12));
}
MSABI void s_alignOn(const uint8_t* cm) {
  need(cm == g_cam + 0x3a8);
  log(kAlignOn);
}
MSABI void s_release(const uint8_t* cm) {
  need(cm == g_cam + 0x868);
  log(kRelease);
}
MSABI void s_releaseDir(const uint8_t* cm) {
  need(cm == g_cam + 0x868);
  log(kReleaseDir);
}

Mat4 actorTransform() {
  const void* xf = *reinterpret_cast<void**>(g_actor);
  Mat4 m;
  std::memcpy(&m, xf ? xf : ts::Oracle::get().exe.at(0xa019980), sizeof m);
  return m;
}

MSABI void s_baseA(const void* self, float dt) {
  need(self == g_loc);
  log(kBaseA, 0, 0, dt);
}
MSABI bool s_nextBeam(const void* self, uint8_t* out, float dist, uint8_t along) {
  need(self == g_loc && dist == 0.66f && along == 0);
  log(kNextBeam);
  if (g_a.nextBeam) std::memcpy(out, g_nextBeam, 0x44);
  return g_a.nextBeam;
}
MSABI void s_heroMoverMode(const void* mgr, int32_t mode) {
  need(mgr == g_mgr);
  log(kHeroMoverMode, uint32_t(mode));
}
int32_t varIndex(uint32_t hash) { return hash & 0x100 ? -1 : int32_t((hash >> 3) & 0x3f); }
MSABI const uint8_t* s_varIndex(const uint8_t* def, uint32_t hash) {
  need(def == g_msgDef + 0x10);
  return varIndex(hash) < 0 ? nullptr : g_varIdx + varIndex(hash);
}
MSABI void s_varSet(const void* const* msg, int32_t idx, const void* v, uint32_t size) {
  need(*msg == g_msgDef);
  log(kVar, uint32_t(idx), hash(v, size), float(size));
}
MSABI void s_baseEnter(const void* self, const void* req) {
  need(self == g_loc && req == g_req);
  log(kBaseEnter);
}
MSABI void s_setRef(const void* ref, uint64_t handle, float t, uint8_t flag, const Vec3* extra) {
  need(ref == g_ref);
  log(kSetRef, uint32_t(handle ^ handle >> 32), hash(extra, 12) ^ flag, t);
}
MSABI uint32_t* s_refHandle(uint32_t* out, const void* ref, const void* actor) {
  need(ref == g_ref && actor == g_actor);
  log(kRefHandle);
  *out = g_a.refHandle;
  return out;
}
MSABI void s_sides(const void* self) {
  need(self == g_loc);
  log(kSides);
}
MSABI const void* s_ensure(const void* actor, const void* cls, uint64_t r8) {
  need(actor == g_actor && cls == g_beamCollision && !r8);
  log(kEnsure);
  return nullptr;
}
MSABI void s_baseExit(const void* self) {
  need(self == g_loc);
  log(kBaseExit);
}
MSABI const Vec3* s_pos(const void* self) {
  need(self == g_loc);
  log(kPos);
  return &g_a.pos;
}
MSABI const void* s_lookupMsg(const void* name) {
  need(name == g_msgNames[0] || name == g_msgNames[1]);
  const int i = name == g_msgNames[1];
  log(kLookupMsg, uint32_t(i));
  return g_msgs[i];
}
MSABI void s_procSend(const void* proc, const void* const* msg) {
  need(proc == g_proc && *msg == g_msgDef);
  log(kProcSend);
}
MSABI void s_look(const void* self, float dt) {
  need(self == g_loc);
  log(kLook, 0, 0, dt);
}
MSABI void s_driver(const void* self, const void* table, uint32_t kind, float dt) {
  need(self == g_loc && table == g_driverTable && kind == 3);
  log(kDriver, 0, 0, dt);
}
MSABI void s_header(const void* const* msg, const void* actor, const void* r8) {
  need(*msg == g_msgDef && actor == g_actor && !r8);
  log(kHeader);
}
MSABI void s_sendUpdate(const void* self, const void* const* msg) {
  need(self == g_loc && *msg == g_msgDef);
  log(kSendUpdate);
}
MSABI float s_tis(const void* self) {
  need(self == g_loc);
  log(kTis);
  return g_a.tis;
}
MSABI void s_send(const void* self, const void* const* msg) {
  need(self == g_loc && *msg == g_msgDef);
  log(kSend);
}

struct PortBatch final : BeamMoveBatchAEnv {
  uint8_t cameraFlag = 0xcc;
  void BaseBatchA(float dt) override { log(kBaseA, 0, 0, dt); }
  const ledge::Entry* FinderNext() override {
    log(kAhead, 0, 0, 0.66f);
    return g_a.aheadNear ? reinterpret_cast<const ledge::Entry*>(g_aheadNear) : nullptr;
  }
  bool NextBeam(ledge::Entry* out) override {
    log(kNextBeam);
    if (g_a.nextBeam) std::memcpy(out, g_nextBeam, 0x44);
    return g_a.nextBeam;
  }
  void MoverMode(int32_t mode) override { log(kHeroMoverMode, uint32_t(mode)); }
  void CameraFlag(bool on) override { cameraFlag = on; }
  void SendGraphVars(const BeamMoveGraphVars& v) override {
    const auto var = [](uint32_t key, const void* p, uint32_t size) {
      log(kVar, uint32_t(varIndex(key)), hash(p, size), float(size));
    };
    var(0xcb86ef8f, &v.move, 12);
    var(0xb37847ee, &v.facing, 12);
    var(0x7a248ff0, &v.graphTurn, 1);
    var(0x16753237, &v.speed, 4);
    var(0x8011f4c8, &v.gait, 4);
    var(0xfaf1bd0, &v.clip, 4);
    var(0xbcb74ebf, &v.variant, 4);
    var(0x419f8944, &v.pitch, 4);
    var(0x860eb7a1, &v.turnStart, 1);
    log(kSend);
  }
};

struct PortBatchB final : BeamMoveBatchBEnv {
  double clock;
  float msgTime;
  void Look(float dt) override { log(kLook, 0, 0, dt); }
  float SinceUpdate() override { return msgTime == -1.0f ? 1e6f : float(clock - double(msgTime)); }
  float TimeInState() override {
    log(kTis);
    return g_a.tis;
  }
  void SendUpdate(const BeamMoveUpdate& u) override {
    const auto var = [](uint32_t key, const void* p) { log(kVar, uint32_t(varIndex(key)), hash(p, 4), 4.0f); };
    log(kHeader);
    var(0xe3c752bb, &u.since);
    var(0x16753237, &u.speed);
    var(0x8011f4c8, &u.gait);
    var(0xfaf1bd0, &u.clip);
    var(0xbcb74ebf, &u.variant);
    var(0x419f8944, &u.pitch);
    log(kSendUpdate);
  }
  void DriverBatch(float dt) override { log(kDriver, 0, 0, dt); }
};

struct PortLocal final : BeamLocalEnv {
  void BaseEnter() override { log(kBaseEnter); }
  void SetRef(uint64_t handle, const Vec3& extra, float t, bool flag) override {
    log(kSetRef, uint32_t(handle ^ handle >> 32), hash(&extra, 12) ^ flag, t);
  }
  uint32_t RefHandle() override {
    log(kRefHandle);
    return g_a.refHandle;
  }
  const Mat4* ActorMatrix() override { return *reinterpret_cast<const Mat4* const*>(g_actor); }
  Vec3 StickDir() override {
    Vec3 v;
    std::memcpy(&v, g_tm + 0x760, 12);
    return v;
  }
  float StickMag() override {
    float m;
    std::memcpy(&m, g_tm + 0x7d4, 4);
    return m;
  }
  void RefreshSides() override { log(kSides); }
  void EnsureBeamCollision() override { log(kEnsure); }
  void ClearCache2d8() override {
    if (g_a.has2d8) std::memset(g_c2d8 + 0x240, 0xff, 4);
  }
  void BaseExit() override { log(kBaseExit); }
  Vec3 ActorPosition() override {
    log(kPos);
    return g_a.pos;
  }
  void RegisterLookReset() override { std::abort(); }
  float GraphFloat(uint32_t) override { std::abort(); }
  void SetGraphFloat(uint32_t, float) override { std::abort(); }
  void GraphReset() override { std::abort(); }
  void BaseBatchA(float) override { std::abort(); }
  void BaseBatchB(float) override { std::abort(); }
  bool HasCombat() override { std::abort(); }
  bool Q115dd50() override { std::abort(); }
  uint32_t Cache128F68() override { std::abort(); }
  bool ProcPhase5() override { std::abort(); }
  void ProcHold(bool) override { std::abort(); }
  float CameraTurnX() override { std::abort(); }
  float CameraTurnY() override { std::abort(); }
  void AimFlag(bool) override { std::abort(); }
  float TimeInState() override { std::abort(); }
  void AimUpdate() override { std::abort(); }
  float AimYaw() override { std::abort(); }
  float AimPitch() override { std::abort(); }
  int32_t GraphInt(uint32_t) override { std::abort(); }
  uint64_t LayerInstance() override { std::abort(); }
  uint32_t InstanceClass(uint64_t) override { std::abort(); }
  void InstanceFloat(uint64_t, uint32_t, float) override { std::abort(); }
  void InstanceDone(uint64_t) override { std::abort(); }
  void CameraJumpBlend() override { std::abort(); }
  float EventTime(uint32_t) override { std::abort(); }
  float TimeInPhase() override { std::abort(); }
  bool AtTarget() override { std::abort(); }
  bool PlayImpact() override { std::abort(); }
};

struct PortLife final : BeamMoveLifeEnv {
  Vec3 MoverVelocity() override {
    log(kMoverVel, 0);
    return g_a.moverVel;
  }
  void LookupMessages() override {
    log(kLookupMsg, 0);
    log(kLookupMsg, 1);
    const void* m[2] = {g_msgs[0], g_msgs[1]};
    std::memcpy(g_loc + 0xf8, &m[0], 8);
    std::memcpy(g_loc + 0xf0, &m[1], 8);
  }
  void SendProcVars(const BeamMoveProcVars& v) override {
    const auto var = [](uint32_t key, const void* p, uint32_t size) {
      log(kVar, uint32_t(varIndex(key)), hash(p, size), float(size));
    };
    var(0x16753237, &v.speed, 4);
    var(0x8011f4c8, &v.gait, 4);
    var(0xfaf1bd0, &v.clip, 4);
    var(0xbcb74ebf, &v.variant, 4);
    var(0x5263ab89, &v.walking, 1);
    var(0x860eb7a1, &v.turnStart, 1);
    log(kProcSend);
  }
};

struct PortCamera final : BeamMoveCameraEnv {
  bool HasCamera() override { return *reinterpret_cast<void**>(g_cache + 0x108); }
  Mat4 ActorTransform() override { return actorTransform(); }
  void CameraAlign(const Vec3& side, const Vec3& tangent, const Vec3& dir) override {
    log(kAlign, hash(&side, 12), hash(&tangent, 12));
    log(kAlignDir, hash(&dir, 12));
    log(kAlignOn);
  }
  void CameraRelease() override {
    log(kRelease);
    log(kReleaseDir);
  }
};

struct PortPhases final : BeamMovePhasesEnv {
  float TimeInPhase() override {
    log(kPhaseT);
    return g_a.phaseT;
  }
  float PhaseTime() override {
    log(kPhaseSince);
    return g_a.since;
  }
  bool LayerClip(uint32_t* id) override {
    if (!g_a.layer) return false;
    *id = 77;
    return true;
  }
  bool HasCombat() override {
    log(kCombat);
    return g_a.combat;
  }
  bool CombatMode12() override {
    log(kMode12);
    return g_a.mode12;
  }
  float PhaseClock() override {
    log(kPhaseClock);
    return g_a.now;
  }
  float ClipTime() override {
    log(kClipT);
    return g_a.clipT;
  }
  bool NearEnd(float w) override {
    log(kNearEnd, 0, 0, w);
    return g_a.nearEnd;
  }
  uint32_t StopClip() override {
    log(kStopClip);
    return g_a.stopClip;
  }
  bool StanceFlag() override {
    log(kStance);
    return g_a.stance;
  }
  bool Play(uint32_t hash, int32_t variant) override {
    if (!g_a.playable) return false;
    if (variant >= 0) log(kVariant, uint32_t(variant));
    log(kStart, hash * 3 + 1);
    return g_a.starts;
  }
  Mat4 ActorTransform() override { return actorTransform(); }
  void GraphMessage() override { log(kGraphMsg); }
};

struct PortInit final : BeamMoveInitEnv {
  void BaseInit() override { log(kBaseInit); }
  Mat4 ActorTransform() override { return actorTransform(); }
  uint32_t EntityClock() override {
    log(kClock);
    return g_a.clock;
  }
  float PhaseClock() override {
    log(kPhaseClock);
    return g_a.now;
  }
};

struct PortFacing final : BeamMoveFacingEnv {
  bool PlatformTurn(uint64_t h, const Vec3& p, Quat* q) override {
    if (!g_a.platform) return false;
    log(kTurn, uint32_t(h), 0, p.x);
    *q = g_a.q;
    return true;
  }
  BeamMoveClip Clip() override {
    uint32_t flags;
    float progress;
    std::memcpy(&flags, g_asset + 4, 4);
    std::memcpy(&progress, g_asset + 0x410, 4);
    return {g_a.layer, bool((flags >> 20) & 1), progress};
  }
  void SetActorMatrix(const Mat4& m) override {
    if (*reinterpret_cast<void**>(g_actor)) log(kSetMatrix, hash(&m, sizeof m));
  }
  bool Facing(Vec3* dir, const wallrun::FacingRequest& r) override { return facingAnswer(dir, r); }
};

struct PortMotion final : BeamMoveMotionEnv {
  float TimeInPhase() override {
    log(kPhaseT);
    return g_a.phaseT;
  }
  float PhaseTime() override {
    log(kPhaseSince);
    return g_a.since;
  }
  Vec3 MoverVelocity() override {
    log(kMoverVel, 1);
    return g_a.moverVel;
  }
  Vec3 RootMotion() override {
    log(kRoot);
    return g_a.root;
  }
  float ClipTime() override {
    log(kClipT);
    return g_a.clipT;
  }
  Vec3 PlatformMotion(uint64_t h, const Vec3& p) override { return platformShift(h, p); }
  void MoveRef(ledge::Entry& e, float dist, const Vec3& dir) override {
    need(&dir == &reinterpret_cast<BeamMoveLocal*>(g_loc)->b.stickDir);
    walk(e, dist);
  }
};

struct PortEvents final : BeamMoveEventEnv {
  bool StopRange(int32_t clip, float* out) override {
    if (!g_a.comp || !g_a.asset) return false;
    log(kStop, uint32_t(clip * 3 + 1));
    *out = g_a.range;
    return true;
  }
  float EventTime(uint32_t hash) override {
    log(kEvent, hash);
    for (int i = 0; i < 4; i++)
      if (hash == kEvents[i]) return g_a.events[i];
    std::abort();
  }
};

struct PortPhase final : BeamMovePhaseEnv {
  float TimeInPhase() override {
    log(kPhaseT);
    return g_a.phaseT;
  }
  float PhaseTime() override {
    log(kPhaseSince);
    return g_a.since;
  }
};

struct PortInputs final : BeamMoveInputEnv {
  Vec3 Stick(float dz) override {
    log(kStick, 0, 0, dz);
    return dz == 0.0f ? g_a.raw : g_a.stick;
  }
  float StickMagnitude() override {
    log(kMag);
    return g_a.mag;
  }
  void ActorBlock(uint8_t out[0x40]) override { std::memcpy(out, g_block, 0x40); }
  int32_t MoverMode() override {
    log(kMover);
    return g_a.moverMode;
  }
  bool Sprint() override {
    if (!g_a.input) return false;
    log(kSprint);
    return g_a.binding && g_a.analog;
  }
  const ledge::Entry* FinderAhead() override {
    log(kAhead, 0, 0, 3.0f);
    return g_a.ahead ? reinterpret_cast<const ledge::Entry*>(g_ahead) : nullptr;
  }
  bool FinderEnd() override {
    log(kEnd);
    return g_a.end;
  }
  float CameraYawDelta() override {
    log(kYaw);
    return g_a.yaw;
  }
  float TimeInPhase() override {
    log(kPhaseT);
    return g_a.phaseT;
  }
  bool EnvironmentAllows() override {
    log(kEnv);
    return g_a.env;
  }
  float PhaseTime() override {
    log(kPhaseSince);
    return g_a.since;
  }
};

void put(uint8_t* at, const void* p) { std::memcpy(at, &p, 8); }

void randomEntry(Rng& r, uint8_t* e, const Vec3& near) {
  for (int i = 0; i < 0x44; i++) e[i] = uint8_t(r.next());
  ledge::Entry& x = *reinterpret_cast<ledge::Entry*>(e);
  x.point = {near.x + r.uni(-4, 4), near.y + r.uni(-1, 1), near.z + r.uni(-4, 4)};
  if (r.chance(3)) x.point.x = std::nanf("");
  x.tangent = dir(r);
  x.t = r.chance(10)  ? r.any(1)
        : r.chance(10) ? (r.chance(50) ? 0.99f : 0.01f)
        : r.chance(30) ? (r.chance(50) ? r.uni(0.98f, 1.0f) : r.uni(0.0f, 0.02f))
                       : r.uni(0.0f, 1.0f);
  x.flag = r.chance(50) ? 0 : r.chance(80) ? 1 : uint8_t(r.next());
}

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 1000000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x144da50, (const void*)&s_mag);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_finder);
  o.exe.patch_jump(0x107e070, (const void*)&s_config);
  o.exe.patch_jump(0x10bac40, (const void*)&s_moverMode);
  o.exe.patch_jump(0x107cb80, (const void*)&s_speedConfig);
  o.exe.patch_jump(0x29bd860, (const void*)&s_comp);
  o.exe.patch_jump(0x29bea20, (const void*)&s_comp);
  o.exe.patch_jump(0x28ce180, (const void*)&s_clipId);
  o.exe.patch_jump(0x28b6720, (const void*)&s_asset);
  o.exe.patch_jump(0x3257000, (const void*)&s_range);
  o.exe.patch_jump(0x3256ed0, (const void*)&s_event);
  o.exe.patch_jump(0x29e1050, (const void*)&s_binding);
  o.exe.patch_jump(0x29df9b0, (const void*)&s_analog);
  o.exe.patch_jump(0xf93d70, (const void*)&s_ahead);
  o.exe.patch_jump(0xfa5480, (const void*)&s_entryCtor);
  o.exe.patch_jump(0xf93c60, (const void*)&s_end);
  o.exe.patch_jump(0x3673d20, (const void*)&s_timeInPhase);
  o.exe.patch_jump(0x144ec00, (const void*)&s_env);
  o.exe.patch_jump(0x3676890, (const void*)&s_since);
  o.exe.patch_jump(0x425ee0, (const void*)&s_root);
  o.exe.patch_jump(0x28cc750, (const void*)&s_clipT);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  o.exe.patch_jump(0x3535670, (const void*)&s_platform);
  o.exe.patch_jump(0xfa54e0, (const void*)&s_moveRef);
  o.exe.patch_jump(0x35357e0, (const void*)&s_platObj);
  o.exe.patch_jump(0x28d2480, (const void*)&s_clipHandle);
  o.exe.patch_jump(0x2cf66b0, (const void*)&s_setMatrix);
  o.exe.patch_jump(0x28c8f30, (const void*)&s_facing);
  o.exe.patch_jump(0x115c720, (const void*)&s_combat);
  o.exe.patch_jump(0x115c690, (const void*)&s_mode12);
  o.exe.patch_jump(0x3676910, (const void*)&s_setPhase);
  o.exe.patch_jump(0x1218fb0, (const void*)&s_baseInit);
  o.exe.patch_jump(0x29ba730, (const void*)&s_clock);
  o.exe.patch_jump(0x28cb900, (const void*)&s_nearEnd);
  o.exe.patch_jump(0x119f3f0, (const void*)&s_proc);
  o.exe.patch_jump(0x120c230, (const void*)&s_stopClip);
  o.exe.patch_jump(0xf2f7e0, (const void*)&s_stance);
  o.exe.patch_jump(0x28dafe0, (const void*)&s_variant);
  o.exe.patch_jump(0x28d7b40, (const void*)&s_start);
  o.exe.patch_jump(0xf715e0, (const void*)&s_align);
  o.exe.patch_jump(0xf715c0, (const void*)&s_alignDir);
  o.exe.patch_jump(0xf7c1b0, (const void*)&s_alignOn);
  o.exe.patch_jump(0xf714c0, (const void*)&s_release);
  o.exe.patch_jump(0xf714b0, (const void*)&s_releaseDir);
  o.exe.patch_jump(0x1204d00, (const void*)&s_baseA);
  o.exe.patch_jump(0x1203f70, (const void*)&s_nextBeam);
  o.exe.patch_jump(0x115cb90, (const void*)&s_heroMoverMode);
  o.exe.patch_jump(0x3093b20, (const void*)&s_varIndex);
  o.exe.patch_jump(0x3505730, (const void*)&s_varSet);
  o.exe.patch_jump(0x3678bf0, (const void*)&s_send);
  for (int i = 0; i < 0x40; i++) g_varIdx[i] = uint8_t(i);
  put(g_cache + 0x128, g_big);
  const auto inputs = o.fn<MSABI void (*)(void*, float)>(0x1210620);
  const auto speedFn = o.fn<MSABI float (*)(void*, float, uint8_t)>(0x120ee00);
  const auto eventsFn = o.fn<MSABI void (*)(void*)>(0x120f500);
  const auto motionFn = o.fn<MSABI float* (*)(void*, float*, float, float*)>(0x120e520);
  const auto facingFn = o.fn<MSABI float* (*)(void*, float*)>(0x120dd90);
  const auto phasesFn = o.fn<MSABI void (*)(void*, float)>(0x120f740);
  const auto cameraFn = o.fn<MSABI void (*)(void*)>(0x120fde0);
  const auto batchAFn = o.fn<MSABI void (*)(void*, float)>(0x12101d0);
  const auto batchBFn = o.fn<MSABI void (*)(void* const*, int32_t, float)>(0x120dc70);
  o.exe.patch_jump(0x1204d70, (const void*)&s_look);
  o.exe.patch_jump(0x3678b70, (const void*)&s_baseEnter);
  o.exe.patch_jump(0xfaa0a0, (const void*)&s_setRef);
  o.exe.patch_jump(0xf952b0, (const void*)&s_refHandle);
  o.exe.patch_jump(0x1203c30, (const void*)&s_sides);
  o.exe.patch_jump(0x28a42c0, (const void*)&s_ensure);
  o.exe.patch_jump(0x1219040, (const void*)&s_baseExit);
  o.exe.patch_jump(0x29ba760, (const void*)&s_pos);
  o.exe.patch_jump(0x3505f00, (const void*)&s_lookupMsg);
  o.exe.patch_jump(0x120c410, (const void*)&s_procSend);
  g_beamCollision = o.exe.at(0xb1f12f0);
  g_msgNames[0] = o.exe.at(0x5445938);
  g_msgNames[1] = o.exe.at(0x5445950);
  g_locVt[0x98 / 8] = o.exe.at(0x1203a40);
  g_locVt[0xa0 / 8] = o.exe.at(0x120d950);
  const auto enterFn = o.fn<MSABI void (*)(void*, const void*)>(0x120cf90);
  const auto initFn = o.fn<MSABI void (*)(void*)>(0x120cdf0);
  const auto exitFn = o.fn<MSABI void (*)(void*)>(0x120d920);
  const auto procMsgFn = o.fn<MSABI void (*)(void*)>(0x120d990);
  o.exe.patch_jump(0x29ba030, (const void*)&s_driver);
  o.exe.patch_jump(0x3536d00, (const void*)&s_header);
  o.exe.patch_jump(0x3678e20, (const void*)&s_sendUpdate);
  o.exe.patch_jump(0x3673d70, (const void*)&s_tis);
  g_driverTable = o.exe.at(0xb237e90);
  double& clock = o.exe.ref<double>(0xc10e6e0);
  g_locVt[0xa8 / 8] = (void*)&s_graphMsg;
  put(g_cache + 0xd8, g_mgr);
  g_platVt[0x70 / 8] = (void*)&s_turn;
  put(g_plat, g_platVt);
  g_locVt[0xb0 / 8] = (void*)&s_stick;
  g_camVt[0x90 / 8] = (void*)&s_yaw;
  g_moverVt[0x80 / 8] = (void*)&s_moverVel;
  put(g_cam, g_camVt);
  put(g_mover, g_moverVt);
  put(g_cache + 0x50, g_graph);
  put(g_cache + 0xf8, g_mover);
  put(g_cache + 0x80, g_owner);
  put(g_cache + 0x108, g_cam);
  put(g_tm + 0x10, g_actor);
  BeamMoveLocal& L = *reinterpret_cast<BeamMoveLocal*>(g_loc);
  Rng r(1);
  long failed = 0, stops = 0, turned = 0, aheadTurns = 0, gaits[3] = {}, locked = 0, eventReads = 0, blendsDone = 0, steered = 0, graphTurns = 0, phaseTo[4] = {}, restarts = 0, aligns = 0, releases = 0, batchFetches = 0, batchCalls = 0, updates = 0, lifeSteps[3] = {}, stickDirs = 0, inits = 0;
  for (long n = 0; n < cases; n++) {
    const long before = failed;
    for (uint8_t& x : g_loc) x = uint8_t(r.next());
    put(g_loc, g_locVt);
    put(g_loc + 0x10, g_actor);
    put(g_loc + 0x110, g_tm);
    put(g_loc + 0x128, g_cache);
    put(g_loc + 0x130, g_ptrs);
    put(g_loc + 0x140, g_ref);
    L.b.stickDir = dir(r);
    L.b.stickMag = r.chance(5) ? r.any(1) : r.uni(0.0f, 1.0f);
    L.b.finderAhead = r.chance(5) ? r.any(5) : r.chance(30) ? r.uni(0.2f, 0.3f) : r.uni(0.0f, 5.0f);
    L.b.finderBehind = r.chance(5) ? r.any(5) : r.chance(30) ? r.uni(0.2f, 0.3f) : r.uni(0.0f, 5.0f);
    const Vec3 at{r.uni(-500, 500), r.uni(0, 200), r.uni(-500, 500)};
    for (uint8_t& x : g_block) x = uint8_t(r.next());
    std::memcpy(g_block + 0x30, &at, 12);
    randomEntry(r, g_ref, at);
    randomEntry(r, reinterpret_cast<uint8_t*>(&L.next), at);
    randomEntry(r, g_ahead, at);
    if (r.chance(30)) L.next.handle = reinterpret_cast<ledge::Entry*>(g_ref)->handle;
    L.phase.value = int8_t(r.chance(40) ? 3 : r.chance(50) ? 1 : int(r.next() % 6));
    L.stopTime = r.chance(10) ? r.any(1) : r.chance(30) ? -1.0f : r.uni(0.0f, 1.0f);
    L.lastDir = r.chance(50) ? Vec3{0, 0, 0} : dir(r);
    L.idleTime = r.chance(5) ? r.any(1) : r.uni(0.0f, 0.2f);
    L.turnTime = r.chance(5) ? r.any(1) : r.uni(0.0f, 0.2f);
    L.lowTime = r.uni(0.0f, 1.0f);
    L.cameraTurn = r.chance(5) ? r.any(1) : r.chance(50) ? 0.0f : r.uni(0.0f, 0.12f);
    const float cfgAngle = r.chance(10) ? r.uni(90.0f, 180.0f) : r.uni(0.0f, 90.0f);
    std::memcpy(g_cfg + 0x15c, &cfgAngle, 4);
    const float dt = r.chance(5) ? r.any(0.05f) : r.uni(0.0f, 0.05f);
    const float tmMag = r.chance(5) ? r.any(1) : r.chance(10) ? 0.02f : r.uni(0.0f, 1.0f);
    std::memcpy(g_tm + 0x7d4, &tmMag, 4);
    g_a.stick = dir(r);
    g_a.raw = dir(r);
    g_a.mag = r.chance(5) ? r.any(1) : r.chance(10) ? 0.05f : r.chance(10) ? 0.7f : r.uni(0.0f, 1.0f);
    g_a.moverMode = r.chance(50) ? 1 : int32_t(r.next() % 4);
    g_a.input = r.chance(80);
    g_a.binding = r.chance(80);
    g_a.analog = r.chance(50);
    g_a.ahead = r.chance(70);
    g_a.end = r.chance(50);
    g_a.env = r.chance(80);
    g_a.yaw = r.chance(5) ? r.any(3) : r.chance(5) ? (r.chance(50) ? 0.785398f : -0.785398f) : r.uni(-1.5f, 1.5f);
    g_a.phaseT = r.chance(5) ? r.any(1) : r.uni(0.0f, 1.0f);
    g_a.since = r.chance(5) ? r.any(1) : r.uni(0.0f, 0.3f);
    put(g_ptrs + 0x50, g_a.input ? g_input : nullptr);
    put(g_input, g_input);
    put(g_actor, r.chance(90) ? g_block : nullptr);
    const bool nullBlock = !*reinterpret_cast<void**>(g_actor);
    if (nullBlock) std::memcpy(g_block, o.exe.at(0xa019980), 0x40);

    uint8_t start[0x2b0];
    std::memcpy(start, g_loc, sizeof start);
    g_log.clear();
    inputs(g_loc, dt);
    const std::vector<Call> exeLog = g_log;
    uint8_t exeLoc[0x2b0];
    std::memcpy(exeLoc, g_loc, sizeof exeLoc);

    std::memcpy(g_loc, start, sizeof start);
    float angle;
    std::memcpy(&angle, g_cfg + 0x15c, 4);
    g_log.clear();
    PortInputs pi;
    BeamMoveInputs(L, dt, angle, tmMag, pi);
    if (g_log != exeLog || std::memcmp(exeLoc, g_loc, sizeof exeLoc)) {
      if (failed++ < 5) {
        std::fprintf(stderr, "case %ld: %zu vs %zu calls;", n, exeLog.size(), g_log.size());
        for (size_t i = 0; i < sizeof exeLoc; i++)
          if (exeLoc[i] != g_loc[i]) std::fprintf(stderr, " +0x%zx %02x/%02x", i, exeLoc[i], g_loc[i]);
        std::fprintf(stderr, "\n");
      }
    }
    stops += (L.f2ae >> 4) & 1;
    turned += (L.f2ad >> 6) & 1;
    aheadTurns += (L.f2ac >> 5) & 1;
    // ---- clip events
    for (uint8_t& x : g_loc) x = uint8_t(r.next());
    put(g_loc + 0x10, g_actor);
    {
      const uint16_t list = r.chance(50) ? 0 : 1;
      std::memcpy(g_actor + 0x88, &list, 2);
    }
    L.phase.value = int8_t(r.next() % 5);
    L.clip = int32_t(r.next() % 1000);
    float* ev[5] = {&L.stopTime, &L.event1ec, &L.event1f0, &L.startTime, &L.event1f8};
    for (float* e : ev) *e = r.chance(50) ? -1.0f : r.chance(5) ? r.any(1) : r.uni(0.0f, 1.0f);
    g_a.comp = r.chance(80);
    g_a.asset = r.chance(80);
    g_a.range = r.chance(5) ? r.any(1) : r.chance(10) ? -1.0f : r.uni(0.0f, 1.0f);
    for (float& e : g_a.events)
      e = r.chance(5) ? r.any(1) : r.chance(10) ? -1.0f : r.chance(5) ? -1e-4f : r.uni(0.0f, 1.0f);
    std::memcpy(start, g_loc, sizeof start);
    g_log.clear();
    eventsFn(g_loc);
    const std::vector<Call> exeEventLog = g_log;
    std::memcpy(exeLoc, g_loc, sizeof exeLoc);
    std::memcpy(g_loc, start, sizeof start);
    g_log.clear();
    PortEvents pe;
    BeamMoveEvents(L, pe);
    if (g_log != exeEventLog || std::memcmp(exeLoc, g_loc, sizeof exeLoc)) {
      if (failed++ < 5) {
        std::fprintf(stderr, "case %ld: events, %zu vs %zu calls;", n, exeEventLog.size(), g_log.size());
        for (size_t i = 0; i < sizeof exeLoc; i++)
          if (exeLoc[i] != g_loc[i]) std::fprintf(stderr, " +0x%zx %02x/%02x", i, exeLoc[i], g_loc[i]);
        std::fprintf(stderr, "\n");
      }
    }
    eventReads += long(g_log.size());
    // ---- gait and speed
    for (uint8_t& x : g_loc) x = uint8_t(r.next());
    put(g_loc, g_locVt);
    put(g_loc + 0x128, g_cache);
    L.b.stickMag = r.chance(5) ? r.any(1) : r.chance(10) ? 0.0f : r.chance(10) ? 1.0f : r.uni(0.0f, 1.0f);
    L.moverMode = int32_t(r.next() % 6);
    L.turnTime = r.chance(60) ? 0.0f : r.chance(10) ? r.any(1) : r.uni(0.0f, 0.2f);
    L.phase.value = int8_t(r.next() % 5);
    L.event1f8 = r.chance(5) ? r.any(1) : r.uni(0.0f, 1.0f);
    const int32_t gaitPick[7] = {0x17, 0x18, 0x19, -1, 0x16, 0x1a, int32_t(r.next())};
    L.gait = gaitPick[r.next() % 7];
    L.gaitTime = r.chance(5) ? r.any(1) : r.chance(5) ? 0.2f : r.uni(0.0f, 0.4f);
    L.slowTime = r.chance(5) ? r.any(1) : r.uni(0.0f, 0.4f);
    float sc[9];
    sc[0] = r.chance(5) ? r.any(1) : r.chance(5) ? 0.0f : r.chance(5) ? 1.0f : r.uni(0.2f, 0.9f);
    for (int i = 1; i < 9; i++) sc[i] = r.chance(3) ? r.any(10) : r.uni(0.5f, 10.0f);
    std::memcpy(g_speedCfg + 0x20, sc, sizeof sc);
    g_a.phaseT = r.chance(5) ? r.any(1) : r.uni(0.0f, 1.0f);
    g_a.since = r.chance(5) ? r.any(1) : r.chance(5) ? 0.15f : r.uni(0.0f, 0.3f);
    const float sdt = r.chance(5) ? r.any(0.05f) : r.uni(0.0f, 0.05f);
    const bool reset = r.chance(10);
    std::memcpy(start, g_loc, sizeof start);
    g_log.clear();
    const float es = speedFn(g_loc, sdt, reset);
    const std::vector<Call> exeSpeedLog = g_log;
    std::memcpy(exeLoc, g_loc, sizeof exeLoc);
    std::memcpy(g_loc, start, sizeof start);
    g_log.clear();
    PortPhase pp;
    BeamMoveSpeeds speeds;
    std::memcpy(&speeds, sc, sizeof speeds);
    const float ps = BeamMoveSpeed(L, sdt, reset, speeds, pp);
    if (std::memcmp(&es, &ps, 4) || g_log != exeSpeedLog || std::memcmp(exeLoc, g_loc, sizeof exeLoc)) {
      if (failed++ < 5) {
        std::fprintf(stderr, "case %ld: gait %x mag %g speed %g vs %g, %zu vs %zu calls;", n, L.gait, L.b.stickMag,
                     es, ps, exeSpeedLog.size(), g_log.size());
        for (size_t i = 0; i < sizeof exeLoc; i++)
          if (exeLoc[i] != g_loc[i]) std::fprintf(stderr, " +0x%zx %02x/%02x", i, exeLoc[i], g_loc[i]);
        std::fprintf(stderr, "\n");
      }
    }
    if (L.gait >= 0x17 && L.gait <= 0x19) gaits[L.gait - 0x17]++;
    locked += (L.f2ad >> 1) & 1;
    // ---- motion
    for (uint8_t& x : g_loc) x = uint8_t(r.next());
    put(g_loc, g_locVt);
    put(g_loc + 0x128, g_cache);
    put(g_loc + 0x140, g_ref);
    {
      const Vec3 mat{r.uni(-500, 500), r.uni(0, 200), r.uni(-500, 500)};
      std::memcpy(L.b.actorBlock + 0x30, &mat, 12);
      randomEntry(r, g_ref, mat);
      randomEntry(r, reinterpret_cast<uint8_t*>(&L.next), mat);
      if (r.chance(30)) {
        ledge::Entry& n = L.next;
        const ledge::Entry& e = *reinterpret_cast<ledge::Entry*>(g_ref);
        n.point = {e.point.x + r.uni(-0.05f, 0.05f), e.point.y + r.uni(-0.05f, 0.05f), e.point.z + r.uni(-0.05f, 0.05f)};
        if (r.chance(10)) n.point = e.point;
        if (r.chance(20)) n.point.x = e.point.x;
        n.handle = e.handle;
      }
      if (r.chance(3)) L.next.point.y = r.chance(50) ? std::nanf("") : -std::nanf("");
      if (r.chance(3)) L.next.point.z = r.chance(50) ? std::nanf("") : -std::nanf("");
    }
    L.b.stickDir = dir(r);
    L.b.stickMag = r.chance(5) ? r.any(1) : r.uni(0.0f, 1.0f);
    L.b.finderAhead = r.chance(5) ? r.any(5) : r.chance(30) ? r.uni(0.2f, 0.3f) : r.uni(0.0f, 5.0f);
    L.b.finderBehind = r.chance(5) ? r.any(5) : r.chance(30) ? r.uni(0.2f, 0.3f) : r.uni(0.0f, 5.0f);
    L.moverMode = int32_t(r.next() % 6);
    L.turnTime = r.chance(60) ? 0.0f : r.uni(0.0f, 0.2f);
    L.phase.value = int8_t(r.chance(40) ? 1 : r.chance(50) ? 3 : int(r.next() % 5));
    L.event1f8 = r.uni(0.0f, 1.0f);
    L.event1ec = r.chance(5) ? r.any(1) : r.uni(0.0f, 1.0f);
    L.gait = gaitPick[r.next() % 4];
    L.gaitTime = r.uni(0.0f, 0.4f);
    L.slowTime = r.uni(0.0f, 0.4f);
    L.offset = {r.chance(5) ? r.any(2) : r.uni(-2, 2),
                r.chance(5) ? r.any(2) : r.chance(10) ? 1e-4f : r.chance(30) ? r.uni(-1, 0) : r.uni(0, 2),
                r.chance(5) ? r.any(2) : r.uni(-2, 2)};
    L.offsetVy = r.chance(5) ? r.any(10) : r.uni(-10, 1);
    L.accel = r.chance(5) ? r.any(10) : r.uni(0, 12);
    L.rootScale = r.chance(5) ? r.any(2) : r.uni(0, 2);
    L.nextBlend = r.chance(5) ? r.any(1) : r.chance(5) ? 0.999f : r.chance(30) ? r.uni(0.99f, 1.0f) : r.uni(0, 1);
    L.f294 = r.chance(5) ? r.any(1) : r.chance(10) ? 0.05f : r.uni(0, 0.1f);
    L.lastDir = dir(r);
    for (int i = 0; i < 9; i++) sc[i] = r.chance(3) ? r.any(10) : r.uni(0.5f, 10.0f);
    sc[0] = r.uni(0.2f, 0.9f);
    std::memcpy(g_speedCfg + 0x20, sc, sizeof sc);
    std::memcpy(&speeds, sc, sizeof speeds);
    g_a.phaseT = r.uni(0.0f, 1.0f);
    g_a.since = r.uni(0.0f, 0.3f);
    g_a.moverVel = r.chance(5) ? dir(r) : Vec3{r.uni(-10, 10), r.uni(-3, 3), r.uni(-10, 10)};
    g_a.root = r.chance(5) ? dir(r) : r.chance(10) ? Vec3{0, 0, 0} : Vec3{r.uni(-0.3f, 0.3f), r.uni(-0.1f, 0.1f), r.uni(-0.3f, 0.3f)};
    g_a.clipT = r.chance(5) ? r.any(1) : r.uni(0.0f, 1.0f);
    g_a.shift = r.chance(50) ? Vec3{0, 0, 0} : Vec3{r.uni(-0.1f, 0.1f), r.uni(-0.1f, 0.1f), r.uni(-0.1f, 0.1f)};
    const float mdt = r.chance(5) ? r.any(0.05f) : r.chance(5) ? 1e-4f : r.chance(5) ? 0.0f : r.uni(0.0f, 0.05f);
    uint8_t startRef[0x44], exeRef[0x44];
    std::memcpy(start, g_loc, sizeof start);
    std::memcpy(startRef, g_ref, sizeof startRef);
    g_log.clear();
    Vec3 eOut, eDisp;
    motionFn(g_loc, &eOut.x, mdt, &eDisp.x);
    const std::vector<Call> exeMotionLog = g_log;
    std::memcpy(exeLoc, g_loc, sizeof exeLoc);
    std::memcpy(exeRef, g_ref, sizeof exeRef);
    std::memcpy(g_loc, start, sizeof start);
    std::memcpy(g_ref, startRef, sizeof startRef);
    g_log.clear();
    PortMotion pm;
    Vec3 pDisp;
    const Vec3 pOut = BeamMoveMotion(L, mdt, speeds, pm, &pDisp);
    if (std::memcmp(&eOut, &pOut, 12) || std::memcmp(&eDisp, &pDisp, 12) || g_log != exeMotionLog ||
        std::memcmp(exeLoc, g_loc, sizeof exeLoc) || std::memcmp(exeRef, g_ref, sizeof exeRef)) {
      if (failed++ < 5) {
        std::fprintf(stderr, "case %ld: motion phase %d out %g %g %g vs %g %g %g, disp %g %g %g vs %g %g %g, %zu vs %zu calls;",
                     n, L.phase.value, eOut.x, eOut.y, eOut.z, pOut.x, pOut.y, pOut.z, eDisp.x, eDisp.y, eDisp.z,
                     pDisp.x, pDisp.y, pDisp.z, exeMotionLog.size(), g_log.size());
        for (size_t i = 0; i < sizeof exeLoc; i++)
          if (exeLoc[i] != g_loc[i]) std::fprintf(stderr, " +0x%zx %02x/%02x", i, exeLoc[i], g_loc[i]);
        for (size_t i = 0; i < sizeof exeRef; i++)
          if (exeRef[i] != g_ref[i]) std::fprintf(stderr, " ref+0x%zx", i);
        std::fprintf(stderr, "\n");
      }
    }
    if (std::memcmp(start + 0x2ac, g_loc + 0x2ac, 1) && !(L.f2ac & 0x10)) blendsDone++;
    // ---- facing
    for (uint8_t& x : g_loc) x = uint8_t(r.next());
    put(g_loc, g_locVt);
    put(g_loc + 0x10, g_actor);
    put(g_loc + 0x128, g_cache);
    put(g_loc + 0x140, g_ref);
    {
      float rows[16];
      for (float& v : rows) v = r.chance(2) ? r.any(1) : r.uni(-1, 1);
      const Vec3 f = dir(r);
      const Vec3 pos{r.uni(-500, 500), r.uni(0, 200), r.uni(-500, 500)};
      std::memcpy(rows + 8, &f, 12);
      std::memcpy(rows + 12, &pos, 12);
      std::memcpy(L.b.actorBlock, rows, sizeof rows);
      randomEntry(r, g_ref, pos);
      randomEntry(r, reinterpret_cast<uint8_t*>(&L.next), pos);
      const Vec3 t = reinterpret_cast<ledge::Entry*>(g_ref)->tangent;
      L.startFacing = r.chance(20) ? Norm({-t.x, 0.0f, -t.z}) : r.chance(10) ? Norm({t.x, 0.0f, t.z}) : dir(r);
    }
    L.phase.value = int8_t(r.chance(30) ? 2 : r.chance(50) ? 1 : int(r.next() % 6));
    L.nextBlend = r.chance(5) ? r.any(1) : r.uni(0, 1);
    L.graphFacing = dir(r);
    g_a.platform = r.chance(30);
    {
      const Vec3 a = unit(r);
      const float h = r.uni(-3.2f, 3.2f);
      g_a.q = r.chance(5) ? Quat{r.any(1), r.any(1), r.any(1), r.any(1)}
                          : Quat{a.x * std::sin(h), a.y * std::sin(h), a.z * std::sin(h), std::cos(h)};
    }
    g_a.layer = r.chance(80);
    {
      const uint32_t flags = uint32_t(r.next()) & (r.chance(50) ? ~0u : ~(1u << 20));
      const float progress = r.chance(5) ? r.any(1) : r.chance(5) ? 0.6f : r.uni(0, 1);
      std::memcpy(g_asset + 4, &flags, 4);
      std::memcpy(g_asset + 0x410, &progress, 4);
    }
    g_a.turned = r.chance(50);
    g_a.writes = r.chance(70);
    g_a.facing = dir(r);
    put(g_actor, r.chance(80) ? g_block : nullptr);
    std::memcpy(start, g_loc, sizeof start);
    g_log.clear();
    Vec3 eFacing;
    facingFn(g_loc, &eFacing.x);
    const std::vector<Call> exeFacingLog = g_log;
    std::memcpy(exeLoc, g_loc, sizeof exeLoc);
    std::memcpy(g_loc, start, sizeof start);
    g_log.clear();
    PortFacing pf;
    const Vec3 pFacing = BeamMoveFacing(L, pf);
    if (std::memcmp(&eFacing, &pFacing, 12) || g_log != exeFacingLog || std::memcmp(exeLoc, g_loc, sizeof exeLoc)) {
      if (failed++ < 5) {
        std::fprintf(stderr, "case %ld: facing phase %d %g %g %g vs %g %g %g, %zu vs %zu calls;", n, L.phase.value,
                     eFacing.x, eFacing.y, eFacing.z, pFacing.x, pFacing.y, pFacing.z, exeFacingLog.size(),
                     g_log.size());
        for (size_t i = 0; i < std::min(exeFacingLog.size(), g_log.size()); i++)
          if (!(exeFacingLog[i] == g_log[i])) std::fprintf(stderr, " call %zu id %d/%d", i, exeFacingLog[i].id, g_log[i].id);
        for (size_t i = 0; i < sizeof exeLoc; i++)
          if (exeLoc[i] != g_loc[i]) std::fprintf(stderr, " +0x%zx %02x/%02x", i, exeLoc[i], g_loc[i]);
        std::fprintf(stderr, "\n");
      }
    }
    for (const Call& c : g_log) steered += c.id == kSetMatrix;
    graphTurns += (L.f2ad >> 7) & 1;
    // ---- clip phases
    for (uint8_t& x : g_loc) x = uint8_t(r.next());
    put(g_loc, g_locVt);
    put(g_loc + 0x10, g_actor);
    put(g_loc + 0x110, g_tm);
    put(g_loc + 0x128, g_cache);
    put(g_loc + 0x140, g_ref);
    {
      float rows[16];
      for (float& v : rows) v = r.chance(2) ? r.any(1) : r.uni(-1, 1);
      const Vec3 f = r.chance(70) ? Vec3{r.uni(-1, 1), r.uni(-0.2f, 0.2f), r.uni(-1, 1)} : dir(r);
      std::memcpy(rows + 8, &f, 12);
      std::memcpy(L.b.actorBlock, rows, sizeof rows);
      std::memcpy(g_block, rows, sizeof rows);
      if (r.chance(30)) {
        const float x = r.uni(-1, 1);
        std::memcpy(g_block + 0x20, &x, 4);
      }
      randomEntry(r, g_ref, Vec3{0, 0, 0});
      if (r.chance(5)) {
        const float one[3] = {1.0f, 0.0f, 0.0f};
        std::memcpy(L.b.actorBlock + 0x20, one, 12);
        reinterpret_cast<ledge::Entry*>(g_ref)->tangent = {0.7f, r.uni(-1, 1), 0.71414286f};
      }
    }
    L.phase.value = int8_t(r.chance(95) ? int(r.next() % 4) : int(r.next() % 8));
    L.anim = r.chance(50) ? 0 : uint32_t(r.next());
    L.stopTime = r.chance(5) ? r.any(1) : r.uni(0, 1);
    L.startTime = r.chance(5) ? r.any(1) : r.uni(0, 1);
    L.event1f8 = r.chance(5) ? r.any(1) : r.uni(0, 1);
    L.turnTime = r.chance(60) ? 0.0f : r.uni(0.0f, 0.2f);
    L.gait = gaitPick[r.next() % 4];
    L.b.stickMag = r.uni(0.0f, 1.0f);
    L.moverMode = int32_t(r.next() % 6);
    for (int i = 0; i < 9; i++) sc[i] = r.chance(3) ? r.any(10) : r.uni(0.5f, 10.0f);
    sc[0] = r.uni(0.2f, 0.9f);
    std::memcpy(g_speedCfg + 0x20, sc, sizeof sc);
    std::memcpy(&speeds, sc, sizeof speeds);
    g_a.phaseT = r.uni(0.0f, 1.0f);
    g_a.since = r.uni(0.0f, 0.3f);
    g_a.layer = r.chance(70);
    g_a.asset = r.chance(80);
    g_a.playable = g_a.asset;
    g_a.starts = r.chance(80);
    g_a.combat = r.chance(20);
    g_a.mode12 = r.chance(30);
    g_a.nearEnd = r.chance(20);
    g_a.stance = r.chance(50);
    g_a.stopClip = r.chance(30) ? 0 : uint32_t(r.next());
    g_a.clipT = r.chance(5) ? r.any(1) : r.chance(5) ? L.startTime : r.chance(5) ? L.stopTime : r.uni(0, 1);
    g_a.now = r.uni(0, 1000);
    put(g_actor, r.chance(80) ? g_block : nullptr);
    std::memcpy(start, g_loc, sizeof start);
    g_log.clear();
    g_sets.clear();
    phasesFn(g_loc, 0.016f);
    const std::vector<Call> exePhaseLog = g_log;
    std::memcpy(exeLoc, g_loc, sizeof exeLoc);
    std::memcpy(g_loc, start, sizeof start);
    g_log.clear();
    PortPhases pph;
    BeamMovePhases(L, speeds, pph);
    if (g_log != exePhaseLog || std::memcmp(exeLoc, g_loc, sizeof exeLoc)) {
      if (failed++ < 5) {
        std::fprintf(stderr, "case %ld: phases from %d, %zu vs %zu calls;", n, int8_t(start[0x1c8]), exePhaseLog.size(),
                     g_log.size());
        for (size_t i = 0; i < std::min(exePhaseLog.size(), g_log.size()); i++)
          if (!(exePhaseLog[i] == g_log[i])) {
            std::fprintf(stderr, " call %zu id %d/%d a %x/%x", i, exePhaseLog[i].id, g_log[i].id, exePhaseLog[i].a,
                         g_log[i].a);
            break;
          }
        for (size_t i = 0; i < sizeof exeLoc; i++)
          if (exeLoc[i] != g_loc[i]) std::fprintf(stderr, " +0x%zx %02x/%02x", i, exeLoc[i], g_loc[i]);
        std::fprintf(stderr, "\n");
      }
    }
    for (uint8_t v : g_sets)
      if (v < 4) phaseTo[v]++;
    restarts += g_sets.size() > 1;
    // ---- camera alignment
    for (uint8_t& x : g_loc) x = uint8_t(r.next());
    put(g_loc, g_locVt);
    put(g_loc + 0x10, g_actor);
    put(g_loc + 0x128, g_cache);
    put(g_loc + 0x140, g_ref);
    {
      float rows[16];
      for (float& v : rows) v = r.chance(2) ? r.any(1) : r.uni(-1, 1);
      const Vec3 f = dir(r);
      std::memcpy(rows + 8, &f, 12);
      std::memcpy(g_block, rows, sizeof rows);
      randomEntry(r, g_ref, Vec3{0, 0, 0});
      randomEntry(r, reinterpret_cast<uint8_t*>(&L.next), Vec3{0, 0, 0});
      ledge::Entry& e = r.chance(50) ? *reinterpret_cast<ledge::Entry*>(g_ref) : L.next;
      if (r.chance(30)) e.tangent = r.chance(50) ? f : Vec3{-f.x, r.uni(-1, 1), -f.z};
      if (r.chance(50)) L.next.handle = reinterpret_cast<ledge::Entry*>(g_ref)->handle;
    }
    put(g_actor, r.chance(80) ? g_block : nullptr);
    put(g_cache + 0x108, r.chance(90) ? g_cam : nullptr);
    std::memcpy(start, g_loc, sizeof start);
    g_log.clear();
    cameraFn(g_loc);
    const std::vector<Call> exeCameraLog = g_log;
    std::memcpy(exeLoc, g_loc, sizeof exeLoc);
    std::memcpy(g_loc, start, sizeof start);
    g_log.clear();
    PortCamera pc;
    BeamMoveCamera(L, pc);
    if (g_log != exeCameraLog || std::memcmp(exeLoc, g_loc, sizeof exeLoc)) {
      if (failed++ < 5) {
        std::fprintf(stderr, "case %ld: camera, %zu vs %zu calls;", n, exeCameraLog.size(), g_log.size());
        for (size_t i = 0; i < sizeof exeLoc; i++)
          if (exeLoc[i] != g_loc[i]) std::fprintf(stderr, " +0x%zx %02x/%02x", i, exeLoc[i], g_loc[i]);
        std::fprintf(stderr, "\n");
      }
    }
    for (const Call& c : g_log) aligns += c.id == kAlignOn, releases += c.id == kRelease;
    put(g_cache + 0x108, g_cam);
    // ---- batch A
    for (uint8_t& x : g_loc) x = uint8_t(r.next());
    put(g_loc, g_locVt);
    put(g_loc + 0x10, g_actor);
    put(g_loc + 0x110, g_tm);
    put(g_loc + 0x128, g_cache);
    put(g_loc + 0x130, g_ptrs);
    put(g_loc + 0x140, g_ref);
    put(g_loc + 0xf8, g_msgDef);
    {
      const Vec3 at{r.uni(-500, 500), r.uni(0, 200), r.uni(-500, 500)};
      float rows[16];
      for (float& v : rows) v = r.uni(-1, 1);
      const Vec3 f = dir(r);
      std::memcpy(rows + 8, &f, 12);
      std::memcpy(rows + 12, &at, 12);
      std::memcpy(g_block, rows, sizeof rows);
      std::memcpy(L.b.actorBlock, rows, sizeof rows);
      randomEntry(r, g_ref, at);
      randomEntry(r, reinterpret_cast<uint8_t*>(&L.next), at);
      randomEntry(r, g_ahead, at);
      randomEntry(r, g_aheadNear, at);
      randomEntry(r, g_nextBeam, at);
      if (r.chance(30)) L.next.handle = reinterpret_cast<ledge::Entry*>(g_ref)->handle;
      const uint16_t list = r.chance(50) ? 0 : 1;
      std::memcpy(g_actor + 0x88, &list, 2);
    }
    L.b.stickDir = dir(r);
    L.b.stickMag = r.chance(5) ? r.any(1) : r.uni(0.0f, 1.0f);
    L.b.finderAhead = r.chance(30) ? r.uni(0.2f, 0.3f) : r.uni(0.0f, 5.0f);
    L.b.finderBehind = r.chance(30) ? r.uni(0.2f, 0.3f) : r.uni(0.0f, 5.0f);
    L.phase.value = int8_t(r.next() % 4);
    L.anim = r.chance(50) ? 0 : uint32_t(r.next());
    L.clip = int32_t(r.next() % 1000);
    L.variant = r.chance(50) ? 0 : int32_t(r.next() % 5);
    {
      float* ev[5] = {&L.stopTime, &L.event1ec, &L.event1f0, &L.startTime, &L.event1f8};
      for (float* e : ev) *e = r.chance(30) ? -1.0f : r.uni(0.0f, 1.0f);
    }
    L.gait = gaitPick[r.next() % 4];
    L.gaitTime = r.uni(0.0f, 0.4f);
    L.slowTime = r.uni(0.0f, 0.4f);
    L.moverMode = int32_t(r.next() % 6);
    L.turnTime = r.chance(60) ? 0.0f : r.uni(0.0f, 0.2f);
    L.idleTime = r.uni(0.0f, 0.2f);
    L.lowTime = r.uni(0.0f, 1.0f);
    L.cameraTurn = r.chance(50) ? 0.0f : r.uni(0.0f, 0.12f);
    L.offset = {r.uni(-2, 2), r.chance(30) ? r.uni(-1, 0) : r.uni(0, 2), r.uni(-2, 2)};
    L.offsetVy = r.uni(-10, 1);
    L.accel = r.uni(0, 12);
    L.rootScale = r.uni(0, 2);
    L.nextBlend = r.chance(30) ? r.uni(0.99f, 1.0f) : r.uni(0, 1);
    L.f294 = r.uni(0, 0.1f);
    L.lastDir = r.chance(50) ? Vec3{0, 0, 0} : dir(r);
    L.startFacing = dir(r);
    L.graphFacing = dir(r);
    for (int i = 0; i < 9; i++) sc[i] = r.uni(0.5f, 10.0f);
    sc[0] = r.uni(0.2f, 0.9f);
    std::memcpy(g_speedCfg + 0x20, sc, sizeof sc);
    std::memcpy(&speeds, sc, sizeof speeds);
    {
      const float cfgAngle = r.chance(10) ? r.uni(90.0f, 180.0f) : r.uni(0.0f, 90.0f);
      std::memcpy(g_cfg + 0x15c, &cfgAngle, 4);
    }
    const float bdt = r.chance(5) ? 0.0f : r.uni(0.001f, 0.05f);
    const float btm = r.chance(10) ? 0.02f : r.uni(0.0f, 1.0f);
    std::memcpy(g_tm + 0x7d4, &btm, 4);
    g_a.stick = dir(r);
    g_a.raw = dir(r);
    g_a.mag = r.uni(0.0f, 1.0f);
    g_a.moverMode = r.chance(50) ? 1 : int32_t(r.next() % 4);
    g_a.input = r.chance(80);
    g_a.binding = r.chance(80);
    g_a.analog = r.chance(50);
    g_a.ahead = r.chance(50);
    g_a.aheadNear = r.chance(40);
    g_a.nextBeam = r.chance(50);
    g_a.end = r.chance(50);
    g_a.env = r.chance(80);
    g_a.yaw = r.uni(-1.5f, 1.5f);
    g_a.phaseT = r.uni(0.0f, 1.2f);
    g_a.since = r.uni(0.0f, 0.5f);
    g_a.comp = r.chance(80);
    g_a.asset = r.chance(80);
    g_a.range = r.uni(0.0f, 1.0f);
    for (float& e : g_a.events) e = r.chance(10) ? -1.0f : r.uni(0.0f, 1.0f);
    g_a.moverVel = {r.uni(-10, 10), r.uni(-3, 3), r.uni(-10, 10)};
    g_a.root = {r.uni(-0.3f, 0.3f), r.uni(-0.1f, 0.1f), r.uni(-0.3f, 0.3f)};
    g_a.clipT = r.uni(0.0f, 1.0f);
    g_a.shift = r.chance(50) ? Vec3{0, 0, 0} : Vec3{r.uni(-0.1f, 0.1f), r.uni(-0.1f, 0.1f), r.uni(-0.1f, 0.1f)};
    g_a.platform = r.chance(30);
    g_a.q = {0.0f, std::sin(0.1f), 0.0f, std::cos(0.1f)};
    g_a.layer = r.chance(70);
    g_a.playable = g_a.asset;
    g_a.starts = r.chance(80);
    g_a.combat = r.chance(20);
    g_a.mode12 = r.chance(30);
    g_a.nearEnd = r.chance(20);
    g_a.stance = r.chance(50);
    g_a.stopClip = r.chance(30) ? 0 : uint32_t(r.next());
    g_a.now = r.uni(0, 1000);
    g_a.turned = r.chance(50);
    g_a.writes = r.chance(70);
    g_a.facing = dir(r);
    {
      const uint32_t flags = uint32_t(r.next());
      const float progress = r.uni(0, 1);
      std::memcpy(g_asset + 4, &flags, 4);
      std::memcpy(g_asset + 0x410, &progress, 4);
    }
    put(g_ptrs + 0x50, g_a.input ? g_input : nullptr);
    put(g_actor, r.chance(90) ? g_block : nullptr);
    if (!*reinterpret_cast<void**>(g_actor)) std::memcpy(g_block, o.exe.at(0xa019980), 0x40);

    std::memcpy(start, g_loc, sizeof start);
    std::memcpy(startRef, g_ref, sizeof startRef);
    g_big[0xc9a6] = 0xcc;
    g_log.clear();
    batchAFn(g_loc, bdt);
    const std::vector<Call> exeBatchLog = g_log;
    const uint8_t exeFlag = g_big[0xc9a6];
    std::memcpy(exeLoc, g_loc, sizeof exeLoc);
    std::memcpy(exeRef, g_ref, sizeof exeRef);
    std::memcpy(g_loc, start, sizeof start);
    std::memcpy(g_ref, startRef, sizeof startRef);
    g_log.clear();
    {
      PortBatch pb;
      PortEvents pe2;
      PortInputs pi2;
      PortMotion pm2;
      PortFacing pf2;
      PortPhases pp2;
      PortCamera pc2;
      float angle;
      std::memcpy(&angle, g_cfg + 0x15c, 4);
      BeamMoveBatchA(L, bdt, angle, btm, speeds, {pb, pe2, pi2, pm2, pf2, pp2, pc2});
      if (g_log != exeBatchLog || exeFlag != pb.cameraFlag || std::memcmp(exeLoc, g_loc, sizeof exeLoc) ||
          std::memcmp(exeRef, g_ref, sizeof exeRef)) {
        if (failed++ < 5) {
          std::fprintf(stderr, "case %ld: batch A from phase %d, %zu vs %zu calls, flag %d/%d;", n,
                       int8_t(start[0x1c8]), exeBatchLog.size(), g_log.size(), exeFlag, pb.cameraFlag);
          for (size_t i = 0; i < std::min(exeBatchLog.size(), g_log.size()); i++)
            if (!(exeBatchLog[i] == g_log[i])) {
              std::fprintf(stderr, " call %zu id %d/%d a %x/%x b %x/%x", i, exeBatchLog[i].id, g_log[i].id,
                           exeBatchLog[i].a, g_log[i].a, exeBatchLog[i].b, g_log[i].b);
              break;
            }
          for (size_t i = 0; i < sizeof exeLoc; i++)
            if (exeLoc[i] != g_loc[i]) std::fprintf(stderr, " +0x%zx %02x/%02x", i, exeLoc[i], g_loc[i]);
          std::fprintf(stderr, "\n");
        }
      }
    }
    batchFetches += !(start[0x2ac] & 0x10) && (L.f2ac & 0x10);
    batchCalls += long(g_log.size());
    // ---- OnEnter, OnExit, vf21
    for (int step = 0; step < 3; step++) {
      std::memcpy(g_loc, start, sizeof start);
      std::memcpy(g_ref, startRef, sizeof startRef);
      if (r.chance(10)) {
        static const float kT[] = {0.03f, 0.97f, 0.5f};
        reinterpret_cast<ledge::Entry*>(g_ref)->t = kT[r.next() % 3];
      }
      std::memcpy(startRef, g_ref, sizeof startRef);
      for (uint8_t& x : g_req) x = uint8_t(r.next());
      for (int at = 0x40; at < 0x44; at++) g_req[at] = r.chance(50) ? 0 : r.chance(80) ? 1 : uint8_t(r.next());
      {
        const Vec3 T = reinterpret_cast<const ledge::Entry*>(g_ref)->tangent;
        const float k = r.chance(50) ? 1.0f : -1.0f;
        const Vec3 d = dir(r);
        const Vec3 stick = r.chance(50) ? d : Vec3{T.x * k + d.x * 0.3f, T.y * k, T.z * k + d.z * 0.3f};
        std::memcpy(g_tm + 0x760, &stick, 12);
      }
      g_a.refHandle = uint32_t(r.next());
      g_a.pos = {r.uni(-500, 500), r.uni(0, 200), r.uni(-500, 500)};
      g_a.moverVel.y = r.chance(10) ? -4.0f : r.chance(3) ? std::nanf("") : r.uni(-10.0f, 5.0f);
      g_a.has2d8 = r.chance(70);
      put(g_cache + 0x2d8, g_a.has2d8 ? g_c2d8 : nullptr);
      std::memset(g_c2d8, 0, sizeof g_c2d8);
      g_log.clear();
      if (step == 0) enterFn(g_loc, g_req);
      else if (step == 1) exitFn(g_loc);
      else procMsgFn(g_loc);
      const std::vector<Call> exeLog = g_log;
      uint8_t exe2d8[4];
      std::memcpy(exe2d8, g_c2d8 + 0x240, 4);
      std::memcpy(exeLoc, g_loc, sizeof exeLoc);
      std::memcpy(exeRef, g_ref, sizeof exeRef);
      std::memcpy(g_loc, start, sizeof start);
      std::memcpy(g_ref, startRef, sizeof startRef);
      std::memset(g_c2d8, 0, sizeof g_c2d8);
      g_log.clear();
      PortLocal pl;
      PortLife plife;
      PortInputs pi2;
      PortPhases pp2;
      PortCamera pc2;
      const BeamMoveLifeEnvs envs{pl, plife, pi2, pp2, pc2};
      float angle;
      std::memcpy(&angle, g_cfg + 0x15c, 4);
      if (step == 0) BeamMoveOnEnter(L, *reinterpret_cast<const BeamMoveRequest*>(g_req), angle, btm, speeds, envs);
      else if (step == 1) BeamMoveOnExit(L, envs);
      else BeamMoveProcMessage(L, plife);
      if (g_log != exeLog || std::memcmp(exeLoc, g_loc, sizeof exeLoc) || std::memcmp(exeRef, g_ref, sizeof exeRef) ||
          std::memcmp(exe2d8, g_c2d8 + 0x240, 4)) {
        if (failed++ < 5) {
          std::fprintf(stderr, "case %ld: lifecycle step %d, %zu vs %zu calls;", n, step, exeLog.size(), g_log.size());
          for (size_t i = 0; i < std::min(exeLog.size(), g_log.size()); i++)
            if (!(exeLog[i] == g_log[i])) {
              std::fprintf(stderr, " call %zu id %d/%d a %x/%x b %x/%x", i, exeLog[i].id, g_log[i].id, exeLog[i].a,
                           g_log[i].a, exeLog[i].b, g_log[i].b);
              break;
            }
          for (size_t i = 0; i < sizeof exeLoc; i++)
            if (exeLoc[i] != g_loc[i]) std::fprintf(stderr, " +0x%zx %02x/%02x", i, exeLoc[i], g_loc[i]);
          std::fprintf(stderr, "\n");
        }
      }
      lifeSteps[step]++;
      if (step == 0 && !g_req[0x41]) {
        const ledge::Entry& e = *reinterpret_cast<const ledge::Entry*>(g_ref);
        stickDirs += BeamStickAlong(L.b, e, angle, 0.05f, false) || BeamStickAlong(L.b, e, angle, 0.05f, true);
      }
    }
    // ---- batch B
    for (uint8_t& x : g_loc) x = uint8_t(r.next());
    put(g_loc, g_locVt);
    put(g_loc + 0x10, g_actor);
    put(g_loc + 0xf0, g_msgDef);
    g_loc[0x25] = uint8_t((g_loc[0x25] & ~2) | 1);
    {
      const float scale = r.chance(10) ? 1.0f : r.uni(0.0f, 2.0f);
      std::memcpy(g_loc + 0x18, &scale, 4);
      PortBatchB pb;
      pb.clock = clock = r.uni(0, 1000);
      pb.msgTime = r.chance(10) ? -1.0f : r.chance(5) ? float(clock - 200.0) : float(clock - r.uni(0.0f, 0.3f));
      if (pb.msgTime != -1.0f && r.chance(10)) pb.clock = clock = double(pb.msgTime) + double(r.chance(50) ? 0.1f : 100.0f);
      std::memcpy(g_loc + 0x108, &pb.msgTime, 4);
      g_a.tis = r.chance(30)  ? 0.0f
                : r.chance(5) ? __builtin_nanf("")
                : r.chance(5) ? -0.0f
                : r.chance(5) ? -r.uni(0.0f, 1.0f)
                              : r.uni(0.0f, 2.0f);
      const float bdt = r.chance(5) ? 0.0f : r.uni(0.001f, 0.05f);
      std::memcpy(start, g_loc, sizeof start);
      void* const list[2] = {g_loc, g_loc};
      g_log.clear();
      batchBFn(list, 1, bdt);
      const std::vector<Call> exeLog = g_log;
      std::memcpy(exeLoc, g_loc, sizeof exeLoc);
      std::memcpy(g_loc, start, sizeof start);
      g_log.clear();
      BeamMoveBatchB(L, bdt * scale, pb);
      if (g_log != exeLog || std::memcmp(exeLoc, g_loc, sizeof exeLoc)) {
        if (failed++ < 5) {
          std::fprintf(stderr, "case %ld: batch B %zu vs %zu calls;", n, exeLog.size(), g_log.size());
          for (size_t i = 0; i < std::min(exeLog.size(), g_log.size()); i++)
            if (!(exeLog[i] == g_log[i])) {
              std::fprintf(stderr, " call %zu id %d/%d b %x/%x", i, exeLog[i].id, g_log[i].id, exeLog[i].b, g_log[i].b);
              break;
            }
          for (size_t i = 0; i < sizeof exeLoc; i++)
            if (exeLoc[i] != g_loc[i]) std::fprintf(stderr, " +0x%zx %02x/%02x", i, exeLoc[i], g_loc[i]);
          std::fprintf(stderr, "\n");
        }
      }
      for (const Call& c : g_log) updates += c.id == kSendUpdate;
    }
    // ---- vf10 init
    for (uint8_t& x : g_loc) x = uint8_t(r.next());
    put(g_loc, g_locVt);
    put(g_loc + 0x10, g_actor);
    put(g_actor, r.chance(90) ? g_block : nullptr);
    for (uint8_t& x : g_block) x = uint8_t(r.next());
    L.phase.value = int8_t(r.chance(30) ? 0 : int(r.next() % 5));
    g_a.clock = uint32_t(r.next());
    g_a.now = r.chance(5) ? r.any(1) : r.uni(0, 1000);
    std::memcpy(start, g_loc, sizeof start);
    g_log.clear();
    initFn(g_loc);
    {
      const std::vector<Call> exeLog = g_log;
      std::memcpy(exeLoc, g_loc, sizeof exeLoc);
      std::memcpy(g_loc, start, sizeof start);
      g_log.clear();
      PortInit pinit;
      BeamMoveLocalInit(L, pinit);
      if (g_log != exeLog || std::memcmp(exeLoc, g_loc, sizeof exeLoc)) {
        if (failed++ < 5) {
          std::fprintf(stderr, "case %ld: init %zu vs %zu calls;", n, exeLog.size(), g_log.size());
          for (size_t i = 0; i < sizeof exeLoc; i++)
            if (exeLoc[i] != g_loc[i]) std::fprintf(stderr, " +0x%zx %02x/%02x", i, exeLoc[i], g_loc[i]);
          std::fprintf(stderr, "\n");
        }
      }
      inits++;
    }
    if (failed != before && failed > 50) break;
  }
  std::printf("state_beam_move_local_oracle: %ld cases; inputs: %ld stops, %ld turning, %ld turned toward a path "
              "point; events: %ld reads; speed: gaits walk %ld run %ld sprint %ld, %ld locked; motion: %ld blends "
              "finished; facing: %ld steered, %ld graph turns; phases: to 0 %ld 1 %ld 2 %ld 3 %ld, %ld restarts; camera: "
              "%ld aligns, %ld releases; batch A: %ld fetches, %ld calls; batch B: %ld updates; OnEnter %ld (%ld by the stick), OnExit %ld, vf21 %ld; init %ld; %ld mismatches\n",
              cases, stops, turned, aheadTurns, eventReads, gaits[0], gaits[1], gaits[2], locked, blendsDone, steered,
              graphTurns, phaseTo[0], phaseTo[1], phaseTo[2], phaseTo[3], restarts, aligns, releases, batchFetches,
              batchCalls, updates, lifeSteps[0], stickDirs, lifeSteps[1], lifeSteps[2], inits, failed);
  return failed ? 1 : 0;
}
