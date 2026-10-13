// Oracle test of BotStateDeathAnimGame and BotStateDeathAnimLocal (port/bot/death_state.cpp): the original functions from Spider-Man2.exe beside the ports.
//  - 0x823380 (the params), 0x823410 (OnEnter, with 0x32f1720), 0x8238a0 (vf28, with 0x32f1e70 and 0x823c20), 0x823d50 (Update, with 0x32f20e0),
//    0x32f24e0 / 0x32f2530 / 0x32f2590 (the local state's entry, update and gate) on random states, params, configs and callee answers.
//  - Every engine callee is a stub answering from the case, the same answers for both sides, and logs its call; one fake vtable serves every object the
//    functions call through. Compared: the logs, the state's bytes, the mover's flags, the results. The leaf math (0x31297d0 the rotation, 0x311dad0
//    the basis, the TransitionData base 0x3674cd0) is the exe's own.
//  - Objects the exe tests for null before a call that the port leaves to its env ([cache +0x118], [cache +0x130], [cache +0x100], 0x35139d0) are there.
// Needs the game files. Usage: bot_deathstate_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/bot_react.h"
#include "msm2/wam_graph.h"
#include "oracle.h"

using namespace msm2;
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
  bool chance(int pct) { return int(next() % 100) < pct; }
  float unit() { return float(next() >> 40) * (1.0f / 16777216.0f); }
  float range(float lo, float hi) { return lo + (hi - lo) * unit(); }
  // A float of every kind a comparison can meet.
  float any(float lo, float hi) {
    switch (next() % 12) {
      case 0: return 0.0f;
      case 1: return std::nanf("");
      case 2: return -1.0f;
      case 3: return 1.0f;
      default: return range(lo, hi);
    }
  }
};
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
template <class T> T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}

enum Id : uint32_t {
  kNote = 1, kXorshift, kAnimStart, kHitReact, kComponent, kRange, kEventTime, kRootBetween, kCanScale, kAddScaler, kHitPause, kPauseShare, kDirectionTags,
  kSetTag, kTag, kRequest, kSetRate, kSetTime, kNearEnd, kPop, kTurn, kSetTransform, kWebBlanket, kScalerDelta, kRootDelta, kMove, kDefaultMove, kAnimTime,
  kReady, kDead, kGone,
};
using W = bot::DeathStateEnv;
constexpr int32_t kLive = 0x1234;

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t st[0x120] = {}, owner[0x100] = {}, actor[0x100] = {}, cache[0x140] = {}, anim[0x200] = {}, config[0x80] = {}, modsObj[0x80] = {};
  alignas(16) uint8_t mods[4 * 0x40] = {}, mover[0x780] = {}, obj[0x100] = {}, obj100[0x100] = {}, xf[0x90] = {}, inst[0x410] = {}, params[0x88] = {};
  alignas(16) uint8_t comp[0x40] = {}, msg[0x170] = {}, health[0x110] = {}, local[0x100] = {}, vt[0x280] = {}, classInfo[0x20] = {}, damagerActor[0x20] = {};
  bool hasSm = true, hasScaler = false, hasRagdoll = true, hasInst = true, hasMods = true, paused = false, canScale = false, nearEnd = false, hasGame = true;
  bool gone = false, dead = true, ready = true, comps[4] = {};
  uint32_t draws[4] = {}, drawN[2] = {}, damager = 0, scalerHandle = 0, pauseHandle = 0, tagValue = 0, smId = 0, poseTag = 0, blanket[2][2] = {};
  int32_t requests[3] = {}, requestN[2] = {}, startHandle = 0;
  float ranges[3] = {}, eventTime = 0, roots[2][3] = {}, scalerDelta[3] = {}, rootQ[4] = {}, rootT[3] = {}, animTime = 0, poseDir[3] = {};
  int rootN[2] = {};
  bool poseOk = false;
  uint64_t base = 0;
} c;
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
void bytes(int who, const void* p, size_t n) { c.log[who].insert(c.log[who].end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n); }

