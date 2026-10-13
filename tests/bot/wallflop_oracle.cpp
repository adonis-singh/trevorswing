// Oracle test of BotStateWallFlop's start (port/bot/wall_flop.cpp, port/bot/wall_flop_node.cpp): the original functions from Spider-Man2.exe beside the ports.
//  - 0x891ec0 (the params constructor, WallFlopParamsInit) on buffers of garbage: every byte it defines is compared (its class crc is asked of the exe's own
//    0x307b620 with the name, the way 0x3f6500 forms it).
//  - 0x892850 (OnEnter, WallFlopEnter) and 0x893080 (WallFlopToLocal) on random states, params, actors, wall matrices and callee answers.
//  - 0x894a30 (WallFlopUpdate) on states of its own: each phase value, the callees' answers, the wall matrix and velocity.
//  - 0x891f90 (WallFlopSettle) and 0x895380 (WallFlopHold) on states of their own, and inside every Update (phase 1 runs the real Hold, every phase the real Settle).
//  - 0x893ce0 (WallFlopStart, the OnEnter's last call) on states of its own (the clip's config times, the root blocks, the actor's position and scale, the wall
//    point and normal, the velocity), and inside every OnEnter case.
//  REAL (the exe's own code runs): 0x891ec0 with 0x3674cd0 and 0x34d2b30; 0x892850's own code; 0x893080 with 0x3117860 (Mat4 InverseAffine); 0x893ce0's own
//  code with 0x28d2480 (the anim's first handle), 0x404400 (the actor's position), 0x31297d0 / 0x311e450 (RotateVector), 0x3676910 (the phase set) with 0x28a5340
//  (the actor's clock); 0x32e9030, 0x32e90c0, 0x32e90b0 (the cache's anim, mover, manager); 0x69acb0 (the hit react component's config value); 0x307b620 (the crc).
//  STUBS (engine services; the same answers for both sides, logging their arguments): for the Update the state's vf18 (0x32e8260), leaving a velocity of its own where the
//  tail 0x893080 reads it, and 0x32e8dc0; for 0x891f90 the pose 0x28cba80 and the mover manager's 0x3f8060 and 0x350d2f0; for 0x895380 0x342a180, 0x35206b0, 0x351fc80,
//  0x2b7f7d0, 0x354cbb0, 0x2b7e610, 0x2b843d0, 0x2b7ace0 and the mover's vf17 (the real 0x425ee0, 0x31297d0, 0x38a3d0, 0x3117860, 0x404400, 0x32e90c0 run); 0x32e8060, 0x28a8970, 0x28ce180, 0x28b6720, 0x28f3b50, 0x28d7b40,
//  0x28cc150, 0x29bd7b0, 0x29ba530, 0x69cb80, 0x69cfd0, 0x69ac80, 0x29bd860, 0x29bea20, 0xfde140, 0x28ce990, 0xfdd360, 0x3f6500 (the class info), the hit react
//  component's vf9; and for the start 0x28cc1a0 (the graph's instance of a class), the state's vf26 (it writes +0x60 as the real one does), 0x3256630 / 0x3256e90
//  (the entity config and its floats by hash), 0x28ce660 (it sets the layer time the stub of 0x28cc750 then answers), 0x28cc750, 0x28a5370, 0x28cbd60 (writes the
//  root block's +0x14, +0x24, +0x3c where the caller reads them), 0x28ce590.
//  - Compared: the logs, and every byte of the state and of the mover; a NaN is compared as "a NaN".
//  - Not covered: a bot without the hit react component or with a null mover (the exe faults on them).
// Needs the game files. Usage: bot_wallflop_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/mman.h>

#include <vector>

#include "msm2/bot_react.h"
#include "msm2/wam_graph.h"
#include "oracle.h"

using namespace msm2;
#define MSABI __attribute__((ms_abi))

namespace {
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
template <class T> T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}
struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float unit() { return float(next() >> 40) * (1.0f / 16777216.0f); }
  float range(float lo, float hi) { return lo + (hi - lo) * unit(); }
  // A float of every kind a comparison can meet: the function's own thresholds among them.
  float any(float lo, float hi) {
    static const float kSpecial[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, -1e-4f, 0.5f, 2.0f, 1.0001e-4f, 0.99999e-4f, 1e-30f, -1e-30f};
    const uint64_t k = next() % 16;
    if (k == 0) return std::nanf("");
    if (k < 5) return kSpecial[next() % (sizeof kSpecial / sizeof kSpecial[0])];
    return range(lo, hi);
  }
};
enum Id : uint32_t {
  kNote = 1, kActor, kRequest, kInstance, kInstTag, kInstState, kApply, kHrSet, kHrNormal, kHrSlot, kFind, kTargetTags, kSetTag, kTargetFlag,
  kClassPlaying, kRequestClass, kConfigBegin, kConfigFloat, kSetTime, kLayerTime, kDt, kRoot, kRate, kBaseMove, kClipOver, kInstanceB, kSolve, kMove,
  kPose, kFeet, kProbe, kPaused, kMoveSet, kMoveClear, kFree, kBody, kCreate, kMatrix, kUp, kTriangle,
};
using W = bot::WallFlopEnv;
constexpr int32_t kLive = 0x1234;

struct Mut {
  alignas(16) uint8_t st[bot::kWallFlopStateSize], mover[0x780];
};
struct Ctx {
  std::vector<uint8_t> log[2];
  Mut m;
  alignas(16) uint8_t actor[0x100] = {}, xf[0x90] = {}, wall[0xb0] = {}, wallXf[0x40] = {}, cache[0x140] = {}, anim[0x600] = {}, manager[0xe00] = {};
  alignas(16) uint8_t inst[0x400] = {}, tagObj[0x40] = {}, hitReact[0x360] = {}, config[0x100] = {}, slotRec[0x2f0] = {}, target[0x20] = {};
  alignas(16) uint8_t obj8[0x40] = {}, vt[0x280] = {}, classInfo[0x20] = {}, params[0x90] = {};
  bool hasWall = true, hasInst = true, hasSlot = true, hasTarget = true;
  int32_t requestHandle = 0;
  uint32_t state[2] = {}, stateCalls[2] = {}, baseWord = 0;
  uint8_t baseByte = 0;
  uint64_t base0 = 0;
  // The start's world: the entity config floats by hash, the anim's layer time (the start's value and the running one), the step, the graph's answers and the
  // two root blocks the 0x28cbd60 stubs hand out in turn.
  alignas(16) uint8_t stVt[0x200] = {}, blocks[2][0x78] = {};
  alignas(16) uint32_t handles[4] = {};
  float cfg[6] = {}, layerTime0 = 0.0f, layerTime = 0.0f, dt = 0.0f;
  bool playing = false, requestOk = true;
  // The Update's base move leaves the velocity (+0x1a4) the tail 0x893080 converts, as the real one changes it.
  float sv[3] = {}, solveOut[3] = {};
  // The Settle's and Hold's world: the anim pose, the contact objects, the physics body's matrix, the mover's direction and the contact's triangle.
  alignas(16) uint8_t pose[0x40] = {}, contact[0x80] = {}, newContact[0x80] = {}, comp[0x20] = {}, moverVt[0x100] = {}, bodyMatrix[0x40] = {};
  alignas(16) float up[4] = {}, tri[3][3] = {};
  uint64_t body = 0;
  bool paused = false, triOk = false;
  uint64_t seen[64] = {};  // the exe side's calls of each callee (Id)
  bool over = false;
  uint32_t reqHandle = 0, rootCalls[2] = {};
  uint64_t ranges = 0, setTimes = 0, refused = 0;  // the exe side's: rates set, clip times set, class requests refused
} c;
uint32_t canon(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return (b & 0x7f800000u) == 0x7f800000u && (b & 0x7fffffu) ? 0x7fc00000u : b;
}
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
void valf(int who, float v) { val(who, canon(v)); }
void hdr(int who, uint32_t id) { val(who, id), c.seen[id] += who == 1; }
// Which of the case's objects a pointer is.
uint8_t ident(const uint8_t* p) {
  if (!p) return 0;
  if (p == c.hitReact) return 1;
  if (p == c.inst) return 2;
  if (p == c.inst + 0x58) return 3;
  if (p == c.tagObj) return 4;
  if (p == c.anim) return 5;
  if (p == c.actor) return 6;
  if (p == c.target) return 7;
  if (p == c.m.st) return 10;
  if (p == c.contact) return 11;
  if (p == c.newContact) return 12;
  if (p == c.m.st + 0xd8) return 13;
  if (p == c.m.mover) return 14;
  if (p == c.manager) return 15;
  if (p == c.comp) return 16;
  if (p == c.cache) return 17;
  return 9;
}
// ---- the callees' answers, shared by the original's stubs (who 1) and the port's env (who 0) ----
// BotStateBase's OnEnter writes the base class's fields (+0x7a, +0x80 here: the entry changes them afterwards): the stubs set them to the case's values.
void b_note(int w, uint32_t what, uint32_t arg) {
  val(w, uint32_t(kNote)), val(w, what), val(w, arg);
  if (what == W::kBaseEnter) c.m.st[0x7a] = c.baseByte, put<uint32_t>(c.m.st + 0x80, c.baseWord);
}
const uint8_t* b_actor(int w, uint32_t handle) { return val(w, uint32_t(kActor)), val(w, handle), c.hasWall ? c.wall : nullptr; }
int32_t b_request(int w, bool anim, uint32_t cls, uint32_t z) { return val(w, uint32_t(kRequest)), val(w, uint8_t(anim)), val(w, cls), val(w, z), c.requestHandle; }
uint8_t* b_instance(int w, int32_t handle) { return val(w, uint32_t(kInstance)), val(w, handle), c.hasInst && handle == kLive ? c.inst : nullptr; }
void b_instTag(int w, const uint8_t* object, uint32_t group, uint32_t hash) { val(w, uint32_t(kInstTag)), val(w, ident(object)), val(w, group), val(w, hash); }
uint32_t b_instState(int w, const uint8_t* inst, uint32_t z) {
  val(w, uint32_t(kInstState)), val(w, ident(inst)), val(w, z);
  return c.state[c.stateCalls[w]++ & 1];
}
void b_apply(int w, bool anim, int32_t handle) { val(w, uint32_t(kApply)), val(w, uint8_t(anim)), val(w, handle); }
void b_hrSet(int w, const uint8_t* comp, uint32_t value, uint8_t one) { val(w, uint32_t(kHrSet)), val(w, ident(comp)), val(w, value), val(w, one); }
void b_hrNormal(int w, const uint8_t* comp, const float* v, uint32_t z) {
  val(w, uint32_t(kHrNormal)), val(w, ident(comp)), valf(w, v[0]), valf(w, v[1]), valf(w, v[2]), val(w, z);
}
const uint8_t* b_hrSlot(int w, const uint8_t* comp) { return val(w, uint32_t(kHrSlot)), val(w, ident(comp)), c.hasSlot ? c.slotRec : nullptr; }
uint8_t* b_find(int w, uint8_t kind, bool where, uint32_t key) { return val(w, uint32_t(kFind)), val(w, kind), val(w, uint8_t(where)), val(w, key), c.hasTarget ? c.target : nullptr; }
void b_targetTags(int w, const uint8_t* target, uint32_t z) { val(w, uint32_t(kTargetTags)), val(w, ident(target)), val(w, z); }
void b_setTag(int w, bool anim, uint32_t group, uint32_t value) { val(w, uint32_t(kSetTag)), val(w, uint8_t(anim)), val(w, group), val(w, value); }
void b_targetFlag(int w, bool actor, uint32_t flag) { val(w, uint32_t(kTargetFlag)), val(w, uint8_t(actor)), val(w, flag); }

