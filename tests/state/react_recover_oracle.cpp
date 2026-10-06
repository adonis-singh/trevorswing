// Oracle test of HeroStateReactRecover and HeroStateReactRecoverLocal (port/state/react_recover.cpp) on random states,
// requests, transforms, root motion, clip answers and callee answers. From Spider-Man2.exe as they are: the
// processor's vf10 0x11cae70, OnEnter 0x11cae90, OnExit 0x11caf50, vf15 HeroStateBase 0x119dfd0, the start 0x11cb170 and
// the batch 0x11caff0 (one processor); the driver's vf10 0x11cb300, OnEnter 0x11cb360, CheckTransitions 0x11cb4f0, the
// motion 0x11cb9b0, the action batch 0x11cb5c0 and the update batch 0x11cb6b0 (one driver each). Run real: 0x1456b20,
// Rotate 0x31297d0, 0x3133b60; every other callee is a logging stub. Compares the call logs, the results and the
// processor / driver / combat bytes. DUMP=1 prints the first differing pair of logs.
// Usage: state_react_recover_oracle <recordings dir> <test set file> [cases]
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "msm2/state_react_recover.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))

namespace {

uint64_t rng = 0x5eac7aab1eull;
uint64_t next() {
  uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
bool chance(int pct) { return int(next() % 100) < pct; }
uint32_t fb(float f) { return std::bit_cast<uint32_t>(f); }
float uni(float a, float b) { return a + (b - a) * float((next() >> 40) * 0x1p-24); }
float val(float a, float b) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 8.0f, 1e30f, -1e30f, INFINITY, NAN};
  return chance(3) ? k[next() % 10] : uni(a, b);
}
Vec3 vec(float a, float b) { return {val(a, b), val(a, b), val(a, b)}; }
template <class T> void put(uint8_t* p, uint32_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
template <class T> T get(const uint8_t* p, uint32_t off) { T v; std::memcpy(&v, p + off, sizeof v); return v; }

const uint8_t* base;
alignas(16) uint8_t proc[0x108], drv[0x198], cache[0x380], graph[0x600], mover[0x800], combat[0x800], macro[8],
    group[8], tmObj[8], clipObj[0x410], msg[0x420], msgDef[0x40], tracker[8];
alignas(16) Mat4 actorXf;
struct Actor { const Mat4* xf; uint8_t pad[0x80]; uint16_t count; uint8_t pad2[6]; } actor;
void *procVt[0x20], *drvVt[0x20], *tmVt[0x100], *macroVt[0x10];
const uint8_t msgSlot[3] = {0, 1, 2};

struct Case {
  bool playing, clipLive, group, nearEnd, fall, anim, dropEdge, tracker, msgPresent[3], msgRead[3], mover150;
  uint32_t id, reqHandle, curClip;
  float times[4], tis, since, actorValue, length, msgVals[3][3];
  int timeAt;
  Vec3 trackDelta;
} k;
std::vector<uint32_t> calls[2];
int side;
void add(std::initializer_list<uint32_t> w) { calls[side].insert(calls[side].end(), w); }
void addVec(const Vec3& v) { add({fb(v.x), fb(v.y), fb(v.z)}); }
float graphTime() { return k.times[k.timeAt++ % 4]; }
int slotOf(uint32_t h) { return h == 0xcb86ef8f ? 0 : h == 0xb37847ee ? 1 : h == 0x7a248ff0 ? 2 : -1; }
bool fieldAlways;

// ---- exe side
MSABI void n_init(void* p) { if (p != proc) std::abort(); add({1}); }
MSABI void n_procFlags(void* p, uint32_t f) { if (p != proc) std::abort(); add({2, f}); }
MSABI const uint32_t* n_stateId(void*, uint32_t* out) { *out = k.id; return out; }
MSABI void n_stateEnter(void* p, const void*) { if (p != proc) std::abort(); add({3}); }
MSABI void n_setRate(void* g, float r, uint64_t z) { if (g != graph || (z & 0xff)) std::abort(); add({4, fb(r)}); }
MSABI const void* n_playing(void* g, uint32_t anim) { if (g != graph) std::abort(); add({5, anim}); return k.playing ? clipObj : nullptr; }
MSABI void n_macroSet(void* m, uint32_t b) { if (m != macro) std::abort(); add({6, b}); }
MSABI void n_macroClear(void* m, uint32_t b) { if (m != macro) std::abort(); add({7, b}); }
MSABI void n_baseExit(void* p) { if (p != proc) std::abort(); add({8}); }
MSABI void n_groupLeave(void* g, uint64_t a, uint64_t b, float c) {
  if (g != group || (a & 0xff) != 1 || (b & 0xff) || c != -1.0f) std::abort();
  add({9});
}
MSABI uint32_t* n_request(void* g, uint32_t* out, uint32_t anim, uint64_t a4, float blend, uint64_t a6) {
  if (g != graph || (a4 & 0xffffffff) || blend != -1.0f || a6) std::abort();
  add({10, anim}); *out = k.reqHandle; return out;
}
MSABI const void* n_lookup(void* reg, uint32_t h) {
  if (reg != base + 0xba9da60) std::abort();
  if (h == k.reqHandle) return k.clipLive ? clipObj : nullptr;
  if (h == 0x5555) return k.curClip ? clipObj + 0x200 : nullptr;
  std::abort();
}
MSABI void n_clipVar(void* c, uint32_t n, uint64_t v) { if (c != clipObj || n != 0x4548da6 || (v & 0xff) != 1) std::abort(); add({11}); }
MSABI void n_groupEnter(void* g, const void* e, uint32_t id, uint32_t anim, uint32_t a, uint32_t b, uint64_t c, uint64_t d) {
  if (g != group || e || a != 0 || b != 1 || (c & 0xff) || (d & 0xff)) std::abort();
  add({12, id, anim});
}
MSABI void n_clock(void* s, const uint8_t* ci, uint32_t kind, float dt) { (void)s; add({13, uint32_t(ci - base), kind, fb(dt)}); }
MSABI bool n_nearEnd(void* g, float w, uint32_t layer) { if (g != graph || layer) std::abort(); add({14, fb(w)}); return k.nearEnd; }
MSABI void n_moverStop(void* m) { if (m != mover) std::abort(); add({15}); }
MSABI const uint8_t* n_field(const uint8_t* def, uint32_t hash) {
  if (def != msgDef + 0x18) std::abort();
  const int s = slotOf(hash);
  if (s < 0) std::abort();
  return fieldAlways || k.msgPresent[s] ? &msgSlot[s] : nullptr;
}
MSABI bool n_msgRead(void* m, uint32_t slot, void* dst, uint32_t size) {
  if (m != msg || slot > 2) std::abort();
  add({16, slot, size});
  if (!k.msgRead[slot]) return false;
  std::memcpy(dst, k.msgVals[slot], size);
  return true;
}
MSABI void n_msgBase(void* p, void* m, uint64_t turn) { if (p != proc || m != msg) std::abort(); add({17, uint32_t(turn & 0xff)}); }
// driver
MSABI void n_initDriver(void* d) { if (d != drv) std::abort(); add({20}); }
MSABI void n_baseEnter(void* d, const void*) { if (d != drv) std::abort(); add({21}); }
MSABI bool n_fall(void* t, const Vec3* v, uint64_t f, const void* p) {
  if (t != tmObj || (f & 0xff) || p || v->x != 0.0f || v->y != 0.0f || v->z != 0.0f) std::abort();
  add({22}); return k.fall;
}
MSABI bool n_animTransition(void* d, const TransitionWindow* w, uint32_t allow, const void* q) {
  if (d != drv || q) std::abort();
  add({23, allow});
  const uint32_t* ww = reinterpret_cast<const uint32_t*>(w);
  for (int i = 0; i < 12; ++i) add({ww[i]});
  return k.anim;
}
MSABI const void* n_proc(void*) { return proc; }
MSABI void n_windowReset(void* a, void* w, uint64_t z) { if (a != &actor || w != drv + 0x140 || (z & 0xff)) std::abort(); add({24}); }
MSABI const uint32_t* n_handleGet(void* g, uint32_t* out, uint32_t z) { if (g != graph + 0x70 || z) std::abort(); *out = 0x5555; return out; }
MSABI float n_graphTime(void* g, uint32_t layer) { if (g != graph || layer) std::abort(); add({25}); return graphTime(); }
MSABI float n_actorValue(void* a, uint32_t h, uint64_t z) { if (a != &actor || h != 0xfaac5e2 || (z & 0xff)) std::abort(); add({26}); return k.actorValue; }
MSABI float n_length(void* g, uint32_t layer) { if (g != graph || layer) std::abort(); add({27}); return k.length; }
MSABI float n_timeInState(void* s) { if (s != drv) std::abort(); add({28}); return k.tis; }
MSABI void n_trackFacing(void* a, Vec3* v, Vec3* f, uint64_t, uint64_t, uint64_t, uint64_t, float x, uint64_t) {
  if (a != &actor || x != FloatFromBits(0x3f333333)) std::abort();
  add({29}); addVec(*v); addVec(*f);
  v->x = float(sf(v->x) + k.trackDelta.x);
}
MSABI void n_dropDir(void* a, const Vec3* v) { if (a != &actor) std::abort(); add({30}); addVec(*v); }
MSABI bool n_dropEdge(void* a, void*, void*, float m, float d) {
  if (a != &actor || m != 1.0f || d != 1.25f) std::abort();
  add({31}); return k.dropEdge;
}
MSABI void n_msgSet(void*, uint32_t slot, const uint8_t* v, uint32_t size) { add({32, slot, size}); for (uint32_t i = 0; i < size; ++i) add({v[i]}); }
MSABI void n_sendA(void* d, void*) { if (d != drv) std::abort(); add({33}); }
MSABI float n_since(void* d) { if (d != drv) std::abort(); add({34}); return k.since; }
MSABI void n_updateDir(void*, void*, void*) { add({35}); }
MSABI void n_msgTime(void* d, void*, float t) { if (d != drv || t != FloatFromBits(0x3d4ccccd)) std::abort(); add({36}); }
MSABI void n_sendUpdate(void* d, void*) { if (d != drv) std::abort(); add({37}); }

// ---- port side
struct ProcEnv final : ReactRecoverProcEnv {
  void InitProcessor() override { add({1}); }
  void ProcFlags(uint32_t f) override { add({2, f}); }
  void StateOnEnter() override { add({3}); }
  void SetGraphRate(float r) override { add({4, fb(r)}); }
  bool GraphPlaying(uint32_t a) override { add({5, a}); return k.playing; }
  void MacroSet(uint32_t b) override { add({6, b}); }
  void BaseOnExit() override { add({8}); }
  void MacroClear(uint32_t b) override { add({7, b}); }
  void CameraGroupLeave() override { if (k.group) add({9}); }
  uint32_t GraphRequest(uint32_t a) override { add({10, a}); return k.reqHandle; }
  void ClipDirection(uint32_t h) override { if (h == k.reqHandle && k.clipLive) add({11}); }
  void CameraGroupEnter(uint32_t a) override { if (k.group) add({12, k.id, a}); }
  void Clock(float dt) override { add({13, 0xb231c00, 0, fb(dt)}); }
  bool NearEnd(float w) override { add({14, fb(w)}); return k.nearEnd; }
  bool MoverF150() override { return mover[0x150]; }
  void MoverStop() override { add({15}); }
  bool MessageDirty(uint32_t hash) override { const int s = slotOf(hash); return k.msgPresent[s] && msg[0x410 + s]; }
  bool MessageField(uint32_t hash, void* dst, uint32_t size) override {
    const int s = slotOf(hash);
    if (!k.msgPresent[s]) return false;
    add({16, uint32_t(s), size});
    if (!k.msgRead[s]) return false;
    std::memcpy(dst, k.msgVals[s], size);
    return true;
  }
  void MessageBase(uint8_t turn) override { add({17, turn}); }
} procEnv;

struct DrvEnv final : ReactRecoverDriverEnv {
  void InitDriver() override { add({20}); }
  void Combat744() override { put<uint32_t>(combat, 0x744, get<uint32_t>(combat, 0x744) | 0x44); }
  void BaseOnEnter() override { add({21}); }
  const Mat4& Transform() override { return actor.xf ? *actor.xf : ts::Oracle::get().exe.ref<Mat4>(0xa019980); }
  bool Fall() override { add({22}); return k.fall; }
  bool AnimTransition(const TransitionWindow& w, uint32_t allow) override {
    add({23, allow});
    const uint32_t* ww = reinterpret_cast<const uint32_t*>(&w);
    for (int i = 0; i < 12; ++i) add({ww[i]});
    return k.anim;
  }
  void Clock(int32_t kind, float dt) override { add({13, 0xb231d00, uint32_t(kind), fb(dt)}); }
  const ReactRecoverProc& Proc() override { return *reinterpret_cast<const ReactRecoverProc*>(proc); }
  void WindowReset() override { add({24}); }
  uint32_t CurrentClip() override { return k.curClip ? get<uint32_t>(clipObj, 0x200) : 0; }
  GraphRootMotion RootMotion() override { return get<GraphRootMotion>(graph, 0x4c4); }
  float GraphTime() override { add({25}); return graphTime(); }
  float ActorValue(uint32_t) override { add({26}); return k.actorValue; }
  float ClipLength() override { add({27}); return k.length; }
  const uint8_t* Mover() override { return mover; }
  float TimeInState() override { add({28}); return k.tis; }
  bool HasTracker() override { return k.tracker; }
  void TrackFacing(Vec3* v, Vec3* f) override { add({29}); addVec(*v); addVec(*f); v->x = float(sf(v->x) + k.trackDelta.x); }
  void DropoffDirection(const Vec3& v) override { add({30}); addVec(v); }
  bool DropEdge() override { add({31}); return k.dropEdge; }
  void SendAction(const Vec3& m, const Vec3& f) override {
    add({32, 0, 12}); for (int i = 0; i < 12; ++i) add({reinterpret_cast<const uint8_t*>(&m)[i]});
    add({32, 1, 12}); for (int i = 0; i < 12; ++i) add({reinterpret_cast<const uint8_t*>(&f)[i]});
    add({33});
  }
  float TimeSinceMessage() override { add({34}); return k.since; }
  void SendUpdate() override { add({35}); add({36}); add({37}); }
} drvEnv;

void randomState(uint8_t* p, size_t n) { for (size_t i = 0; i < n; i += 8) { const uint64_t v = next(); std::memcpy(p + i, &v, std::min<size_t>(8, n - i)); } }

ReactRecoverRequest randomRequest() {
  ReactRecoverRequest r;
  randomState(reinterpret_cast<uint8_t*>(&r), sizeof r);
  const uint32_t anims[] = {0x77cee457, 0x3db9b0e3, 0x191b2679};
  r.anim = anims[next() % 3];
  r.vel = chance(40) ? Vec3{0, 0, 0} : vec(-15, 15);
  r.facing = chance(40) ? Vec3{0, 0, 0} : vec(-1, 1);
  return r;
}

void randomWorld() {
  k.playing = chance(50); k.clipLive = chance(85); k.group = chance(50); k.nearEnd = chance(40); k.fall = chance(10);
  k.anim = chance(30); k.dropEdge = chance(20); k.tracker = chance(70);
  for (int i = 0; i < 3; ++i) {
    k.msgPresent[i] = chance(80); k.msgRead[i] = chance(70); msg[0x410 + i] = uint8_t(chance(60));
    for (int j = 0; j < 3; ++j) k.msgVals[i][j] = val(-3, 3);
  }
  k.id = uint32_t(next()); k.reqHandle = 0x7777; k.curClip = chance(80);
  put<uint32_t>(clipObj, 0x200, chance(30) ? get<uint32_t>(drv, 0x190) : uint32_t(next()));
  for (float& t : k.times) t = uni(0, 2);
  k.timeAt = 0;
  k.tis = uni(0, 1.5f); k.since = uni(0, 0.5f); k.actorValue = chance(30) ? -1.0f : uni(0, 1.5f); k.length = uni(0.5f, 2);
  k.trackDelta = {chance(80) ? 0.0f : uni(-1, 1), 0, 0};
  const float a = uni(-3.14f, 3.14f);
  actorXf = Mat4{{{std::cos(a), 0, -std::sin(a), 0}, {0, 1, 0, 0}, {std::sin(a), 0, std::cos(a), 0}, {uni(-50, 50), uni(0, 30), uni(-50, 50), 1}}};
  actor.xf = chance(97) ? &actorXf : nullptr;
  mover[0x150] = uint8_t(chance(50));
  mover[0x24c] = uint8_t(chance(50));
  put(mover, 0x1cc, Vec3{uni(-0.3f, 0.3f), uni(0.8f, 1), uni(-0.3f, 0.3f)});
  put(graph, 0x4c4, Quat{val(-0.1f, 0.1f), val(-0.3f, 0.3f), val(-0.1f, 0.1f), val(0.9f, 1)});
  put(graph, 0x4d4, chance(10) ? Vec3{0, 0, 0} : vec(-0.3f, 0.3f));
}

void cacheSet() {
  put(cache, 0x50, (void*)graph);
  put(cache, 0xa8, (void*)macro);
  put(cache, 0xb8, (void*)tmObj);
  put(cache, 0xd8, (void*)combat);
  put(cache, 0xf8, (void*)mover);
  put(cache, 0x110, k.group ? (void*)group : nullptr);
  put(cache, 0x250, k.tracker ? (void*)tracker : nullptr);
  put(proc, 0, (void*)procVt);
  put(proc, 0x10, (void*)&actor);
  put(proc, 0xf0, (void*)cache);
  put(proc, 0x18, uni(0.5f, 1.5f));
  proc[0x25] = 1;
  put(drv, 0, (void*)drvVt);
  put(drv, 0x10, (void*)&actor);
  put(drv, 0x48, (void*)proc);
  put(drv, 0x110, (void*)tmObj);
  put(drv, 0x128, (void*)cache);
  put(drv, 0xf8, (void*)(msgDef + 8));
  put(drv, 0x18, uni(0.5f, 1.5f));
  drv[0x25] = 1;
  if (chance(50)) put<uint32_t>(drv, 0x190, 0);
  if (chance(50)) put<float>(drv, 0x15c, FloatFromBits(0x7149f2ca));
  proc[0x105] = uint8_t(chance(50));
  drv[0x194] = uint8_t(chance(50));
  put<float>(drv, 0x188, uni(0, 1)); put<float>(drv, 0x18c, chance(10) ? FloatFromBits(0x7149f2ca) : uni(0, 2));
  put(drv, 0x170, chance(40) ? Vec3{0, 0, 0} : vec(-8, 8));
}

enum Fn { kPReset, kPEnter, kPExit, kPMessage, kPStart, kPBatch, kDReset, kDEnter, kDCheck, kDMotion, kDAction, kDUpdate, kFns };

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  base = &o.exe.ref<uint8_t>(0);
  o.exe.ref<Mat4>(0xa019980) = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  put(msg, 0, (void*)(msgDef + 8));
  const std::pair<uint32_t, const void*> patches[] = {
      {0x119deb0, (const void*)n_init},        {0x119e120, (const void*)n_procFlags},    {0x29ba730, (const void*)n_stateId},
      {0x3673ab0, (const void*)n_stateEnter},  {0x28ce590, (const void*)n_setRate},      {0x28cc1a0, (const void*)n_playing},
      {0x3674a80, (const void*)n_baseExit},    {0x103c310, (const void*)n_groupLeave},   {0x28c7080, (const void*)n_request},
      {0x28b6720, (const void*)n_lookup},      {0x28daca0, (const void*)n_clipVar},      {0x103bb90, (const void*)n_groupEnter},
      {0x29ba030, (const void*)n_clock},       {0x28cb900, (const void*)n_nearEnd},      {0x3514aa0, (const void*)n_moverStop},
      {0x3093b20, (const void*)n_field},       {0x35051c0, (const void*)n_msgRead},      {0x3674ba0, (const void*)n_msgBase},
      {0x119f2a0, (const void*)n_initDriver},  {0x3678b70, (const void*)n_baseEnter},    {0x11a0420, (const void*)n_animTransition},
      {0x3674340, (const void*)n_proc},        {0x14563e0, (const void*)n_windowReset},  {0x28d2480, (const void*)n_handleGet},
      {0x28cc750, (const void*)n_graphTime},   {0x3256ed0, (const void*)n_actorValue},   {0x28cc330, (const void*)n_length},
      {0x3673d70, (const void*)n_timeInState}, {0xf31e30, (const void*)n_trackFacing},   {0xf0cb50, (const void*)n_dropDir},
      {0xf0c660, (const void*)n_dropEdge},     {0x3505730, (const void*)n_msgSet},       {0x3678bf0, (const void*)n_sendA},
      {0x3678de0, (const void*)n_since},       {0x3536d00, (const void*)n_updateDir},    {0x3678d40, (const void*)n_msgTime},
      {0x3678e20, (const void*)n_sendUpdate},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  tmVt[0xb0 / 8] = (void*)n_fall;
  put(tmObj, 0, (void*)tmVt);
  macroVt[0x50 / 8] = (void*)n_macroSet;
  macroVt[0x58 / 8] = (void*)n_macroClear;
  put(macro, 0, (void*)macroVt);

  auto o_pReset = o.fn<MSABI void (*)(void*)>(0x11cae70);
  auto o_pEnter = o.fn<MSABI void (*)(void*, const void*)>(0x11cae90);
  auto o_pExit = o.fn<MSABI void (*)(void*, const void*)>(0x11caf50);
  auto o_pMessage = o.fn<MSABI void (*)(void*, const void*)>(0x119dfd0);
  auto o_pStart = o.fn<MSABI void (*)(void*)>(0x11cb170);
  auto o_pBatch = o.fn<MSABI void (*)(void* const*, int32_t, float, float)>(0x11caff0);
  auto o_dReset = o.fn<MSABI void (*)(void*)>(0x11cb300);
  auto o_dEnter = o.fn<MSABI void (*)(void*, const void*)>(0x11cb360);
  auto o_dCheck = o.fn<MSABI bool (*)(void*)>(0x11cb4f0);
  auto o_dMotion = o.fn<MSABI void (*)(void*, float)>(0x11cb9b0);
  auto o_dAction = o.fn<MSABI void (*)(void* const*, int32_t, float, float)>(0x11cb5c0);
  auto o_dUpdate = o.fn<MSABI void (*)(void* const*, int32_t, float, float)>(0x11cb6b0);
  static const char* names[kFns] = {"proc vf10", "proc OnEnter", "proc OnExit", "proc vf15", "proc start", "proc batch",
                                    "drv vf10", "drv OnEnter", "drv CheckTransitions", "drv motion", "drv action batch",
                                    "drv update batch"};
  alignas(16) static uint8_t procE[sizeof proc], drvE[sizeof drv], procP[sizeof proc], drvP[sizeof drv],
      combat0[sizeof combat], combatE[sizeof combat];
  uint64_t checks = 0, fails = 0, trues = 0;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomWorld();
      randomState(proc, sizeof proc);
      randomState(drv, sizeof drv);
      cacheSet();
      const ReactRecoverRequest req = randomRequest();
      const float dt = uni(0, 0.05f);
      fieldAlways = f == kDMotion || f == kDAction;
      const float dtP = float(sf(dt) * get<float>(f == kPBatch ? proc : drv, 0x18));
      std::memcpy(procP, proc, sizeof proc); std::memcpy(drvP, drv, sizeof drv); std::memcpy(combat0, combat, sizeof combat);
      calls[0].clear(); calls[1].clear();
      const Case k0 = k;
      side = 1;
      bool eret = false;
      void* const one[1] = {proc};
      void* const oneD[1] = {drv};
      switch (f) {
        case kPReset: o_pReset(proc); break;
        case kPEnter: o_pEnter(proc, &req); break;
        case kPExit: o_pExit(proc, nullptr); break;
        case kPMessage: o_pMessage(proc, msg); break;
        case kPStart: o_pStart(proc); break;
        case kPBatch: o_pBatch(one, 1, dt, 0.0f); break;
        case kDReset: o_dReset(drv); break;
        case kDEnter: o_dEnter(drv, &req); break;
        case kDCheck: eret = o_dCheck(drv); break;
        case kDMotion: o_dMotion(drv, dt); break;
        case kDAction: o_dAction(oneD, 1, dt, 0.0f); break;
        case kDUpdate: o_dUpdate(oneD, 1, dt, 0.0f); break;
      }
      std::memcpy(procE, proc, sizeof proc); std::memcpy(drvE, drv, sizeof drv); std::memcpy(combatE, combat, sizeof combat);
      std::memcpy(proc, procP, sizeof proc); std::memcpy(drv, drvP, sizeof drv); std::memcpy(combat, combat0, sizeof combat);
      k = k0;
      side = 0;
      auto& P = *reinterpret_cast<ReactRecoverProc*>(proc);
      auto& D = *reinterpret_cast<ReactRecoverDriver*>(drv);
      bool pret = false;
      switch (f) {
        case kPReset: ReactRecoverProcReset(procEnv); break;
        case kPEnter: ReactRecoverProcOnEnter(P, req, procEnv); break;
        case kPExit: ReactRecoverProcOnExit(procEnv); break;
        case kPMessage: ReactRecoverProcMessage(procEnv); break;
        case kPStart: ReactRecoverProcStart(P, procEnv); break;
        case kPBatch: ReactRecoverProcBatch(P, dtP, procEnv); break;
        case kDReset: ReactRecoverDriverReset(D, drvEnv); break;
        case kDEnter: ReactRecoverDriverOnEnter(D, req, drvEnv); break;
        case kDCheck: pret = ReactRecoverCheckTransitions(D, drvEnv); break;
        case kDMotion: ReactRecoverMotion(D, dt, drvEnv); break;
        case kDAction: ReactRecoverDriverAction(D, dtP, drvEnv); break;
        case kDUpdate: ReactRecoverDriverUpdate(drvEnv, dtP); break;
      }
      checks += 4;
      const bool bad = calls[0] != calls[1] || pret != eret || std::memcmp(proc, procE, sizeof proc) ||
                       std::memcmp(drv, drvE, sizeof drv) || std::memcmp(combat, combatE, sizeof combat);
      if (bad && fails++ < 6) {
        std::printf("FAIL %s case %d (ret %d/%d)\n", names[f], i, pret, eret);
        if (getenv("DUMP")) {
          for (int s = 0; s < 2; ++s) { std::printf(s ? " exe:" : "port:"); for (uint32_t x : calls[s]) std::printf(" %x", x); std::printf("\n"); }
          for (size_t b = 0; b < sizeof proc; ++b) if (proc[b] != procE[b]) std::printf("  proc +%zx port %02x exe %02x\n", b, proc[b], procE[b]);
          for (size_t b = 0; b < sizeof drv; ++b) if (drv[b] != drvE[b]) std::printf("  drv +%zx port %02x exe %02x\n", b, drv[b], drvE[b]);
        }
      }
      trues += eret;
    }
  }
  std::printf("react_recover_oracle: %llu checks, %llu mismatches; %llu CheckTransitions true\n", (unsigned long long)checks,
              (unsigned long long)fails, (unsigned long long)trues);
  return fails ? 1 : 0;
}