// ---- the callees' answers, shared by the original's stubs (who 1) and the port's env (who 0) ----
void b_note(int w, uint32_t what, uint32_t arg) { val(w, uint32_t(kNote)), val(w, what), val(w, arg); }
uint32_t b_xorshift(int w) { return val(w, uint32_t(kXorshift)), c.draws[c.drawN[w]++ & 3]; }
void b_animStart(int w, bool mover) {
  val(w, uint32_t(kAnimStart)), val(w, uint8_t(mover));
  put<int32_t>(c.st + bot::kDsAnim, c.startHandle);
}
void b_hitReact(int w, const float* dir, uint32_t damager, bool ok) { val(w, uint32_t(kHitReact)), bytes(w, dir, 12), val(w, damager), val(w, uint8_t(ok)); }
bool b_component(int w, uint32_t rva) {
  val(w, uint32_t(kComponent)), val(w, rva);
  return c.comps[rva == 0xc1e7f60 ? 0 : rva == 0xae511e0 ? 1 : rva == 0xbae3b20 ? 2 : 3];
}
const uint8_t* b_instance(int32_t handle) { return c.hasInst && handle == kLive ? c.inst : nullptr; }
float b_range(int w, bool inst, uint32_t event) {
  val(w, uint32_t(kRange)), val(w, uint8_t(inst)), val(w, event);
  return c.ranges[event == 0x3425fd39 ? 0 : event == 0xa2db0e32 ? 1 : 2];
}
float b_eventTime(int w, uint32_t event) { return val(w, uint32_t(kEventTime)), val(w, event), c.eventTime; }
void b_rootBetween(int w, float t0, float t1, float* out) { val(w, uint32_t(kRootBetween)), val(w, t0), val(w, t1), std::memcpy(out, c.roots[c.rootN[w]++ & 1], 12); }
bool b_canScale(int w, bool inst) { return val(w, uint32_t(kCanScale)), val(w, uint8_t(inst)), c.canScale; }
uint32_t b_addScaler(int w, int32_t h, float xz, float y, float rate) { return val(w, uint32_t(kAddScaler)), val(w, h), val(w, xz), val(w, y), val(w, rate), c.scalerHandle; }
uint32_t b_hitPause(int w, float d, const float* v) { return val(w, uint32_t(kHitPause)), val(w, d), bytes(w, v, 12), c.pauseHandle; }
void b_id(int w, uint32_t id) { val(w, id); }
void b_setTag(int w, uint32_t tag, uint32_t v) { val(w, uint32_t(kSetTag)), val(w, tag), val(w, v); }
uint32_t b_tag(int w, uint32_t tag) { return val(w, uint32_t(kTag)), val(w, tag), c.tagValue; }
int32_t b_request(int w, uint32_t cls, float blend) { return val(w, uint32_t(kRequest)), val(w, cls), val(w, blend), c.requests[c.requestN[w]++ % 3]; }
void b_float(int w, uint32_t id, float v) { val(w, id), val(w, v); }
bool b_nearEnd(int w, float t) { return val(w, uint32_t(kNearEnd)), val(w, t), c.nearEnd; }
void b_pop(int w, bool inst) { val(w, uint32_t(kPop)), val(w, uint8_t(inst)); }
void b_turn(int w, uint32_t tag) { val(w, uint32_t(kTurn)), val(w, tag); }
void b_setTransform(int w, const void* m) { val(w, uint32_t(kSetTransform)), bytes(w, m, 64); }
void b_move(int w, const float* delta, const float* facing, float dt) { val(w, uint32_t(kMove)), bytes(w, delta, 12), bytes(w, facing, 12), val(w, dt); }