// The start's callees.
bool b_classPlaying(int w, bool anim, uint32_t cls) { return val(w, uint32_t(kClassPlaying)), val(w, uint8_t(anim)), val(w, cls), c.playing; }
bool b_requestClass(int w, const uint8_t* st, uint32_t cls, uint32_t z, float f) {
  val(w, uint32_t(kRequestClass)), val(w, ident(st)), val(w, cls), val(w, z), valf(w, f);
  put<uint32_t>(c.m.st + 0x60, c.reqHandle);  // the real one writes the instance's handle
  if (w == 1 && !c.requestOk) ++c.refused;
  return c.requestOk;
}
void b_configBegin(int w, bool actor, const uint8_t* inst, float a, float b) { val(w, uint32_t(kConfigBegin)), val(w, uint8_t(actor)), val(w, ident(inst)), valf(w, a), valf(w, b); }
constexpr uint32_t kCfgHash[6] = {0x5c8c0ec0, 0xbbdfd32d, 0x0faac5e2, 0xc0e8036d, 0x3bff28c9, 0x28053412};
float b_configFloat(int w, uint32_t hash) {
  val(w, uint32_t(kConfigFloat)), val(w, hash);
  float v = 12345.0f;
  for (int i = 0; i < 6; ++i)
    if (kCfgHash[i] == hash) v = c.cfg[i];
  valf(w, v);
  return v;
}
void b_setTime(int w, bool anim, float t, uint32_t z) { val(w, uint32_t(kSetTime)), val(w, uint8_t(anim)), valf(w, t), val(w, z), c.layerTime = t, c.setTimes += w == 1; }
float b_layerTime(int w, bool anim, uint32_t z) { return val(w, uint32_t(kLayerTime)), val(w, uint8_t(anim)), val(w, z), valf(w, c.layerTime), c.layerTime; }
float b_dt(int w, bool actor) { return val(w, uint32_t(kDt)), val(w, uint8_t(actor)), valf(w, c.dt), c.dt; }
void b_root(int w, bool anim, uint8_t* out, float from, float to) {
  val(w, uint32_t(kRoot)), val(w, uint8_t(anim)), valf(w, from), valf(w, to);
  std::memcpy(out, c.blocks[c.rootCalls[w]++ & 1], 0x78);
}
void b_rate(int w, bool anim, float rate, uint32_t z) { val(w, uint32_t(kRate)), val(w, uint8_t(anim)), valf(w, rate), val(w, z), c.ranges += w == 1; }

// The Update's callees: each marks the state where the tail reads it (its own velocity), so that the order of the calls matters.
void mark() {
  for (int j = 0; j < 3; ++j) put<float>(c.m.st + 0x1a4 + 4 * j, c.sv[j]);
}
void b_baseMove(int w, const uint8_t* st, float dt) { val(w, uint32_t(kBaseMove)), val(w, ident(st)), valf(w, dt), mark(); }
void b_solve(int w, bool anim, float* out, uint32_t z, const float* params, uint16_t flags) {
  val(w, uint32_t(kSolve)), val(w, uint8_t(anim)), val(w, z), val(w, flags);
  for (int j = 0; j < 6; ++j) valf(w, params[j]);
  for (int j = 0; j < 3; ++j) out[j] = c.solveOut[j];
}
void b_move(int w, const uint8_t* st, const float* step, const float* facing, float dt, uint8_t flag) {
  val(w, uint32_t(kMove)), val(w, ident(st)), valf(w, dt), val(w, flag);
  for (int j = 0; j < 3; ++j) valf(w, step[j]);
  for (int j = 0; j < 3; ++j) valf(w, facing[j]);
}
bool b_clipOver(int w, const uint8_t* st, uint8_t flag, uint32_t n) { return val(w, uint32_t(kClipOver)), val(w, ident(st)), val(w, flag), val(w, n), c.over; }

// The Settle's callees: the pose and the mover manager's feet.
void b_pose(int w, uint8_t* out) { hdr(w, kPose), std::memcpy(out, c.pose, 0x40); }
void b_feet(int w, const uint8_t* cache, float h, const float* v, float rate, float a, float b) {
  hdr(w, kFeet), val(w, ident(cache)), valf(w, h);
  for (int j = 0; j < 3; ++j) valf(w, v[j]);
  valf(w, rate), valf(w, a), valf(w, b);
}
void b_probe(int w, const uint8_t* manager, const float* v, uint32_t world, float rate, uint8_t b1) {
  hdr(w, kProbe), val(w, ident(manager));
  for (int j = 0; j < 3; ++j) valf(w, v[j]);
  val(w, world), valf(w, rate), val(w, b1);
}
// The Hold's callees.
bool b_paused(int w, const uint8_t* actor) { return hdr(w, kPaused), val(w, ident(actor)), c.paused; }
void b_moveSet(int w, bool set, const uint8_t* actor, uint32_t bits) { hdr(w, set ? kMoveSet : kMoveClear), val(w, ident(actor)), val(w, bits); }
void b_free(int w, const uint8_t* contact) { hdr(w, kFree), val(w, ident(contact)); }
uint64_t b_body(int w, const uint8_t* comp) { return hdr(w, kBody), val(w, ident(comp)), val(w, c.body), c.body; }
uint8_t* b_create(int w, const char* name, uint32_t id, uint64_t body, const float* pos, float radius, uint16_t a, uint16_t b) {
  hdr(w, kCreate), val(w, uint8_t(std::strcmp(name, "BotStateWallFlop::UpdateWallContact") == 0)), val(w, id), val(w, body);
  for (int j = 0; j < 3; ++j) valf(w, pos[j]);
  valf(w, radius), val(w, a), val(w, b);
  return c.newContact;
}
const uint8_t* b_matrix(int w, uint64_t handle) { return hdr(w, kMatrix), val(w, handle), c.bodyMatrix; }
const float* b_up(int w, const uint8_t* mover) { return hdr(w, kUp), val(w, ident(mover)), c.up; }
bool b_triangle(int w, const uint8_t* rec, float* v1, float* v2, float* v3) {
  hdr(w, kTriangle), val(w, ident(rec));
  std::memcpy(v1, c.tri[0], 12), std::memcpy(v2, c.tri[1], 12), std::memcpy(v3, c.tri[2], 12);
  return c.triOk;
}