// ---- the original's stubs ----
MSABI const uint8_t* s_handleComponent(const uint8_t* h) {  // 0x29bd7b0
  if (h == c.owner + 0xc4) return c.hasSm ? c.comp : nullptr;
  if (h == c.st + 0xe4) return c.hasScaler ? c.comp : nullptr;
  return c.hasRagdoll ? c.comp : nullptr;  // the game state's +0xe0
}
MSABI const uint8_t* s_find(const uint8_t*, const uint8_t* key) {  // 0x29bd860 / 0x29bea20
  const uint32_t rva = uint32_t(reinterpret_cast<uint64_t>(key) - c.base);
  if (rva == 0xadf08f0 || rva == 0xc1e8aa0) return c.comp;
  return b_component(1, rva) ? c.comp : nullptr;
}
MSABI void s_baseEnter(void*, void*) { b_note(1, W::kBaseEnter, 0); }
MSABI uint32_t s_xorshift() { return b_xorshift(1); }
MSABI const uint8_t* s_modEntry(const uint8_t*, uint32_t i) { return c.mods + size_t(i) * 0x40; }
MSABI void s_register(void*, uint64_t event, void*, uint32_t) { b_note(1, event == 1 ? W::kRegisterRagdoll : event == 2 ? W::kRegisterDamageA : W::kRegisterDamageB, 0); }
MSABI const uint8_t* s_instance(void*, int32_t handle) { return b_instance(handle); }
MSABI uint8_t s_canScale(void*, const uint8_t* inst) { return b_canScale(1, inst != nullptr); }
MSABI void s_scalerInit(void*) {}
MSABI const uint8_t* s_addScaler(void*, void*, const uint8_t* buf) {
  static uint8_t out[0x20];
  put<uint32_t>(out + 0x1c, b_addScaler(1, get<int32_t>(buf), get<float>(buf + 4), get<float>(buf + 8), get<float>(buf + 0xc)));
  return out;
}
MSABI uint32_t* s_hitPause(uint32_t* out, void*, float duration, const float* v, uint8_t) { return *out = b_hitPause(1, duration, v), out; }
MSABI uint32_t* s_machineId(void*, uint32_t*) { return &c.smId; }
MSABI uint8_t* s_message(void*, uint32_t hash) {
  if (hash == 0xa1b36bc4) b_id(1, kWebBlanket);
  else b_note(1, hash == 0xf99b3a5d ? W::kDeathStart : hash == 0x33b7c4b7 ? W::kDeathFinished : hash == 0x66913b32 ? W::kDeathComplete : 0u, 0);
  return c.msg;
}
MSABI void s_actor351fd40(void*) { b_note(1, W::kActor351fd40, 0); }
MSABI void s_obj118(void*) { b_note(1, W::kObj118, 0); }
MSABI uint8_t s_paused(void*) { return c.paused; }
MSABI void s_scalerDelta(void*, float* delta, void*) { b_id(1, kScalerDelta), std::memcpy(delta, c.scalerDelta, 12); }
MSABI void s_rootDelta(void*, uint8_t* block) { b_id(1, kRootDelta), std::memcpy(block + 4, c.rootQ, 16), std::memcpy(block + 0x14, c.rootT, 12); }
MSABI void s_setRate(void*, float rate, int) { b_float(1, kSetRate, rate); }
MSABI void s_setTime(void*, float t, int) { b_float(1, kSetTime, t); }
MSABI uint8_t s_nearEnd(void*, float t, int) { return b_nearEnd(1, t); }
MSABI void s_destroy(void*) { b_note(1, W::kDestroy, 0); }
MSABI void s_directionTags(void*, void*, void*) { b_id(1, kDirectionTags); }
MSABI void s_setTag(void*, uint32_t tag, uint32_t v) { b_setTag(1, tag, v); }
MSABI uint32_t s_tag(void*, uint32_t tag) { return b_tag(1, tag); }
MSABI int32_t* s_request(void*, int32_t* out, uint32_t cls, uint32_t, float blend, uint64_t) { return *out = b_request(1, cls, blend), out; }
MSABI float s_range(void*, const uint8_t* inst, uint32_t event) { return b_range(1, inst != nullptr, event); }
MSABI float s_eventTime(void*, uint32_t event, int) { return b_eventTime(1, event); }
MSABI void s_pop(void*, void*, const uint8_t* inst) { b_pop(1, inst != nullptr); }
MSABI void s_turn(void*, void*, uint32_t tag, int) { b_turn(1, tag); }
MSABI const uint8_t* s_resolve(const uint8_t*) { return c.damagerActor; }  // 0x28a8970
MSABI void s_pauseShare(void*, uint32_t) { b_id(1, kPauseShare); }
MSABI void s_setTransform(void*, const void* m) { b_setTransform(1, m); }
MSABI uint32_t* s_damagerId(void*, uint32_t* out) { return *out = c.damager, out; }
MSABI uint32_t s_poseTag(void*) { return c.poseTag; }
MSABI void s_poseSet(void*, uint32_t v, uint8_t flag) { c.poseOk = v == c.poseTag && flag == 1; }
MSABI void s_poseDir(void*, const float* dir, int) { std::memcpy(c.poseDir, dir, 12); }
MSABI void s_poseDamager(void*, uint32_t damager) { b_hitReact(1, c.poseDir, damager, c.poseOk); }
MSABI void s_rootBetween(void*, void*, uint8_t* out, float t0, float t1) { b_rootBetween(1, t0, t1, reinterpret_cast<float*>(out + 0x14)); }
MSABI void s_attacker(void*, void*) {
  if (c.obj100[0x98] & 1) b_note(1, W::kFlag100, 0);
  b_note(1, W::kAttacker, 0);
}
MSABI const uint8_t* s_mover35139d0(void*) { return c.comp; }
MSABI void s_mover3534390(void*, uint32_t arg, uint8_t, uint8_t) { b_note(1, W::kMover3534390, arg); }
MSABI const uint8_t* s_game(void*) { return c.hasGame ? c.st : nullptr; }  // 0x3675a30
MSABI float s_animTime(void*, int) { return b_id(1, kAnimTime), c.animTime; }
MSABI void s_ragdollPrepare(void*) {}
MSABI uint8_t s_ragdollReady(void*) { return b_id(1, kReady), c.ready; }
MSABI void s_nothing(void*) {}
MSABI const uint8_t* s_classInfo() { return c.classInfo; }
// The fake vtable's slots.
MSABI uint8_t v_slot8(void*) { return b_id(1, kGone), c.gone; }
MSABI uint8_t v_slot10(const uint8_t* self) {
  if (self == c.health) return b_id(1, kDead), c.dead;
  return b_note(1, W::kAnimSetVf10, 0), 0;
}
MSABI void v_defaultMove(void*, float dt) { b_float(1, kDefaultMove, dt); }
MSABI void v_move(void*, const float* delta, const float* facing, float dt, uint8_t) { b_move(1, delta, facing, dt); }
MSABI void v_animStart(void*, void*, const void* mover) { b_animStart(1, mover != nullptr); }
MSABI void v_vf29(void*, void*) { b_note(1, W::kVf29, 0); }
MSABI const uint8_t* v_mods(void*) { return c.hasMods ? c.modsObj : nullptr; }
MSABI void v_vf46(void*, int) { b_note(1, W::kMoverVf46, 0); }
MSABI void v_vf65(void*) { b_note(1, W::kConfigVf65, 0); }
MSABI void v_vf71(void*, float) { b_note(1, W::kConfigVf71, 0); }