// ---- the original's stubs ----
MSABI void s_baseEnter(void*, void*) { b_note(1, W::kBaseEnter, 0); }
MSABI const uint8_t* s_classPlaying(const uint8_t* anim, uint32_t cls) { return b_classPlaying(1, anim == c.anim, cls) ? c.inst : nullptr; }
MSABI uint8_t s_requestClass(const uint8_t* st, uint32_t cls, uint32_t z, float f) { return b_requestClass(1, st, cls, z, f); }
MSABI void s_configBegin(void*, const uint8_t* actor, const uint8_t* inst, float a, float b) { b_configBegin(1, actor == c.actor, inst, a, b); }
MSABI float s_configFloat(void*, uint32_t hash) { return b_configFloat(1, hash); }
MSABI void s_setTime(const uint8_t* anim, float t, uint32_t z) { b_setTime(1, anim == c.anim, t, z); }
MSABI float s_layerTime(const uint8_t* anim, uint32_t z) { return b_layerTime(1, anim == c.anim, z); }
MSABI float s_dt(const uint8_t* actor) { return b_dt(1, actor == c.actor); }
MSABI void s_root(const uint8_t* anim, uint8_t* out, float from, float to) { b_root(1, anim == c.anim, out, from, to); }
MSABI void s_rate(const uint8_t* anim, float rate, uint32_t z) { b_rate(1, anim == c.anim, rate, z); }
MSABI float s_instanceB(const uint8_t* anim) { return val(1, uint32_t(kInstanceB)), val(1, uint8_t(anim == c.anim)), 1.0f; }
MSABI void s_solve(const uint8_t* anim, float* out, uint32_t z, const uint8_t* params) {
  b_solve(1, anim == c.anim, out, z, reinterpret_cast<const float*>(params), get<uint16_t>(params + 0x18));
}
MSABI void s_move(const uint8_t* st, const float* step, const float* facing, float dt, uint8_t flag) { b_move(1, st, step, facing, dt, flag); }
MSABI void s_baseMove(const uint8_t* st, float dt) { b_baseMove(1, st, dt); }
MSABI uint8_t s_clipOver(const uint8_t* st, uint8_t flag, uint32_t n) { return b_clipOver(1, st, flag, n); }
MSABI void s_pose(const uint8_t*, uint8_t* out) { b_pose(1, out); }
MSABI void s_feet(const uint8_t* cache, float h, const float* v, float rate, float a, float b) { b_feet(1, cache, h, v, rate, a, b); }
MSABI void s_probe(const uint8_t* manager, const float* v, uint32_t world, float rate, uint8_t b1) { b_probe(1, manager, v, world, rate, b1); }
MSABI uint8_t s_paused(const uint8_t* actor) { return b_paused(1, actor); }
MSABI void s_moveSet(const uint8_t* actor, uint32_t bits) { b_moveSet(1, true, actor, bits); }
MSABI void s_moveClear(const uint8_t* actor, uint32_t bits) { b_moveSet(1, false, actor, bits); }
MSABI void s_free(const uint8_t* contact) { b_free(1, contact); }
MSABI uint64_t* s_body(const uint8_t* comp, uint64_t* out) { return *out = b_body(1, comp), out; }
MSABI uint8_t* s_create(const char* name, uint32_t id, uint64_t body, const float* pos, float radius, uint16_t a, uint16_t b) { return b_create(1, name, id, body, pos, radius, a, b); }
MSABI const uint8_t* s_matrix(uint64_t handle) { return b_matrix(1, handle); }
MSABI const float* s_up(const uint8_t* mover, float*) { return b_up(1, mover); }
MSABI uint8_t s_triangle(const uint8_t* rec, float* v1, float* v2, float* v3) { return b_triangle(1, rec, v1, v2, v3); }
MSABI const uint8_t* s_actor(const uint32_t* h) { return b_actor(1, *h); }
MSABI int32_t* s_request(const uint8_t* anim, int32_t* out, uint32_t cls, uint32_t z) { return *out = b_request(1, anim == c.anim, cls, z), out; }
MSABI uint8_t* s_instance(void*, int32_t handle) { return b_instance(1, handle); }
MSABI void s_instTag(const uint8_t* object, uint32_t group, uint32_t hash) { b_instTag(1, object, group, hash); }
MSABI uint32_t s_instState(const uint8_t* inst, uint32_t z) { return b_instState(1, inst, z); }
MSABI void s_apply(const uint8_t* anim, int32_t handle) { b_apply(1, anim == c.anim, handle); }
MSABI uint8_t* s_component(const uint8_t* h) {
  if (h != c.obj8 + 0x1c) std::fprintf(stderr, "0x29bd7b0 of an unknown handle\n"), std::abort();
  return c.hitReact;
}
MSABI uint8_t s_isA(void*, void*) { return 1; }
MSABI void s_hrSet(const uint8_t* comp, uint32_t value, uint8_t one) { b_hrSet(1, comp, value, one); }
MSABI void s_hrNormal(const uint8_t* comp, const float* v, uint32_t z) { b_hrNormal(1, comp, v, z); }
MSABI const uint8_t* s_hrSlot(const uint8_t* comp) { return b_hrSlot(1, comp); }
MSABI uint8_t* s_findWide(const uint8_t* where, const uint8_t* key) { return b_find(1, 1, where == c.actor + 0x80, uint32_t(reinterpret_cast<uint64_t>(key) - c.base0)); }
MSABI uint8_t* s_findNarrow(const uint8_t* where, const uint8_t* key) { return b_find(1, 2, where == c.actor + 0x58, uint32_t(reinterpret_cast<uint64_t>(key) - c.base0)); }
MSABI void s_targetTags(const uint8_t* target, uint32_t z) { b_targetTags(1, target, z); }
MSABI void s_setTag(const uint8_t* anim, uint32_t group, uint32_t value) { b_setTag(1, anim == c.anim, group, value); }
MSABI void s_targetFlag(const uint8_t* actor, uint32_t flag) { b_targetFlag(1, actor == c.actor, flag); }
MSABI const uint8_t* s_classInfo() { return c.classInfo; }
MSABI const uint8_t* v_classInfo(void*) { return c.classInfo; }

struct Port final : bot::WallFlopEnv {
  const ts::Oracle* o = nullptr;
  void Note(uint32_t what, uint32_t arg) override { b_note(0, what, arg); }
  const uint8_t* Actor(uint32_t handle) override { return b_actor(0, handle); }
  const uint8_t* DefaultMatrix() override { return o->fn<const uint8_t*>(0xa019980); }
  int32_t Request(uint32_t cls) override { return b_request(0, true, cls, 0); }
  uint8_t* Instance(int32_t handle) override { return b_instance(0, handle); }
  void InstanceTag(const uint8_t* object, uint32_t group, uint32_t hash) override { b_instTag(0, object, group, hash); }
  uint32_t InstanceState(const uint8_t* inst) override { return b_instState(0, inst, 0); }
  void AnimApply(int32_t handle) override { b_apply(0, true, handle); }
  const uint8_t* HitReact() override { return get<const uint8_t*>(c.cache + 0xe8) ? c.hitReact : nullptr; }
  void HitReactSet(const uint8_t* comp, uint32_t value) override { b_hrSet(0, comp, value, 1); }
  void HitReactNormal(const uint8_t* comp, const float* normal) override { b_hrNormal(0, comp, normal, 0); }
  const uint8_t* HitReactSlot(const uint8_t* comp) override { return b_hrSlot(0, comp); }
  uint8_t* Target(bool wide) override { return b_find(0, wide ? 1 : 2, true, 0xb2173d0); }
  void TargetTags(const uint8_t* target) override { b_targetTags(0, target, 0); }
  void SetTag(uint32_t group, uint32_t value) override { b_setTag(0, true, group, value); }
  void TargetFlag(uint32_t flag) override { b_targetFlag(0, true, flag); }
  bool ClassPlaying(uint32_t cls) override { return b_classPlaying(0, true, cls); }
  bool RequestClass(uint8_t* st, uint32_t cls) override { return b_requestClass(0, st, cls, 0, -1.0f); }
  void ConfigBegin(const uint8_t* actor, const uint8_t* inst) override { b_configBegin(0, actor == c.actor, inst, 0.0f, 1e30f); }
  float ConfigFloat(uint32_t hash) override { return b_configFloat(0, hash); }
  void SetClipTime(float t) override { b_setTime(0, true, t, 0); }
  float LayerTime() override { return b_layerTime(0, true, 0); }
  float ActorDt() override { return b_dt(0, true); }
  void RootTravel(float from, float to, uint8_t* block) override { b_root(0, true, block, from, to); }
  void SetRate(float rate) override { b_rate(0, true, rate, 0); }
  float InstanceB() override { return val(0, uint32_t(kInstanceB)), val(0, uint8_t(1)), 1.0f; }
  void RootSolve(const float params[6], uint16_t flags, float out[3]) override { b_solve(0, true, out, 0, params, flags); }
  void Move(const float step[3], const float facing[3], float dt, bool flag) override { b_move(0, c.m.st, step, facing, dt, flag); }
  void BaseMove(uint8_t* st, float dt) override { b_baseMove(0, st, dt); }
  bool ClipOver(uint8_t* st, bool flag, uint32_t n) override { return b_clipOver(0, st, flag, n); }
  void AnimPose(uint8_t* pose) override { b_pose(0, pose); }
  void FeetBlend(float radius, const float v[3], float rate, float a, float b) override { b_feet(0, c.cache, radius, v, rate, a, b); }
  void ProbeFeet(const float v[3], bool world, float rate, bool b1) override { b_probe(0, c.manager, v, world, rate, b1); }
  bool Paused() override { return b_paused(0, c.actor); }
  void MoveDataSet(uint32_t bits) override { b_moveSet(0, true, c.actor, bits); }
  void MoveDataClear(uint32_t bits) override { b_moveSet(0, false, c.actor, bits); }
  void ContactFree(const uint8_t* contact) override { b_free(0, contact); }
  uint64_t ContactBody(const uint8_t* comp) override { return b_body(0, comp); }
  uint8_t* ContactCreate(uint32_t owner, uint64_t body, const float pos[3], float radius, uint16_t a, uint16_t b) override {
    return b_create(0, "BotStateWallFlop::UpdateWallContact", owner, body, pos, radius, a, b);
  }
  const uint8_t* ContactMatrix(uint64_t handle) override { return b_matrix(0, handle); }
  const float* MoverUp(const uint8_t* mover, float[3]) override { return b_up(0, mover); }
  bool ContactTriangle(const uint8_t* record, float v1[3], float v2[3], float v3[3]) override { return b_triangle(0, record, v1, v2, v3); }
  // 0x3676910's time by the value's flags (the exe's own code runs on the other side; bit 1 reads 0x34588b0's object, null here).
  float Clock(uint8_t flags) override {
    const auto global = [&](uint64_t rva) { return get<double>(o->fn<const uint8_t*>(rva)); };
    if (flags & 2) return 0.0f;
    if (flags & 4) return float(global(0xc10e6f8));
    if (flags & 8)
      if (const uint8_t* a = b_actor(0, get<uint32_t>(c.m.st + 0x80)))
        return float((global(0xc10e6e0) - get<double>(a + 0x98)) * double(get<float>(a + 0x90)) + get<double>(a + 0xa0));
    return float(global(0xc10e6e0));
  }
};