struct Port final : bot::DeathStateEnv {
  bool config = true, movable = true, mover = true;
  void Note(uint32_t what, uint32_t arg) override { b_note(0, what, arg); }
  bool Machine() override { return c.hasSm; }
  bool HitPaused() override { return c.paused; }
  uint32_t Xorshift() override { return b_xorshift(0); }
  bool Config() override { return config; }
  const uint8_t* DeathMods(uint32_t* count) override { return *count = get<uint32_t>(c.modsObj + 0x68), c.hasMods ? c.mods : nullptr; }
  uint8_t* Mover() override { return mover ? c.mover : nullptr; }
  bool Movable() override { return movable; }
  void AnimStart() override { b_animStart(0, true); }
  uint32_t DamagerId(const uint8_t*) override { return c.damager; }
  void HitReactPose(const float* dir, uint32_t damager) override { b_hitReact(0, dir, damager, true); }
  const uint8_t* Component(uint32_t rva) override { return b_component(0, rva) ? c.comp : nullptr; }
  const uint8_t* Instance(int32_t handle) override { return b_instance(handle); }
  float EventRange(const uint8_t* inst, uint32_t event) override { return b_range(0, inst != nullptr, event); }
  float EventTime(uint32_t event) override { return b_eventTime(0, event); }
  void RootBetween(const uint8_t*, float t0, float t1, float* out) override { b_rootBetween(0, t0, t1, out); }
  const uint8_t* Transform() override { return get<const uint8_t*>(c.actor); }
  bool CanScale(const uint8_t* inst) override { return b_canScale(0, inst != nullptr); }
  uint32_t AddScaler(int32_t h, float xz, float y, float rate) override { return b_addScaler(0, h, xz, y, rate); }
  uint32_t HitPause(float d, const float* v) override { return b_hitPause(0, d, v); }
  void PauseShare() override { b_id(0, kPauseShare); }
  void DirectionTags() override { b_id(0, kDirectionTags); }
  void SetTag(uint32_t tag, uint32_t v) override { b_setTag(0, tag, v); }
  uint32_t Tag(uint32_t tag) override { return b_tag(0, tag); }
  int32_t Request(uint32_t cls, float blend) override { return b_request(0, cls, blend); }
  void SetRate(float rate) override { b_float(0, kSetRate, rate); }
  void SetTime(float t) override { b_float(0, kSetTime, t); }
  bool NearEnd(float t) override { return b_nearEnd(0, t); }
  void PopToMotion(const uint8_t* inst) override { b_pop(0, inst != nullptr); }
  void Turn(uint32_t tag) override { b_turn(0, tag); }
  void SetTransform(const Mat4& m) override { b_setTransform(0, &m); }
  void WebBlanket(uint32_t a, uint32_t b) override { b_id(0, kWebBlanket), c.blanket[0][0] = a, c.blanket[0][1] = b; }
  bool Scaler() override { return c.hasScaler; }
  void ScalerDelta(float* delta) override { b_id(0, kScalerDelta), std::memcpy(delta, c.scalerDelta, 12); }
  void RootDelta(float* q, float* t) override { b_id(0, kRootDelta), std::memcpy(q, c.rootQ, 16), std::memcpy(t, c.rootT, 12); }
  void Move(const float* delta, const float* facing, float dt) override { b_move(0, delta, facing, dt); }
  void DefaultMove(float dt) override { b_float(0, kDefaultMove, dt); }
};
struct LocalPort final : bot::DeathLocalEnv {
  bool Component(uint32_t rva) override { return b_component(0, rva); }
  const uint8_t* Game() override { return c.hasGame ? c.st : nullptr; }
  bool Gone() override { return b_id(0, kGone), c.gone; }
  const uint8_t* Health() override { return c.health; }
  bool Dead() override { return b_id(0, kDead), c.dead; }
  float AnimTime() override { return b_id(0, kAnimTime), c.animTime; }
  bool NearEnd(float t) override { return b_nearEnd(0, t); }
  bool Ragdoll() override { return c.hasRagdoll; }
  const uint8_t* Transform() override { return get<const uint8_t*>(c.actor); }
  bool RagdollReady() override { return b_id(0, kReady), c.ready; }
};
float PortEventTime(void*) { return b_eventTime(0, bot::kEventAnimRagdoll); }