void Fill(Rng& r, uint8_t* p, size_t n) {
  for (size_t off = 0; off + 8 <= n; off += 8) put<uint64_t>(p + off, r.next());
}
void Canon(uint8_t* p, size_t n) {
  for (size_t off = 0; off + 4 <= n; off += 4) put<uint32_t>(p + off, canon(get<float>(p + off)));
}
// A transform matrix: mostly a rotation-like 3x3 with a translation, now and then singular, scaled very small or with a NaN.
void Matrix(Rng& r, uint8_t* m) {
  float* f = reinterpret_cast<float*>(m);
  for (int i = 0; i < 16; ++i) f[i] = r.range(-2.0f, 2.0f);
  for (int i : {3, 7, 11}) f[i] = 0.0f;
  f[15] = 1.0f;
  if (r.chance(10)) std::memcpy(f + 4, f, 12);
  if (r.chance(8)) for (int i = 0; i < 12; ++i) f[i] *= 1e-3f;
  if (r.chance(3)) f[r.next() % 16] = std::nanf("");
  if (r.chance(15)) std::memset(f, 0, 48), f[0] = f[5] = f[10] = 1.0f;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return std::fprintf(stderr, "usage: bot_wallflop_oracle <recordings> <test set> [cases]\n"), 2;
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"bot_wallflop_oracle"};
  Rng r(67);
  c.base0 = reinterpret_cast<uint64_t>(o.exe.base);
  const struct {
    uint64_t rva;
    const void* stub;
  } patches[] = {
      {0x32e8060, (const void*)&s_baseEnter}, {0x28cc1a0, (const void*)&s_classPlaying}, {0x3256630, (const void*)&s_configBegin}, {0x3256e90, (const void*)&s_configFloat},
      {0x28ce660, (const void*)&s_setTime}, {0x28cc750, (const void*)&s_layerTime}, {0x28a5370, (const void*)&s_dt}, {0x28cbd60, (const void*)&s_root}, {0x28ce590, (const void*)&s_rate},
      {0x28cc700, (const void*)&s_instanceB}, {0x28c9600, (const void*)&s_solve}, {0x32e8dc0, (const void*)&s_clipOver}, {0x28cba80, (const void*)&s_pose}, {0x3f8060, (const void*)&s_feet},
      {0x350d2f0, (const void*)&s_probe}, {0x342a180, (const void*)&s_paused}, {0x35206b0, (const void*)&s_moveSet}, {0x351fc80, (const void*)&s_moveClear}, {0x2b7f7d0, (const void*)&s_free},
      {0x354cbb0, (const void*)&s_body}, {0x2b7e610, (const void*)&s_create}, {0x2b843d0, (const void*)&s_matrix}, {0x2b7ace0, (const void*)&s_triangle},
      {0x28a8970, (const void*)&s_actor},     {0x28ce180, (const void*)&s_request},
      {0x28b6720, (const void*)&s_instance},  {0x28f3b50, (const void*)&s_instTag}, {0x28d7b40, (const void*)&s_instState}, {0x28cc150, (const void*)&s_apply},
      {0x29bd7b0, (const void*)&s_component}, {0x29ba530, (const void*)&s_isA},     {0x69cb80, (const void*)&s_hrSet},      {0x69cfd0, (const void*)&s_hrNormal},
      {0x69ac80, (const void*)&s_hrSlot},     {0x29bd860, (const void*)&s_findWide}, {0x29bea20, (const void*)&s_findNarrow}, {0xfde140, (const void*)&s_targetTags},
      {0x28ce990, (const void*)&s_setTag},    {0xfdd360, (const void*)&s_targetFlag}, {0x3f6500, (const void*)&s_classInfo}};
  for (const auto& p : patches) o.exe.patch_jump(p.rva, p.stub);
  // 0x404400 (the actor's position) runs as the exe's code, except the path of an actor without a transform, which fills a thread-local default on first use (gs:[0x58]
  // does not exist here): from 0x404419 it answers the address of a vector of the exe's default value (-1048576 three times, the f32 at .rdata 0x52f5aac).
  static float defaultPos[3];
  defaultPos[0] = defaultPos[1] = defaultPos[2] = get<float>(o.fn<const uint8_t*>(0x52f5aac));
  k.eq_u32(canon(defaultPos[0]), 0xc9800000u, "the position of an actor without a transform", 0);
  {
    uint8_t* at = reinterpret_cast<uint8_t*>(o.exe.base) + 0x404419;
    const uint64_t addr = reinterpret_cast<uint64_t>(defaultPos);
    mprotect(reinterpret_cast<void*>(reinterpret_cast<uint64_t>(at) & ~0xfffull), 0x2000, PROT_READ | PROT_WRITE | PROT_EXEC);
    const uint8_t code[] = {0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0x48, 0x83, 0xc4, 0x28, 0xc3};  // mov rax, addr; add rsp, 0x28; ret
    std::memcpy(at, code, sizeof code), std::memcpy(at + 2, &addr, 8);
  }
  auto o_ctor = o.fn<MSABI void (*)(uint8_t*)>(0x891ec0);
  auto o_enter = o.fn<MSABI void (*)(uint8_t*, const uint8_t*)>(0x892850);
  auto o_local = o.fn<MSABI void (*)(uint8_t*, uint8_t)>(0x893080);
  auto o_crc = o.fn<MSABI uint32_t (*)(const char*, uint32_t)>(0x307b620);
  auto o_start = o.fn<MSABI void (*)(uint8_t*)>(0x893ce0);
  auto o_update = o.fn<MSABI void (*)(uint8_t*, float)>(0x894a30);
  auto o_carry = o.fn<MSABI void (*)(uint8_t*, float)>(0x894d30);
  auto o_settle = o.fn<MSABI void (*)(uint8_t*)>(0x891f90);
  auto o_hold = o.fn<MSABI void (*)(uint8_t*, float)>(0x895380);
  static Port port;
  port.o = &o;
  put<const void*>(c.stVt + 26 * 8, (const void*)&s_requestClass);  // the state's vf26 (offset 0xd0)
  put<const void*>(c.stVt + 18 * 8, (const void*)&s_baseMove);      // vf18 (offset 0x90)
  put<const void*>(c.stVt + 21 * 8, (const void*)&s_move);          // vf21 (offset 0xa8)
  put<const void*>(c.moverVt + 17 * 8, (const void*)&s_up);         // the mover's vf17 (offset 0x88)
  put<uint64_t>(o.fn<uint8_t*>(0xc21d330), 0);                      // 0x34588b0's object: none (a clock of flag bit 1 is 0)
  put<const void*>(c.vt + 9 * 8, (const void*)&v_classInfo);
  put<const void*>(c.hitReact, c.vt);
  put<const void*>(c.hitReact + 0x310, c.config);
  put<uint32_t>(c.classInfo + 0xc, o_crc("BotStateWallFlop", 0xedb88320u));
  k.eq_u32(wam::Crc32Name("BotStateWallFlop"), get<uint32_t>(c.classInfo + 0xc), "the class crc", 0);
  put<const void*>(c.cache + 0x50, c.anim), put<const void*>(c.cache + 0x98, c.manager), put<const void*>(c.cache + 0xf8, c.m.mover);
  put<const void*>(c.anim + 0x150, c.handles);
  static Mut m0, mO;
  uint64_t stillCases = 0, tagsDiffer = 0, wallCases = 0, defaultCases = 0, slotCases = 0, mode1 = 0, mode2 = 0, noTransform = 0, normalFlat = 0, dotZero = 0, startStill = 0, updatePhase[4] = {}, updateOver = 0, carryStill = 0, carryAgainst = 0, settleCases = 0, holdFlags80 = 0, holdEnded = 0, holdStill = 0;

  // ---- the start's world (0x893ce0): the config floats, the anim's clock, the root blocks, the actor's position and scale ----
  const auto nextUp = [](float v) { return std::nextafter(v, INFINITY); };
  const auto nextDown = [](float v) { return std::nextafter(v, -INFINITY); };
  // A float for a comparison with `ref` (or with 0): NaN, the zeros and their neighbours, the reference and its neighbours, else a plain value.
  const auto edge = [&](float ref, float lo, float hi) {
    switch (r.next() % 16) {
      case 0: return std::nanf("");
      case 1: return 0.0f;
      case 2: return -0.0f;
      case 3: return nextUp(0.0f);
      case 4: return nextDown(0.0f);
      case 5: case 6: return ref;
      case 7: return nextUp(ref);
      case 8: return nextDown(ref);
      case 9: return -1.0f;
      default: return r.range(lo, hi);
    }
  };
  const auto startWorld = [&](bool onEnter) {
    // The clock: times in 1/64 s so that the clip time + the step is exact: the left time equals the step (and the floats next to it).
    const float t = float(r.next() % 128) / 64.0f, step = float(1 + r.next() % 8) / 64.0f;
    c.layerTime0 = r.chance(4) ? r.any(-1.0f, 2.0f) : t;
    switch (r.next() % 10) {
      case 0: c.dt = 0.0f; break;
      case 1: c.dt = -0.0f; break;
      case 2: c.dt = nextUp(0.0f); break;
      case 3: c.dt = nextDown(0.0f); break;
      case 4: c.dt = std::nanf(""); break;
      case 5: c.dt = r.range(0.001f, 0.1f); break;
      case 6: c.dt = r.range(-0.1f, 0.0f); break;
      default: c.dt = step;
    }
    const float sum = t + step;
    c.cfg[0] = edge(0.0f, 0.0f, 2.0f);
    c.cfg[1] = r.chance(45) ? (r.chance(34) ? sum : r.chance(50) ? nextUp(sum) : nextDown(sum)) : edge(0.033f, 0.0f, 2.0f);
    {
      const float ref = 0.033f + c.cfg[1];
      c.cfg[2] = r.chance(30) ? (r.chance(34) ? ref : r.chance(50) ? nextUp(ref) : nextDown(ref)) : edge(ref, 0.0f, 3.0f);
      const float ref2 = r.chance(50) ? ref : c.cfg[2];
      c.cfg[5] = r.chance(30) ? (r.chance(34) ? ref2 : r.chance(50) ? nextUp(ref2) : nextDown(ref2)) : edge(ref2, 0.0f, 3.0f);
    }
    if (r.chance(3)) c.cfg[1] = r.range(1e28f, 1e31f);  // a time left that is huge: the way-to-go quotients reach their 1e30 caps
    c.cfg[3] = r.any(-1.0f, 3.0f);
    c.cfg[4] = edge(0.0f, 0.0f, 3.0f);
    c.playing = r.chance(50), c.requestOk = r.chance(88);
    c.reqHandle = r.chance(80) ? uint32_t(kLive) : r.chance(50) ? 0u : uint32_t(r.next());
    c.handles[0] = r.chance(75) ? uint32_t(kLive) : r.chance(50) ? 0x80000007u : r.chance(50) ? 0u : uint32_t(r.next());
    put<float>(c.inst + 0x400, r.any(-2.0f, 2.0f));
    // The root blocks: the translation (+0x14), rotation (+0x24) and the float at +0x3c; now and then the second one's ground length 0.5 and its neighbours.
    const bool unit = r.chance(14);
    for (auto& b : c.blocks) {
      Fill(r, b, sizeof b);
      for (size_t at : {0x14, 0x18, 0x1c, 0x3c}) put<float>(b + at, r.any(-3.0f, 3.0f));
      if (r.chance(60)) {
        float q[4] = {r.range(-1, 1), r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)};
        const float len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        for (size_t k = 0; k < 4; ++k) put<float>(b + 0x24 + 4 * k, q[k] / len);
      } else {
        for (size_t at : {0x24, 0x28, 0x2c, 0x30}) put<float>(b + at, r.any(-1.5f, 1.5f));
      }
    }
    if (unit) {
      const float h = r.chance(34) ? 0.5f : r.chance(50) ? nextUp(0.5f) : nextDown(0.5f);
      const bool onX = r.chance(50);
      put<float>(c.blocks[1] + 0x14, onX ? (r.chance(50) ? h : -h) : (r.chance(50) ? 0.0f : -0.0f));
      put<float>(c.blocks[1] + 0x1c, onX ? 0.0f : (r.chance(50) ? h : -h));
    }
    // The actor's position and scale (the forward's scale z is the OnEnter's own unless the unit case needs 1).
    for (size_t at : {0x30, 0x34, 0x38}) put<float>(c.xf + at, r.any(-5.0f, 5.0f));
    for (size_t at : {0x70, 0x74}) put<float>(c.xf + at, unit || r.chance(60) ? 1.0f : r.any(0.2f, 3.0f));
    if (!onEnter || unit) put<float>(c.xf + 0x78, unit || r.chance(60) ? 1.0f : r.any(0.2f, 3.0f));
    // The anim clock the real 0x28a5340 reads for the state's own actor handle, and the exe's two clocks.
    put<float>(c.wall + 0x90, r.range(0.1f, 3.0f)), put<double>(c.wall + 0x98, double(r.range(0.0f, 100.0f))), put<double>(c.wall + 0xa0, double(r.range(0.0f, 100.0f)));
    put<double>(o.fn<uint8_t*>(0xc10e6e0), double(r.range(0.0f, 1000.0f))), put<double>(o.fn<uint8_t*>(0xc10e6f8), double(r.range(0.0f, 1000.0f)));
  };

  // The phase 0's fields of a state: the wall point and normal, the facing, the clip times, the distances, the gravity, the velocity and the flags; the layer time and the clip's
  // answers beside them. Values on both sides of every compare: the layer time against +0x1cc, +0x1cc against +0x1c8, +0x1e8 against +0x1e4, the bot on the target point.
  const auto carryFields = [&](uint8_t* t) {
    const auto three = [&](size_t off, float lo, float hi) {
      for (size_t k = 0; k < 3; ++k) put<float>(t + off + 4 * k, r.chance(12) ? 0.0f : r.any(lo, hi));
    };
    three(0x180, -5.0f, 5.0f), three(0x1b0, -1.0f, 1.0f), three(0x1bc, -1.0f, 1.0f), three(0x198, -4.0f, 4.0f);
    if (r.chance(70)) put<float>(t + 0x1b4, 0.0f);
    for (size_t off : {0x1a4, 0x1a8, 0x1ac}) put<float>(t + off, r.chance(10) ? 0.0f : r.any(-6.0f, 6.0f));
    put<float>(t + 0x9c, -std::fabs(r.range(0.0f, 20.0f)));
    const float reach = r.chance(10) ? 0.0f : r.any(0.0f, 3.0f);
    put<float>(t + 0x1e4, reach);
    put<float>(t + 0x1e8, r.chance(40) ? (r.chance(34) ? reach : r.chance(50) ? nextUp(reach) : nextDown(reach)) : r.any(0.0f, 5.0f));
    const float c1cc = r.chance(10) ? 0.0f : r.any(0.0f, 2.0f);
    put<float>(t + 0x1cc, c1cc);
    put<float>(t + 0x1c8, r.chance(40) ? (r.chance(34) ? c1cc : r.chance(50) ? nextUp(c1cc) : nextDown(c1cc)) : r.any(-1.0f, 2.0f));
    c.layerTime0 = r.chance(40) ? (r.chance(34) ? c1cc : r.chance(50) ? nextUp(c1cc) : nextDown(c1cc)) : r.any(-0.5f, 2.5f);
    c.dt = r.chance(5) ? 0.0f : r.range(0.005f, 0.1f);
    t[bot::kWsFlags] = uint8_t(r.next());
    for (float& f : c.solveOut) f = r.chance(10) ? 0.0f : r.any(-3.0f, 3.0f);
    Fill(r, c.anim + 0x538, 0x78);
    for (size_t off : {0x14, 0x18, 0x1c}) put<float>(c.anim + 0x538 + off, r.chance(10) ? 0.0f : r.any(-3.0f, 3.0f));
    for (size_t off : {0x30, 0x34, 0x38}) put<float>(c.xf + off, r.any(-5.0f, 5.0f));
    for (size_t off : {0x00, 0x04, 0x08, 0x10, 0x14, 0x18, 0x20, 0x24, 0x28}) put<float>(c.xf + off, r.range(-1.2f, 1.2f));
    Matrix(r, o.fn<uint8_t*>(0xa019980));
    if (r.chance(2)) {  // the facing and the normal the smallest floats: the slerp's result is one, whose scale 1 / big3 overflows
      const float tiny = r.chance(50) ? 1.4e-45f : -1.4e-45f;
      put<float>(t + 0x1bc, tiny), put<float>(t + 0x1c0, 0.0f), put<float>(t + 0x1c4, 0.0f);
      put<float>(t + 0x1b0, r.chance(50) ? tiny : -tiny), put<float>(t + 0x1b4, 0.0f), put<float>(t + 0x1b8, 0.0f);
    }
    if (r.chance(8)) {  // the bot stands on the target point: the horizontal distance to it is 0
      const float wx = get<float>(t + 0x180), wz = get<float>(t + 0x188);
      const float tx = reach * get<float>(t + 0x1b0) + wx, tz = reach * get<float>(t + 0x1b8) + wz;
      put<float>(c.xf + 0x30, tx), put<float>(c.xf + 0x38, tz);
      put<float>(o.fn<uint8_t*>(0xa019980) + 0x30, tx), put<float>(o.fn<uint8_t*>(0xa019980) + 0x38, tz);
    }
  };


  const auto bitsF = [](uint32_t b) { float f; std::memcpy(&f, &b, 4); return f; };
  // A float next to `ref` (the reference and its neighbours).
  const auto around = [&](float ref) { const uint64_t k = r.next() % 3; return k == 0 ? ref : k == 1 ? nextUp(ref) : nextDown(ref); };
  // A unit quaternion at p (x y z w) in c.pose or the anim's frame root block, or one of other kinds.
  const auto quatAt = [&](uint8_t* p, int kind) {
    float q[4];
    switch (kind) {
      case 0: q[0] = r.chance(50) ? 0.0f : -0.0f, q[1] = r.chance(50) ? 0.0f : -0.0f, q[2] = r.chance(50) ? 0.0f : -0.0f, q[3] = 1.0f; break;  // the identity
      case 1: {
        for (float& f : q) f = r.range(-1.0f, 1.0f);
        const float len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        for (float& f : q) f /= len;
        break;
      }
      default: for (float& f : q) f = r.any(-1.5f, 1.5f);
    }
    std::memcpy(p, q, 16);
  };
  // ---- the Settle's world (0x891f90): the anim's pose, the actor's scale and the lift +0x1e0 ----
  const auto settleWorld = [&](uint8_t* t) {
    Fill(r, c.pose, sizeof c.pose);
    const uint64_t mode = r.next() % 100;
    uint8_t* q0 = c.pose + 4;
    uint8_t* q1 = c.pose + 0x24;
    float* tr0 = reinterpret_cast<float*>(c.pose + 0x14);
    float* tr1 = reinterpret_cast<float*>(c.pose + 0x34);
    const auto few = [&](float lo, float hi) { return r.chance(5) ? r.any(lo, hi) : r.range(lo, hi); };
    for (int j = 0; j < 3; ++j) tr0[j] = few(-1.0f, 1.0f), tr1[j] = few(-1.0f, 1.0f);
    if (mode < 20) {  // both rotations the identity: the point's length is the translation z's, around 0.02
      quatAt(q0, 0), quatAt(q1, 0);
      tr1[2] = r.chance(60) ? 0.0f : r.chance(50) ? -0.0f : few(0.0f, 0.05f);
      if (r.chance(50)) tr0[0] = tr0[1] = 0.0f;
      tr0[2] = r.chance(70) ? around(0.02f - (tr1[2] > 0.0f ? tr1[2] : 0.0f)) : r.chance(50) ? around(0.0f) : few(0.0f, 0.1f);
      if (r.chance(35)) tr0[2] = -tr0[2];
    } else if (mode < 32) {  // the rotated up axis vanishes: qi has the norm 1 / |q1 q0|, so row 2 of its matrix has the squared length 1e-15 for |q1 q0|^2 = 1e15^(1/2)
      quatAt(q0, r.chance(50) ? 0 : 1);
      float q[4];
      for (float& f : q) f = r.range(-1.0f, 1.0f);
      if (r.chance(30)) q[1] = q[2] = q[3] = 0.0f, q[0] = 1.0f;
      const float len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
      const float lam = 5623.4131f * (1.0f + r.range(-3e-6f, 3e-6f));  // 1e15^(1/4)
      for (float& f : q) f = f / len * lam;
      std::memcpy(q1, q, 16);
      if (r.chance(40)) tr1[2] = few(0.0f, 0.5f);
    } else if (mode < 75) {
      quatAt(q0, 1), quatAt(q1, 1);
    } else if (mode < 85) {
      quatAt(q0, r.chance(50) ? 0 : 1), quatAt(q1, r.chance(50) ? 0 : 1);
    } else {
      quatAt(q0, 2), quatAt(q1, r.chance(50) ? 2 : 1);
    }
    if (r.chance(10)) tr1[2] = r.chance(50) ? 0.0f : -0.0f;
    if (r.chance(4)) tr1[2] = std::nanf("");
    for (size_t at : {0x70, 0x74, 0x78}) put<float>(c.xf + at, r.chance(60) ? 1.0f : r.chance(97) ? r.range(0.2f, 3.0f) : r.any(-1.0f, 1.0f));
    put<const void*>(c.actor, r.chance(88) ? c.xf : nullptr);
    put<float>(t + 0x1e0, r.chance(10) ? r.any(-0.5f, 1.0f) : r.chance(15) ? 0.0f : r.range(0.0f, 1.0f));
  };

  // ---- the Hold's world (0x895380), on top of carryFields: the clip's window and time, the contact object, the physics body, the mover's direction and the triangle ----
  const auto holdWorld = [&](uint8_t* t) {
    const bool zero = r.chance(8);  // everything at 0: the ties of the comparisons of 0
    // The frame root block: the translation and the rotation (a quaternion of unit length, mostly).
    uint8_t* blk = c.anim + 0x538;
    quatAt(blk + 4, r.chance(70) ? 1 : r.chance(50) ? 0 : 2);
    // The clip's window c .. e and the share's thresholds.
    float cc, e;
    const uint64_t wm = r.next() % 100;
    if (wm < 30) {  // a window of 1e-4 and its neighbours: c a multiple of 2^-37 so that e - c is exact
      cc = float(r.next() % 4096) * std::ldexp(1.0f, -37);
      const float th = 1e-4f, want = around(th);
      e = cc + want;
      for (float cand : {e, nextUp(e), nextDown(e), nextUp(nextUp(e)), nextDown(nextDown(e))})
        if (cand - cc == want) { e = cand; break; }
      if (r.chance(30)) e = cc - (e - cc);
    } else if (wm < 45) {
      cc = r.range(0.0f, 2.0f), e = r.chance(50) ? cc : cc + r.range(-1e-4f, 1e-4f);
    } else if (wm < 52) {
      cc = r.any(-1.0f, 2.0f), e = r.any(-1.0f, 2.0f);
    } else {
      cc = r.range(0.0f, 2.0f), e = cc + r.range(-0.5f, 2.0f);
    }
    float Z;
    switch (r.next() % 14) {
      case 0: Z = std::nanf(""); break;
      case 1: Z = -1.0f; break;
      case 2: case 3: Z = 0.0f; break;
      case 4: Z = -0.0f; break;
      case 5: Z = nextUp(0.0f); break;
      case 6: Z = nextDown(0.0f); break;
      case 7: Z = around(cc); break;
      case 8: Z = around(e); break;
      default: Z = r.range(0.0f, 2.0f);
    }
    float tm;
    const float refs[3] = {cc, e, Z};
    if (r.chance(65)) tm = around(refs[r.next() % 3]);
    else tm = r.range(-0.5f, 2.5f);
    if (r.chance(3)) tm = std::nanf("");
    if (zero) Z = r.range(0.0f, 1.0f), tm = Z + 0.5f;
    put<float>(t + 0x1cc, cc), put<float>(t + 0x1d0, e), put<float>(t + 0x1dc, Z);
    c.layerTime0 = tm;
    // +0x1d8 against +0x1dc: the span, around 1e-10 when Z is zero.
    float d8;
    if ((Z == 0.0f) && r.chance(50)) d8 = (r.chance(50) ? 1.0f : -1.0f) * around(bitsF(0x2edbe6ffu));
    else if (zero || r.chance(10)) d8 = Z;
    else d8 = r.chance(10) ? r.any(-1.0f, 3.0f) : r.range(-1.0f, 3.0f);
    put<float>(t + 0x1d8, d8);
    // The flags, the velocity, the wall's normal.
    t[bot::kWsFlags] = uint8_t(r.next());
    t[0x1f1] = uint8_t(r.next());
    if (zero) t[0x1f1] = uint8_t((t[0x1f1] | 1) & (r.chance(70) ? 0xfd : 0xff));
    for (size_t off : {0x18c, 0x190, 0x194}) put<float>(t + off, r.chance(12) ? 0.0f : r.any(-1.0f, 1.0f));
    // The contact object and the physics component.
    Fill(r, c.contact, sizeof c.contact);
    switch (r.next() % 10) {
      case 0: put<uint16_t>(c.contact + 8, 1); break;
      case 1: case 2: case 3: case 4: put<uint16_t>(c.contact + 8, 4); break;
      case 5: put<uint16_t>(c.contact + 8, 0); break;
      default: put<uint16_t>(c.contact + 8, uint16_t(r.next()));
    }
    for (size_t off = 0x3c; off <= 0x58; off += 4) put<float>(c.contact + off, r.chance(10) ? 0.0f : r.any(-3.0f, 3.0f));
    put<uint64_t>(t + 0xd0, r.chance(70) ? uint64_t(reinterpret_cast<uintptr_t>(c.contact)) : 0);
    Fill(r, t + 0xd8, 16);
    for (size_t off : {0xec, 0xf0, 0xf4}) put<float>(t + off, r.chance(10) ? 0.0f : r.any(-3.0f, 3.0f));
    put<const void*>(c.cache + 0x108, r.chance(85) ? c.comp : nullptr);
    c.paused = r.chance(15), c.body = r.next();
    Matrix(r, c.bodyMatrix);
    if (r.chance(10)) std::memset(c.bodyMatrix, 0, 64), put<float>(c.bodyMatrix + 0, 1.0f), put<float>(c.bodyMatrix + 20, 1.0f), put<float>(c.bodyMatrix + 40, 1.0f), put<float>(c.bodyMatrix + 60, 1.0f);
    {
      float u[3] = {r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)};
      const float len = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
      for (float& f : u) f /= len;
      if (r.chance(15)) u[0] = 0.0f, u[1] = 1.0f, u[2] = 0.0f;
      if (r.chance(8)) for (float& f : u) f = r.any(-1.0f, 1.0f);
      std::memcpy(c.up, u, 12);
    }
    for (auto& v : c.tri) for (float& f : v) f = r.any(-3.0f, 3.0f);
    c.triOk = r.chance(75);
    if (zero || r.chance(12)) {
      // The contact point on the actor, the body's matrix the identity and the mover's direction up: the way to the point is 0 (zero: all at 0) or 0.07 m along x
      // (the three triangle points equal, 0.07 m off: the centre near the 0.07 cap).
      std::memset(c.bodyMatrix, 0, 64), put<float>(c.bodyMatrix + 0, 1.0f), put<float>(c.bodyMatrix + 20, 1.0f), put<float>(c.bodyMatrix + 40, 1.0f), put<float>(c.bodyMatrix + 60, 1.0f);
      float p0[3] = {};
      if (!zero) for (float& f : p0) f = r.range(-2.0f, 2.0f);
      for (int j = 0; j < 3; ++j) put<float>(t + 0xec + 4 * j, p0[j]);
      put<const void*>(c.actor, c.xf);
      for (size_t off : {0x30, 0x34, 0x38}) put<float>(c.xf + off, zero ? 0.0f : p0[(off - 0x30) / 4] + r.range(-0.3f, 0.3f));
      c.up[0] = 0.0f, c.up[1] = 1.0f, c.up[2] = 0.0f;
      const float off = zero ? 0.0f : (r.chance(50) ? 1.0f : -1.0f) * around(0.07f);
      for (auto& v : c.tri) v[0] = p0[0] + off, v[1] = p0[1], v[2] = p0[2];
      if (zero) c.paused = false, put<const void*>(c.cache + 0x108, c.comp);
    }
  };

  // ---- 0x891ec0: the params constructor, on garbage (>= 100,000 cases) ----
  const int nCtor = n < 100000 ? n : 100000;
  for (int i = 0; i < nCtor; ++i) {
    alignas(16) uint8_t a[bot::kWallFlopParamsSize], b[bot::kWallFlopParamsSize];
    Fill(r, a, sizeof a);
    std::memcpy(b, a, sizeof a);
    o_ctor(a);
    bot::WallFlopParamsInit(b);
    // The bytes the constructor leaves: +0x1d .. +0x20, +0x23, +0x8c bits 2 .. 7, +0x8d .. +0x8f.
    for (size_t off : {0x1d, 0x1e, 0x1f, 0x20, 0x23, 0x8d, 0x8e, 0x8f}) a[off] = b[off] = 0;
    a[0x8c] &= 3, b[0x8c] &= 3;
    k.eq_bytes({a, sizeof a}, {b, sizeof b}, "0x891ec0 params constructor", i);
  }

  const auto reset = [&] {
    c.log[0].clear(), c.log[1].clear(), c.stateCalls[0] = c.stateCalls[1] = 0, c.rootCalls[0] = c.rootCalls[1] = 0, c.layerTime = c.layerTime0;
  };
  const auto same = [&](const char* what, int i) {
    Mut a = c.m, b = mO;
    Canon(reinterpret_cast<uint8_t*>(&a), sizeof a), Canon(reinterpret_cast<uint8_t*>(&b), sizeof b);
    k.eq_bytes({a.st, sizeof a.st}, {b.st, sizeof b.st}, what, i);
    k.eq_bytes({a.mover, sizeof a.mover}, {b.mover, sizeof b.mover}, what, i);
    k.eq_bytes({c.log[0].data(), c.log[0].size()}, {c.log[1].data(), c.log[1].size()}, what, i);
  };
  const auto run = [&](const char* what, int i, auto&& original, auto&& ported) {
    reset();
    original();
    mO = c.m, c.m = m0;
    ported();
    same(what, i);
  };
  for (int i = 0; i < n; ++i) {
    // ---- the case's world ----
    Fill(r, c.actor, sizeof c.actor), Fill(r, c.xf, sizeof c.xf), Fill(r, c.inst, sizeof c.inst), Fill(r, c.config, sizeof c.config);
    Fill(r, c.slotRec, sizeof c.slotRec), Fill(r, c.manager, 0x40), Fill(r, c.m.mover, sizeof c.m.mover), Fill(r, c.m.st, sizeof c.m.st);
    put<const void*>(c.m.mover, c.moverVt);
    for (size_t off : {0x20, 0x24, 0x28}) put<float>(c.xf + off, r.any(-2.0f, 2.0f));
    put<float>(c.xf + 0x78, r.chance(50) ? r.any(0.2f, 3.0f) : r.any(-1.0f, 1.0f));
    put<const void*>(c.actor, r.chance(88) ? c.xf : nullptr);
    put<uint16_t>(c.actor + 0x88, uint16_t(r.chance(40) ? 0 : r.chance(50) ? 1 : r.next()));
    c.hasWall = r.chance(75), c.hasInst = r.chance(88), c.hasSlot = r.chance(60), c.hasTarget = r.chance(85);
    put<const void*>(c.wall, r.chance(80) ? c.wallXf : nullptr);
    Matrix(r, c.wallXf);
    Matrix(r, o.fn<uint8_t*>(0xa019980));
    put<const void*>(c.hitReact + 0x310, r.chance(80) ? c.config : nullptr);
    put<const void*>(c.cache + 0xe8, c.obj8);
    put<float>(c.manager + 0xd98, r.any(-2.0f, 2.0f));
    put<uint32_t>(c.inst + 4, r.chance(35) ? 0x2000000u : uint32_t(r.next()));
    put<const void*>(c.inst + 0x50, c.tagObj);
    c.inst[0x36c] = uint8_t(r.chance(50) ? 0 : r.chance(50) ? 1 : r.next());
    c.requestHandle = r.chance(85) ? kLive : r.chance(50) ? 0 : int32_t(r.next());
    c.baseByte = uint8_t(r.next()), c.baseWord = uint32_t(r.next());
    c.state[0] = uint32_t(r.next()), c.state[1] = r.chance(40) ? c.state[0] : uint32_t(r.next());
    startWorld(true);

    // ---- 0x892850: OnEnter ----
    uint8_t* p = c.params;
    Fill(r, p, sizeof c.params);
    for (size_t off = 0x24; off < 0x84; off += 4) put<float>(p + off, r.any(-5.0f, 5.0f));
    put<uint32_t>(p + 0x24, r.chance(20) ? 0 : uint32_t(r.next()));
    put<uint32_t>(p + 0x88, r.chance(25) ? 1 : r.chance(25) ? 2 : r.chance(20) ? 0 : r.chance(50) ? 3 : uint32_t(r.next()));
    p[0x8c] = uint8_t(r.next());
    float* normal = reinterpret_cast<float*>(p + bot::kWfNormal);
    if (r.chance(20)) normal[0] = normal[2] = 0.0f;                             // a flat wall: the horizontal normal is 0
    else if (r.chance(15)) normal[2] = r.chance(50) ? normal[0] : -normal[0];     // the two components of equal magnitude
    float* vel = reinterpret_cast<float*>(p + bot::kWfVelocity);
    if (r.chance(35)) for (int j = 0; j < 3; ++j) vel[j] = r.chance(30) ? 0.0f : r.any(-2e-4f, 2e-4f);  // a velocity at the 1e-4 threshold
    if (r.chance(15)) {  // exactly on the threshold and the floats next to it on both sides
      const float t = 1e-4f, edge[3] = {t, std::nextafter(t, 1.0f), std::nextafter(t, 0.0f)};
      const float v = edge[r.next() % 3];
      vel[r.next() % 3] = r.chance(50) ? v : -v;
    }
    put<float>(p + 0x60, r.any(-12.0f, 12.0f));
    uint8_t* s = c.m.st;
    put<const void*>(s + bot::kWsActor, c.actor), put<const void*>(s + bot::kWsCache, c.cache), put<const void*>(s, c.stVt);
    put<uint16_t>(c.actor + 8, uint16_t(r.next())), put<uint32_t>(c.actor + 0xc, uint32_t(r.next()));
    m0 = c.m;
    run("0x892850 OnEnter", i, [&] { o_enter(c.m.st, p); }, [&] { bot::WallFlopEnter(c.m.st, p, port); });
    {
      const uint8_t fl = mO.st[bot::kWsFlags];
      stillCases += fl & 1, dotZero += (fl & 4) != 0, tagsDiffer += c.hasInst && c.state[0] != c.state[1], wallCases += c.hasWall;
      defaultCases += c.hasWall && !get<const uint8_t*>(c.wall), slotCases += c.hasSlot, mode1 += get<uint32_t>(p + 0x88) == 1, mode2 += get<uint32_t>(p + 0x88) == 2;
      noTransform += !get<const uint8_t*>(c.actor), normalFlat += normal[0] == 0.0f && normal[2] == 0.0f;
    }

    // ---- 0x893080 on a state of its own (the velocity only, and all) ----
    Fill(r, c.m.st, sizeof c.m.st);
    Matrix(r, c.m.st + bot::kWsMatrix);
    for (size_t off = 0x138; off < 0x1c8; off += 4) put<float>(c.m.st + off, r.any(-5.0f, 5.0f));
    m0 = c.m;
    const uint8_t all = uint8_t(r.chance(70));
    run("0x893080 to local", i, [&] { o_local(c.m.st, all); }, [&] { bot::WallFlopToLocal(c.m.st, all != 0); });

    // ---- 0x893ce0: the start on a state of its own ----
    startWorld(false);
    Fill(r, c.m.st, sizeof c.m.st);
    {
      uint8_t* t = c.m.st;
      put<const void*>(t, c.stVt), put<const void*>(t + bot::kWsActor, c.actor), put<const void*>(t + bot::kWsCache, c.cache);
      put<uint32_t>(t + bot::kWsClass, r.chance(15) ? 0u : uint32_t(r.next()));
      put<uint32_t>(t + bot::kWsMode, r.chance(25) ? 1u : r.chance(25) ? 0u : r.chance(30) ? 2u : r.chance(50) ? 3u : uint32_t(r.next()));
      t[0x7a] = uint8_t(r.chance(50) ? 8 : r.chance(50) ? 0 : r.next());
      for (size_t off : {0x180, 0x184, 0x188}) put<float>(t + off, r.any(-5.0f, 5.0f));
      for (size_t off : {0x1b0, 0x1b8}) put<float>(t + off, r.any(-1.0f, 1.0f));
      put<float>(t + 0x1b4, r.chance(75) ? 0.0f : r.any(-1.0f, 1.0f));
      for (size_t off : {0x198, 0x19c, 0x1a0}) put<float>(t + off, r.chance(25) ? 0.0f : r.chance(10) ? 1e-40f : r.any(-8.0f, 8.0f));
      t[bot::kWsFlags] = uint8_t(r.next());
      if (r.chance(5)) {
        // The way along the normal q = (-nx x dx) / speed at its threshold: a velocity of speed 1 along x (bit 0 of the flags clear), nz = ny = 0, nx the smallest
        // floats of either sign, dx = -1 or 1 (the bot one metre from the point), so that q is +-1.4e-45, +-2.8e-45 or 0.
        put<float>(t + 0x198, 1.0f), put<float>(t + 0x19c, 0.0f), put<float>(t + 0x1a0, 0.0f);
        const float tiny = r.chance(50) ? 1.4e-45f : 2.8e-45f;
        put<float>(t + 0x1b0, r.chance(50) ? tiny : -tiny), put<float>(t + 0x1b4, 0.0f), put<float>(t + 0x1b8, r.chance(50) ? 0.0f : -0.0f);
        put<float>(c.xf + 0x30, get<float>(t + 0x180) + (r.chance(50) ? 1.0f : -1.0f)), put<float>(c.xf + 0x38, get<float>(t + 0x188));
        t[bot::kWsFlags] &= 0xfe;
      }
      if (r.chance(8)) {  // the bot stands on the point the clip ends on: the way to go is 0
        put<float>(t + 0x1b0, 0.0f), put<float>(t + 0x1b8, 0.0f);
        put<float>(c.xf + 0x30, get<float>(t + 0x180)), put<float>(c.xf + 0x38, get<float>(t + 0x188));
      }
    }
    m0 = c.m;
    run("0x893ce0 start", i, [&] { o_start(c.m.st); }, [&] { bot::WallFlopStart(c.m.st, port); });
    startStill += (mO.st[bot::kWsFlags] & 1) != 0;

    // ---- 0x891f90: the Settle on a state of its own ----
    Fill(r, c.m.st, sizeof c.m.st);
    {
      uint8_t* t = c.m.st;
      put<const void*>(t, c.stVt), put<const void*>(t + bot::kWsActor, c.actor), put<const void*>(t + bot::kWsCache, c.cache);
      settleWorld(t);
    }
    m0 = c.m;
    run("0x891f90 Settle", i, [&] { o_settle(c.m.st); }, [&] { bot::WallFlopSettle(c.m.st, port); });
    {
      const float lift = get<float>(c.m.st + 0x1e0);
      settleCases += lift > 0.0f;
    }

    // ---- 0x895380: the Hold on a state of its own ----
    Fill(r, c.m.st, sizeof c.m.st);
    {
      uint8_t* t = c.m.st;
      put<const void*>(t, c.stVt), put<const void*>(t + bot::kWsActor, c.actor), put<const void*>(t + bot::kWsCache, c.cache);
      put<const void*>(c.actor, r.chance(88) ? c.xf : nullptr);
      carryFields(t);
      put<const void*>(c.actor, r.chance(88) ? c.xf : nullptr);
      holdWorld(t);
    }
    m0 = c.m;
    run("0x895380 Hold", i, [&] { o_hold(c.m.st, c.dt); }, [&] { bot::WallFlopHold(c.m.st, c.dt, port); });
    holdFlags80 += (mO.st[bot::kWsFlags] & 0x80) != 0 && (m0.st[bot::kWsFlags] & 0x80) == 0;
    holdEnded += get<float>(mO.st + 0x1dc) == -1.0f && get<float>(m0.st + 0x1dc) != -1.0f;
    holdStill += (m0.st[bot::kWsFlags] & 1) != 0;

    // ---- 0x894a30: the Update ----
    startWorld(false);
    Fill(r, c.m.st, sizeof c.m.st);
    {
      uint8_t* t = c.m.st;
      put<const void*>(t, c.stVt), put<const void*>(t + bot::kWsActor, c.actor), put<const void*>(t + bot::kWsCache, c.cache);
      static const uint8_t kPhases[] = {0, 1, 2, 3, 4, 5, 0x7f, 0x80, 0xff, 0xfd};
      t[0x78] = r.chance(85) ? kPhases[r.next() % 4 + (r.chance(30) ? r.next() % 6 : 0)] : uint8_t(r.next());
      t[0x7a] = uint8_t(r.chance(50) ? 8 : r.chance(50) ? 0 : r.next());
      Matrix(r, t + bot::kWsMatrix);
      for (size_t off : {0x1a4, 0x1a8, 0x1ac}) put<float>(t + off, r.any(-5.0f, 5.0f));
      carryFields(t);
      if (int8_t(t[0x78]) == 1) holdWorld(t);
      settleWorld(t);
    }
    for (float& f : c.sv) f = r.any(-5.0f, 5.0f);
    c.over = r.chance(50);
    const float step = r.any(0.0f, 0.1f);
    m0 = c.m;
    run("0x894a30 Update", i, [&] { o_update(c.m.st, step); }, [&] { bot::WallFlopUpdate(c.m.st, step, port); });
    updatePhase[int8_t(m0.st[0x78]) == 0 ? 0 : int8_t(m0.st[0x78]) == 1 ? 1 : int8_t(m0.st[0x78]) == 3 ? 2 : 3] += 1;
    updateOver += int8_t(m0.st[0x78]) == 3 && c.over;

    // ---- 0x894d30: the phase 0 on a state of its own ----
    startWorld(false);
    Fill(r, c.m.st, sizeof c.m.st);
    {
      uint8_t* t = c.m.st;
      put<const void*>(t, c.stVt), put<const void*>(t + bot::kWsActor, c.actor), put<const void*>(t + bot::kWsCache, c.cache);
      put<const void*>(c.actor, r.chance(88) ? c.xf : nullptr);
      carryFields(t);
      put<const void*>(c.actor, r.chance(88) ? c.xf : nullptr);
    }
    m0 = c.m;
    run("0x894d30 phase 0", i, [&] { o_carry(c.m.st, c.dt); }, [&] { bot::WallFlopCarry(c.m.st, c.dt, port); });
    carryStill += (mO.st[bot::kWsFlags] & 1) != 0;
    carryAgainst += (mO.st[bot::kWsFlags] & 4) != 0;
  }
  std::fprintf(stderr, "%d cases of OnEnter (%d of the constructor); in them: velocity still %llu, forward against the normal %llu, tags differ %llu, wall actor %llu "
               "(default matrix %llu), slot %llu, mode 1 %llu, mode 2 %llu, no transform %llu, flat normal %llu\n",
               n, nCtor, (unsigned long long)stillCases, (unsigned long long)dotZero, (unsigned long long)tagsDiffer, (unsigned long long)wallCases,
               (unsigned long long)defaultCases, (unsigned long long)slotCases, (unsigned long long)mode1, (unsigned long long)mode2, (unsigned long long)noTransform,
               (unsigned long long)normalFlat);
  std::fprintf(stderr, "the start (OnEnter's and its own, %d + %d cases): rate set %llu, clip time set %llu, class request refused %llu, velocity still (own) %llu\n", n, n,
               (unsigned long long)c.ranges, (unsigned long long)c.setTimes, (unsigned long long)c.refused, (unsigned long long)startStill);
  std::fprintf(stderr, "the Update (%d cases): phase 0 %llu, 1 %llu, 3 %llu (clip over %llu), other %llu\n", n, (unsigned long long)updatePhase[0], (unsigned long long)updatePhase[1],
               (unsigned long long)updatePhase[2], (unsigned long long)updateOver, (unsigned long long)updatePhase[3]);
  {
    std::fprintf(stderr, "the Settle (%d cases, and every Update): pose %llu, feet blend %llu, probe %llu, lift above 0 %llu\n", n, (unsigned long long)c.seen[kPose], (unsigned long long)c.seen[kFeet],
                 (unsigned long long)c.seen[kProbe], (unsigned long long)settleCases);
    std::fprintf(stderr, "the Hold (%d cases, and the Updates of phase 1): paused %llu, move data set %llu / cleared %llu, contact freed %llu / made %llu (body %llu), matrix %llu, up %llu, "
                 "triangle %llu; bit 0x80 set %llu, contact given up (+0x1dc = -1) %llu, velocity still %llu\n", n, (unsigned long long)c.seen[kPaused], (unsigned long long)c.seen[kMoveSet],
                 (unsigned long long)c.seen[kMoveClear], (unsigned long long)c.seen[kFree], (unsigned long long)c.seen[kCreate], (unsigned long long)c.seen[kBody],
                 (unsigned long long)c.seen[kMatrix], (unsigned long long)c.seen[kUp], (unsigned long long)c.seen[kTriangle], (unsigned long long)holdFlags80,
                 (unsigned long long)holdEnded, (unsigned long long)holdStill);
  }
  std::fprintf(stderr, "the phase 0 (%d cases): velocity still %llu, facing against the normal %llu\n", n, (unsigned long long)carryStill, (unsigned long long)carryAgainst);
  return k.report();
}