void Fill(Rng& r, uint8_t* p, size_t n) {
  for (size_t off = 0; off + 8 <= n; off += 8) put<uint64_t>(p + off, r.next());
}
uint8_t Flag(Rng& r) { return uint8_t(r.chance(50) ? 0 : r.chance(80) ? 1 : r.next()); }
// A state's fields a run reads, at random: the flags as flags, the floats of every kind.
void RandomState(Rng& r, uint32_t cls) {
  Fill(r, c.st, sizeof c.st);
  for (size_t off : {0xd0, 0xd2, 0xd3, 0xd4, 0xd5, 0xd7, 0xd8, 0xd9, 0xda, 0xdb, 0xdc, 0xdd, 0xf0, 0xf1, 0x104, 0x105, 0x106, 0x112, 0x11c}) c.st[off] = Flag(r);
  c.st[0xd6] = uint8_t(r.chance(40) ? 0xff : r.chance(80) ? r.next() % 5 : r.next());
  put<uint32_t>(c.st + 0xbc, cls);
  put<uint32_t>(c.st + 0xc0, r.chance(60) ? 0 : uint32_t(r.next()));
  put<int32_t>(c.st + 0xc4, int32_t(r.next() % 6));
  put<float>(c.st + 0xc8, r.any(0.2f, 2.0f));
  put<float>(c.st + 0xcc, r.any(-0.2f, 0.3f));
  put<int32_t>(c.st + bot::kDsAnim, r.chance(40) ? kLive : r.chance(50) ? 0 : int32_t(r.next()));
  for (size_t off : {0xf4, 0xf8, 0x100}) put<float>(c.st + off, r.any(-2.0f, 2.0f));
  put<float>(c.st + 0xfc, r.any(-1.0f, 3.0f));
  put<uint32_t>(c.st + 0x114, r.chance(60) ? 0xffffffffu : uint32_t(r.next()));
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return std::fprintf(stderr, "usage: bot_deathstate_oracle <recordings> <test set> [cases]\n"), 2;
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"bot_deathstate_oracle"};
  Rng r(47);
  c.base = reinterpret_cast<uint64_t>(o.exe.base);
  const struct {
    uint64_t rva;
    const void* stub;
  } patches[] = {
      {0x29bd7b0, (const void*)&s_handleComponent}, {0x29bd860, (const void*)&s_find},        {0x29bea20, (const void*)&s_find},
      {0x32e8060, (const void*)&s_baseEnter},       {0x307ec20, (const void*)&s_xorshift},    {0x38fec60, (const void*)&s_modEntry},
      {0x367ac10, (const void*)&s_register},        {0x28b6720, (const void*)&s_instance},    {0x336d760, (const void*)&s_canScale},
      {0x336d100, (const void*)&s_scalerInit},      {0x28a42c0, (const void*)&s_addScaler},   {0x342a450, (const void*)&s_hitPause},
      {0x29ba730, (const void*)&s_machineId},       {0x2a3eea0, (const void*)&s_message},     {0x351fd40, (const void*)&s_actor351fd40},
      {0x354e070, (const void*)&s_obj118},          {0x342a180, (const void*)&s_paused},      {0x336d540, (const void*)&s_scalerDelta},
      {0x425ee0, (const void*)&s_rootDelta},        {0x28ce590, (const void*)&s_setRate},     {0x28ce660, (const void*)&s_setTime},
      {0x28cb900, (const void*)&s_nearEnd},         {0x28a4cf0, (const void*)&s_destroy},     {0x32ceed0, (const void*)&s_directionTags},
      {0x28ce990, (const void*)&s_setTag},          {0x28f3ac0, (const void*)&s_tag},         {0x28c7080, (const void*)&s_request},
      {0x3257000, (const void*)&s_range},           {0x3256ed0, (const void*)&s_eventTime},   {0x32cf790, (const void*)&s_pop},
      {0x32cf730, (const void*)&s_turn},            {0x28a8970, (const void*)&s_resolve},     {0xaf6010, (const void*)&s_pauseShare},
      {0x2cf6980, (const void*)&s_setTransform},    {0x34d2e50, (const void*)&s_damagerId},   {0x69acb0, (const void*)&s_poseTag},
      {0x69cb80, (const void*)&s_poseSet},          {0x69cfd0, (const void*)&s_poseDir},      {0x69caf0, (const void*)&s_poseDamager},
      {0x28cbdd0, (const void*)&s_rootBetween},     {0xa27300, (const void*)&s_attacker},     {0x35139d0, (const void*)&s_mover35139d0},
      {0x3534390, (const void*)&s_mover3534390},    {0x3675a30, (const void*)&s_game},        {0x28cc750, (const void*)&s_animTime},
      {0x32bef40, (const void*)&s_ragdollPrepare},  {0x32beec0, (const void*)&s_ragdollReady}, {0x367dbb0, (const void*)&s_nothing},
      {0x3f5240, (const void*)&s_classInfo},        {0x3f5330, (const void*)&s_classInfo}};
  for (const auto& p : patches) o.exe.patch_jump(p.rva, p.stub);
  // The events the handlers are registered on (ids the game sets at start-up).
  for (const auto& [rva, id] : {std::pair<uint64_t, uint64_t>{0xc26b830, 1}, {0xc26b818, 2}, {0xc26b858, 3}}) put<uint64_t>(o.fn<uint8_t*>(rva), id);
  // The engine's identity transform 0xa019980 (written at start-up), which an actor without a transform gets.
  const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  std::memcpy(o.fn<uint8_t*>(0xa019980), identity, sizeof identity);
  auto o_params = o.fn<MSABI uint8_t* (*)(uint8_t*)>(0x823380);
  auto o_enter = o.fn<MSABI void (*)(uint8_t*, const uint8_t*)>(0x823410);
  auto o_start = o.fn<MSABI void (*)(uint8_t*, const uint8_t*, const uint8_t*)>(0x8238a0);
  auto o_update = o.fn<MSABI void (*)(uint8_t*, float)>(0x823d50);
  auto o_localEnter = o.fn<MSABI void (*)(uint8_t*)>(0x32f24e0);
  auto o_localUpdate = o.fn<MSABI void (*)(uint8_t*)>(0x32f2530);
  auto o_gate = o.fn<MSABI uint8_t (*)(uint8_t*)>(0x32f2590);
  static Port port;
  static LocalPort localPort;
  const std::pair<int, const void*> slots[] = {{8, (const void*)&v_slot8},    {10, (const void*)&v_slot10},     {18, (const void*)&v_defaultMove}, {21, (const void*)&v_move},
                                               {28, (const void*)&v_animStart}, {29, (const void*)&v_vf29},     {38, (const void*)&v_mods},        {46, (const void*)&v_vf46},
                                               {65, (const void*)&v_vf65},    {71, (const void*)&v_vf71}};
  for (const auto& [slot, fn] : slots) put<const void*>(c.vt + slot * 8, fn);
  put<uint32_t>(c.classInfo + 0xc, wam::Crc32Name("BotStateDeathAnimGame"));
  for (uint8_t* obj : {c.config, c.obj, c.health}) put<const void*>(obj, c.vt);
  alignas(16) uint8_t st0[sizeof c.st], stO[sizeof c.st], mover0[sizeof c.mover], moverO[sizeof c.mover];
  const auto wire = [&](uint8_t* s) {
    put<const void*>(s, c.vt), put<const void*>(s + 8, c.owner), put<const void*>(s + 0x18, c.actor), put<const void*>(s + 0x40, c.cache);
  };
  const auto reset = [&] {
    c.log[0].clear(), c.log[1].clear();
    c.drawN[0] = c.drawN[1] = 0, c.requestN[0] = c.requestN[1] = 0, c.rootN[0] = c.rootN[1] = 0;
    std::memset(c.msg, 0, sizeof c.msg), std::memset(c.blanket, 0, sizeof c.blanket);
    c.obj100[0x98] = 0;
  };
  // The state's bytes a run may write, and the mover's flags.
  const auto same = [&](const char* what, int i) {
    k.eq_bytes({c.st + 0x54, 4}, {stO + 0x54, 4}, what, i);
    k.eq_bytes({c.st + 0x60, 0xc}, {stO + 0x60, 0xc}, what, i);
    k.eq_bytes({c.st + 0x78, 0x120 - 0x78}, {stO + 0x78, 0x120 - 0x78}, what, i);
    k.eq_u32(get<uint32_t>(c.mover + 0x154), get<uint32_t>(moverO + 0x154), what, i);
    k.eq_u32(get<uint32_t>(c.mover + 0x77c), get<uint32_t>(moverO + 0x77c), what, i);
    k.eq_bytes({c.log[0].data(), c.log[0].size()}, {c.log[1].data(), c.log[1].size()}, what, i);
  };
  for (int i = 0; i < n; ++i) {
    // ---- the case's world ----
    const uint32_t classes[] = {bot::kClassReactKnockdown, bot::kClassDeath, 0x12345678u, uint32_t(r.next())};
    const uint32_t cls = classes[r.next() % 4];
    Fill(r, c.mods, sizeof c.mods);
    for (int j = 0; j < 4; ++j) {
      uint8_t* e = c.mods + j * 0x40;
      put<uint32_t>(e + 0x14, r.chance(35) ? 0 : r.chance(50) ? cls : uint32_t(r.next()));
      for (size_t off = 0x18; off < 0x30; off += 4) put<float>(e + off, r.any(0.0f, 3.0f));
      e[0x30] = Flag(r), e[0x31] = Flag(r);
    }
    put<uint32_t>(c.modsObj + 0x68, uint32_t(r.next() % 5));
    c.hasMods = r.chance(80), port.config = r.chance(85), port.movable = r.chance(90), port.mover = port.movable || r.chance(70);
    put<const void*>(c.cache + 0x50, c.anim), put<const void*>(c.cache + 0x78, port.config ? c.config : nullptr), put<const void*>(c.cache + 0x98, c.obj);
    put<const void*>(c.cache + 0xe8, port.movable ? c.obj : nullptr), put<const void*>(c.cache + 0xf8, port.mover ? c.mover : nullptr);
    put<const void*>(c.cache + 0x100, c.obj100), put<const void*>(c.cache + 0x118, c.obj), put<const void*>(c.cache + 0x130, c.obj);
    put<const void*>(c.cache + 0xd8, c.health);
    // The actor's transform: rows of any length and kind, a scale of any kind.
    Fill(r, c.xf, sizeof c.xf);
    for (size_t off = 0; off < 0x40; off += 4) put<float>(c.xf + off, r.chance(4) ? std::nanf("") : r.range(-2.0f, 2.0f));
    for (size_t off = 0x70; off < 0x7c; off += 4) put<float>(c.xf + off, r.any(0.2f, 3.0f));
    c.xf[0x5f] = uint8_t(r.chance(70) ? 0 : 1), c.xf[0x8e] = uint8_t(r.next());
    put<const void*>(c.actor, r.chance(85) ? c.xf : nullptr);
    put<uint16_t>(c.actor + 8, uint16_t(r.next())), put<uint32_t>(c.actor + 0xc, uint32_t(r.next())), put<uint16_t>(c.actor + 0x88, uint16_t(r.next() % 2));
    put<uint32_t>(c.inst, r.chance(60) ? bot::kClassReactKnockdown : cls);
    put<float>(c.inst + 0x3f4, r.any(0.0f, 1.0f)), put<float>(c.inst + 0x400, r.any(0.1f, 4.0f));
    put<uint32_t>(c.comp + 0x1c, r.chance(30) ? 0 : uint32_t(r.next()));
    c.hasSm = r.chance(85), c.hasScaler = r.chance(25), c.hasRagdoll = r.chance(80), c.hasInst = r.chance(80), c.paused = r.chance(25);
    c.canScale = r.chance(60), c.nearEnd = r.chance(40), c.hasGame = r.chance(90), c.gone = r.chance(15), c.dead = r.chance(80), c.ready = r.chance(70);
    for (bool& b : c.comps) b = r.chance(40);
    for (uint32_t& d : c.draws) d = uint32_t(r.next());
    for (int32_t& q : c.requests) q = r.chance(50) ? kLive : r.chance(50) ? 0 : int32_t(r.next());
    c.startHandle = r.chance(70) ? kLive : int32_t(r.next() % 3) - 1;
    c.damager = uint32_t(r.next()), c.scalerHandle = uint32_t(r.next()), c.pauseHandle = uint32_t(r.next()), c.poseTag = uint32_t(r.next());
    c.tagValue = r.chance(50) ? bot::kHitDirectionBack : r.chance(50) ? bot::kHitDirectionFront : uint32_t(r.next());
    for (float& v : c.ranges) v = r.any(0.0f, 3.0f);
    c.eventTime = r.any(-0.5f, 2.0f), c.animTime = r.any(0.0f, 2.0f);
    for (auto& t : c.roots)
      for (float& v : t) v = r.chance(15) ? 0.0f : r.any(-3.0f, 3.0f);
    for (float& v : c.scalerDelta) v = r.any(-1.0f, 1.0f);
    for (float& v : c.rootQ) v = r.any(-1.0f, 1.0f);
    for (float& v : c.rootT) v = r.any(-1.0f, 1.0f);
    c.health[0x100] = uint8_t(r.next());
    const float dt = r.any(0.0f, 0.05f);

    // ---- 0x823380: the params ----
    alignas(16) uint8_t pO[0x88], pP[0x88];
    Fill(r, pO, sizeof pO), std::memcpy(pP, pO, sizeof pP);
    o_params(pO);
    bot::DeathParamsInit(pP);
    k.eq_bytes({pP, bot::kDeathParamsSize}, {pO, bot::kDeathParamsSize}, "0x823380 params", i);

    // ---- 0x823410: OnEnter ----
    Fill(r, c.params, sizeof c.params);
    if (r.chance(50)) std::memcpy(c.params, pO, bot::kDeathParamsSize);
    put<uint32_t>(c.params + 0x44, cls);
    put<float>(c.params + 0x50, r.chance(50) ? 1.0f : r.any(0.2f, 2.0f));
    put<float>(c.params + 0x54, r.any(-0.2f, 0.3f));
    for (size_t off : {0x58, 0x5a, 0x5b, 0x5c, 0x5d, 0x5f, 0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x78, 0x79, 0x7a}) c.params[off] = Flag(r);
    put<uint32_t>(c.params + 0x70, r.chance(50) ? 0 : uint32_t(r.next()));
    put<float>(c.params + 0x74, r.chance(40) ? -1.0f : r.any(0.0f, 4.0f));
    Fill(r, c.mover, sizeof c.mover), std::memcpy(mover0, c.mover, sizeof mover0);
    RandomState(r, cls), wire(c.st), std::memcpy(st0, c.st, sizeof st0);
    reset();
    o_enter(c.st, c.params);
    std::memcpy(stO, c.st, sizeof stO), std::memcpy(moverO, c.mover, sizeof moverO);
    std::memcpy(c.st, st0, sizeof st0), std::memcpy(c.mover, mover0, sizeof mover0);
    bot::DeathAnimEnter(c.st, c.params, port);
    same("0x823410 OnEnter", i);

    // ---- 0x8238a0: vf28 ----
    RandomState(r, cls), wire(c.st), std::memcpy(st0, c.st, sizeof st0);
    // The message 0x823c20 writes to is the state machine's: a state with one to send has the machine.
    const bool sendsOnStart = !c.st[0x11c] && get<uint32_t>(c.st + 0x114) != 0xffffffffu && !c.paused;
    const bool hadSm = c.hasSm;
    c.hasSm = c.hasSm || sendsOnStart;
    const bool moverArg = r.chance(85);
    reset();
    o_start(c.st, c.anim, moverArg ? c.obj : nullptr);
    std::memcpy(stO, c.st, sizeof stO), std::memcpy(moverO, c.mover, sizeof moverO);
    c.blanket[1][0] = get<uint32_t>(c.msg + 0x160), c.blanket[1][1] = get<uint32_t>(c.msg + 0x164);
    std::memcpy(c.st, st0, sizeof st0);
    bot::DeathAnimStart(c.st, moverArg, port);
    same("0x8238a0 vf28", i);
    k.eq_u32(c.blanket[0][0], c.blanket[1][0], "0x823c20 message +0x160", i);
    k.eq_u32(c.blanket[0][1], c.blanket[1][1], "0x823c20 message +0x164", i);

    // ---- 0x823d50: Update ----
    RandomState(r, cls), wire(c.st), std::memcpy(st0, c.st, sizeof st0);
    c.hasSm = hadSm || (!c.st[0x11c] && get<uint32_t>(c.st + 0x114) != 0xffffffffu && !c.paused);
    reset();
    o_update(c.st, dt);
    std::memcpy(stO, c.st, sizeof stO);
    c.blanket[1][0] = get<uint32_t>(c.msg + 0x160), c.blanket[1][1] = get<uint32_t>(c.msg + 0x164);
    std::memcpy(c.st, st0, sizeof st0);
    bot::DeathAnimUpdate(c.st, dt, port);
    same("0x823d50 Update", i);
    k.eq_u32(c.blanket[0][0], c.blanket[1][0], "0x823c20 message +0x160 (Update)", i);
    c.hasSm = hadSm;

    // ---- the local state: 0x32f24e0, 0x32f2530, 0x32f2590 ----
    Fill(r, c.local, sizeof c.local);
    put<const void*>(c.local + 0x18, c.actor), put<const void*>(c.local + 0xd8, c.cache);
    reset();
    o_localEnter(c.local);
    bot::DeathLocal l;
    l.delay = r.range(-1.0f, 1.0f), l.eventTime = r.range(0.0f, 1.0f);
    bot::DeathLocalEnter(l, port.Xorshift());
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&l.delay), 4}, {c.local + 0xe0, 4}, "0x32f24e0 delay", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&l.eventTime), 4}, {c.local + 0xe4, 4}, "0x32f24e0 event time", i);
    if (r.chance(50)) l.eventTime = r.any(-1.0f, 2.0f), put<float>(c.local + 0xe4, l.eventTime);
    reset();
    o_localUpdate(c.local);
    bot::DeathLocalUpdate(l, PortEventTime, nullptr);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&l.eventTime), 4}, {c.local + 0xe4, 4}, "0x32f2530 event time", i);
    k.eq_bytes({c.log[0].data(), c.log[0].size()}, {c.log[1].data(), c.log[1].size()}, "0x32f2530 calls", i);
    if (r.chance(60)) l.eventTime = r.any(0.0f, 2.0f), put<float>(c.local + 0xe4, l.eventTime);
    c.st[bot::kDsImpacted] = Flag(r);
    reset();
    const uint8_t gateO = o_gate(c.local);
    const bool gateP = bot::DeathLocalGate(l, localPort);
    k.eq_u32(gateP, gateO, "0x32f2590 gate", i);
    k.eq_bytes({c.log[0].data(), c.log[0].size()}, {c.log[1].data(), c.log[1].size()}, "0x32f2590 calls", i);
  }
  std::fprintf(stderr, "%d cases\n", n);
  return k.report();
}
