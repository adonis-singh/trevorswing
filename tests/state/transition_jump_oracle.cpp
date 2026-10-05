// Oracle test of HeroTransitionManager vf28 TransitionJump 0x1105420, vf29 TransitionSplineDodge 0x1105fe0 and vf43
// TransitionJumpDodgeOffWall 0x1108580 (port/state/transition_jump.cpp) on random transition manager fields, flags, types, directions, dodge entries, mover
// and tracker fields and callee answers. The original runs from Spider-Man2.exe with vf29, the dodge manager reads
// 0x1087f60 / 0x10882a0, 0x4c1790, the request constructors 0x12e10f0 / 0x12beaa0 / 0x1317c20, JumpData_SetDirection /
// SetType, SwingJumpData_Ctor and 0xf3ba60's anim switch real; every other callee is a logging stub (input, the dodge
// manager, tracker, volume, path, entity handles, the TM vcalls vf33 / vf244, the state requests). Compares the
// result, the call logs (with the request bytes) and the transition manager after the call; then vf29 alone, also
// without a tracker. Needs the game files.
// Usage: state_transition_jump_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_transition_jump.h"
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

// No denormals: the game runs with flush-to-zero, so the vectors it computes never are.
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float val(Rng& r, float a, float b) { return r.chance(5) ? ext(r) : r.uni(a, b); }

enum Call : uint32_t {
  kAlt, kHeld, kActionDown, kPressed, kQueued, kType, kEntry, kHint, kTrkTarget, kVolume, kResolve, kPos, kKind, kDir,
  kMotion, kStick, kTravAnim, kComp2a, kGrav, kClass, kPath, kPathParam, kTangent, kAssist, kTop, kLookup, kIsA,
  kMoverVel, kBlocked, kTrav, kHandle, kRequest, kConsume, kTrkMode,
};

struct Ctx {
  const uint8_t* base = nullptr;
  std::vector<uint8_t> log[2];
  int cnt[64] = {};
  // Answers.
  bool alt, held, actionDown, pressed, queued, trk[3], resolve, pathOn, pathSet, assist, jot, jotIs, blocked, trav,
      ok, ovr;
  int trkN = 0, hintN = 0;
  int32_t typeAnswer, kind, salt, trkMode;
  uint32_t cls[3], topHandle;
  uint64_t volHandle;
  float stick, grav, pathT;
  Vec3 hint[2], entPos, actorPos, tangent, dirOut, mv;
  bool passDir, dataNull;
  const void* tmVt[0x100] = {};
  const void* ssmVt[0x20] = {};
  const void* moverVt[0x20] = {};
  const void* entryVt[4] = {};
  const void* jotVt[0x10] = {};
  alignas(16) uint8_t tm[0xbc0] = {}, actor[0x100] = {}, comp[0x100] = {}, owner[0x10] = {}, travcfg[0x1d00] = {},
                      travanim[0x1100] = {}, ssm[0xe40] = {}, buttons[0x10] = {}, motion[0x70] = {}, cache[0x260] = {},
                      mover[0x700] = {}, tracker[0x400] = {}, dodgeMgr[0x1e00] = {}, vol[0x10] = {}, ent[0x200] = {},
                      entArg[0x10] = {}, entries[3][0xd0] = {}, pathHolder[8] = {}, path[0x60] = {}, top[0x20] = {},
                      jotMem[0x180] = {}, ovrComp[0x50] = {};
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
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}

// Bytes the constructors leave unwritten (stack contents in the original) are zeroed.
void logRequest(int who, uint32_t cls, const void* d) {
  uint8_t b[sizeof(JumpDodgeRequest)];
  std::memcpy(b, d, sizeof b);
  std::memset(b + 0x1d, 0, 4);
  b[0x23] = 0, b[0x93] = 0, b[0x9b] = 0;
  b[0x9a] &= 3;
  call(who, kRequest), val(who, cls), put_bytes(who, b, sizeof b);
}
void logTracker(int who, const void* d) {
  uint8_t b[sizeof(TrackerJumpRequest)];
  std::memcpy(b, d, sizeof b);
  std::memset(b + 0x1d, 0, 4);
  b[0x23] = 0;
  call(who, kRequest), val(who, 0xb249ee0u), put_bytes(who, b, sizeof b);
}
const uint8_t* entryOf(int32_t type) { return c.entries[uint32_t(type + c.salt) % 3]; }
uint32_t classOf(const void* e) { return c.cls[(static_cast<const uint8_t*>(e) - c.entries[0]) / 0xd0]; }
uint64_t handleOf(const void* e) { return uint64_t(e) * 0x9e3779b97f4a7c15ull; }
Vec3 dirAnswer(const Vec3& in) { return c.passDir ? in : c.dirOut; }

struct Port final : TransitionJumpEnv {
  JumpMotionConfig MotionConfig(uint32_t type) override {
    call(0, kMotion), val(0, type);
    JumpMotionConfig m;
    std::memcpy(&m, c.motion + 0x20, sizeof m);
    return m;
  }
  float StickInput() override { return call(0, kStick), c.stick; }
  uint32_t TraversalAnim(uint32_t off) override { return call(0, kTravAnim), get<uint32_t>(c.travanim + off); }
  bool OverrideAnim(uint32_t* anim) override {
    call(0, kComp2a);
    if (c.ovr) std::memcpy(anim, c.ovrComp + 0x48, 4);
    return c.ovr;
  }
  float HeroGravity() override { return call(0, kGrav), c.grav; }
  bool PressedAlt(uint32_t b, float window) override {
    return call(0, kAlt), val(0, b), val(0, window), val(0, 0.35f), c.alt;
  }
  bool Held(uint32_t b) override { return call(0, kHeld), val(0, b), val(0, 0.1f), val(0, -1.0f), c.held; }
  bool ActionDown(uint32_t a) override { return call(0, kActionDown), val(0, a), c.actionDown; }
  bool Pressed(uint32_t b, float window) override { return call(0, kPressed), val(0, b), val(0, window), c.pressed; }
  bool InputQueued() override { return call(0, kQueued), c.queued; }
  int32_t DodgeType(uint8_t kind, const SwingJumpData* data, float stick, bool bit10) override {
    call(0, kType), val(0, kind), val(0, uint64_t(data)), val(0, stick), val(0, uint8_t(bit10));
    return c.typeAnswer;
  }
  const DodgeEntry& Entry(int32_t type) override {
    call(0, kEntry), val(0, type);
    return *reinterpret_cast<const DodgeEntry*>(entryOf(type));
  }
  Vec3 DirectionHint() override { return call(0, kHint), c.hint[c.hintN++ & 1]; }
  bool TrackerTarget() override { return call(0, kTrkTarget), c.trk[c.trkN++]; }
  int32_t TrackerMode() override { return call(0, kTrkMode), c.trkMode; }
  bool RequestTrackerJump(const TrackerJumpRequest& r) override { return logTracker(0, &r), c.ok; }
  uint64_t VolumeHandle() override { return call(0, kVolume), c.volHandle; }
  const void* Resolve(uint64_t h) override { return call(0, kResolve), val(0, h), c.resolve ? (const void*)c.ent : nullptr; }
  Vec3 EntityPos(const void* e) override { return call(0, kPos), val(0, uint64_t(e)), c.entPos; }
  int32_t TargetKind(const void* e, const Vec3& d) override { return call(0, kKind), val(0, uint64_t(e)), val(0, d), c.kind; }
  Vec3 DodgeDirection(const Vec3& d) override { return call(0, kDir), val(0, d), dirAnswer(d); }
  uint32_t EntryClass(const DodgeEntry& e) override { return call(0, kClass), classOf(&e); }
  bool LedgeTangent(Vec3& t) override {
    call(0, kPath);
    if (!c.pathOn || !c.pathSet || c.path[0x5f] != 4) return false;
    call(0, kPos), val(0, uint64_t(c.actor));
    call(0, kPathParam);
    call(0, kTangent), val(0, c.pathT);
    t = c.tangent;
    return true;
  }
  bool AssistMode() override { return call(0, kAssist), c.assist; }
  bool JumpOffTarget(uint32_t& f174) override {
    call(0, kTop), call(0, kLookup), val(0, c.topHandle);
    if (!c.jot) return false;
    call(0, kIsA);
    if (!c.jotIs) return false;
    f174 = get<uint32_t>(c.jotMem + 0x174);
    return true;
  }
  Vec3 MoverVelocity() override { return call(0, kMoverVel), c.mv; }
  bool AirDodgeBlocked() override { return call(0, kBlocked), c.blocked; }
  bool TraversalDodge(const void* e) override { return call(0, kTrav), val(0, uint64_t(e)), c.trav; }
  uint64_t EntityHandle(const void* e) override { return call(0, kHandle), val(0, uint64_t(e)), handleOf(e); }
  bool Request(uint32_t cls, const JumpDodgeRequest& r) override { return logRequest(0, cls, &r), c.ok; }
  bool InputHeld() override { return c.ssm[0xe38]; }
  void Consume() override { call(0, kConsume), val(0, 0x5f911068u), val(0, 0.0f), val(0, 0u), val(0, uint8_t(0)); }
};

// 0x1108580's callees as the port calls them.
struct OffWall final : JumpDodgeOffWallEnv {
  Port& p;
  explicit OffWall(Port& port) : p(port) {}
  JumpMotionConfig MotionConfig(uint32_t type) override { return p.MotionConfig(type); }
  float StickInput() override { return p.StickInput(); }
  uint32_t TraversalAnim(uint32_t off) override { return p.TraversalAnim(off); }
  bool OverrideAnim(uint32_t* anim) override { return p.OverrideAnim(anim); }
  float HeroGravity() override { return p.HeroGravity(); }
  bool Pressed(float window) override { return p.Pressed(0xd69724b0, window); }
  const DodgeJumpEntry* DataOf(uint32_t type) override {
    call(0, kEntry), val(0, int32_t(type));
    return c.dataNull ? nullptr : reinterpret_cast<const DodgeJumpEntry*>(entryOf(int32_t(type)));
  }
  bool Request(const JumpDodgeRequest& r) override { return logRequest(0, 0xb2464b0, &r), c.ok; }
  bool InputHeld() override { return c.ssm[0xe38]; }
  void Consume() override { call(0, kConsume), val(0, 0xd69724b0u), val(0, 0.0f), val(0, 0u), val(0, uint8_t(0)); }
};

// The original's side.
MSABI const void* s_dataOf(void* mgr, int32_t type) {
  need(mgr == c.dodgeMgr);
  call(1, kEntry), val(1, type);
  return c.dataNull ? nullptr : entryOf(type);
}
MSABI void* s_comp(void* list, const void* cls) {
  need(list == c.actor + 0x80 || list == c.actor + 0x58);
  const uint32_t k = uint32_t((const uint8_t*)cls - c.base);
  if (k == 0xb1f3fb0) return call(1, kComp2a), c.ovr ? c.ovrComp : nullptr;
  need(k == 0xb1f26d0);
  return c.comp;
}
MSABI void* s_travcfg(void* owner) { return need(owner == c.owner), c.travcfg; }
MSABI void* s_travanim(void* owner) { return need(owner == c.owner), call(1, kTravAnim), c.travanim; }
MSABI void* s_motion(void* actor, int type) { return need(actor == c.actor), call(1, kMotion), val(1, uint32_t(type)), c.motion; }
MSABI float s_grav(void* actor) { return need(actor == c.actor), call(1, kGrav), c.grav; }
MSABI float s_stick(void* actor, float, uint32_t a, uint32_t b, int) {
  need(actor == c.actor && a == 0x4453c00 && b == 0x73420c96);
  return call(1, kStick), c.stick;
}
MSABI bool s_alt(void* bc, uint32_t hash, float window, float b, uint8_t x, uint8_t y) {
  need(bc == c.buttons && x == 0 && y == 0);
  return call(1, kAlt), val(1, hash), val(1, window), val(1, b), c.alt;
}
MSABI bool s_held(void* bc, uint32_t hash, float a, float b, uint8_t x, uint8_t y) {
  need(bc == c.buttons && x == 0 && y == 0);
  return call(1, kHeld), val(1, hash), val(1, a), val(1, b), c.held;
}
MSABI bool s_actionDown(void* bc, uint32_t a, uint8_t one) {
  need(bc == c.buttons && one == 1);
  return call(1, kActionDown), val(1, a), c.actionDown;
}
MSABI bool s_pressed(void* bc, uint32_t hash, float window, int a, uint8_t b) {
  need(bc == c.buttons && a == 0 && b == 0);
  return call(1, kPressed), val(1, hash), val(1, window), c.pressed;
}
MSABI bool s_queued(void* tm) { return need(tm == c.tm), call(1, kQueued), c.queued; }
MSABI int32_t s_type(void* mgr, uint8_t kind, const void* data, float stick, uint8_t bit10) {
  need(mgr == c.dodgeMgr);
  call(1, kType), val(1, kind), val(1, uint64_t(data)), val(1, stick), val(1, bit10);
  return c.typeAnswer;
}
MSABI const void* s_entry(void* mgr, int32_t type) {
  need(mgr == c.dodgeMgr);
  return call(1, kEntry), val(1, type), entryOf(type);
}
MSABI uint32_t s_class(const void* e) { return call(1, kClass), classOf(e); }
MSABI float* s_hint(void* mgr, float* out) {
  need(mgr == c.dodgeMgr);
  call(1, kHint), std::memcpy(out, &c.hint[c.hintN++ & 1], 12);
  return out;
}
MSABI bool s_trkTarget(void* trk) { return need(trk == c.tracker), call(1, kTrkTarget), c.trk[c.trkN++]; }
MSABI int32_t s_trkMode(void* trk) { return need(trk == c.tracker), call(1, kTrkMode), c.trkMode; }
MSABI void s_volume(void* v, uint64_t* out, const float* zero) {
  need(v == c.vol && zero[0] == 0 && zero[1] == 0 && zero[2] == 0);
  call(1, kVolume), *out = c.volHandle;
}
MSABI void* s_resolve(const uint64_t* h) { return call(1, kResolve), val(1, *h), c.resolve ? (void*)c.ent : nullptr; }
MSABI const float* s_pos(const void* e) {
  call(1, kPos), val(1, uint64_t(e));
  return e == c.actor ? &c.actorPos.x : &c.entPos.x;
}
MSABI int32_t s_kind(void* mgr, const void* e, const Vec3* d) {
  need(mgr == c.dodgeMgr);
  return call(1, kKind), val(1, uint64_t(e)), val(1, *d), c.kind;
}
MSABI float* s_dir(void* mgr, float* out, const Vec3* in) {
  need(mgr == c.dodgeMgr);
  call(1, kDir), val(1, *in);
  const Vec3 v = dirAnswer(*in);
  std::memcpy(out, &v, 12);
  return out;
}
MSABI void* s_path(void* trk) { return need(trk == c.tracker), call(1, kPath), c.pathOn ? (void*)c.pathHolder : nullptr; }
MSABI void* s_pathParam(void* path, void* out, const float* pos, float* t, uint64_t zero, int eight) {
  need(path == c.path && out && pos == &c.actorPos.x && *t == 0.0f && zero == 0 && eight == 8);
  call(1, kPathParam), *t = c.pathT;
  return out;
}
MSABI float* s_tangent(void* path, float* out, float t) {
  need(path == c.path);
  call(1, kTangent), val(1, t), std::memcpy(out, &c.tangent, 12);
  return out;
}
MSABI bool s_assist(void* tm) { return need(tm == c.tm), call(1, kAssist), c.assist; }
MSABI void* s_top(void* ssm) { return need(ssm == c.ssm), call(1, kTop), c.top; }
MSABI void* s_lookup(const uint32_t* h) { return call(1, kLookup), val(1, *h), c.jot ? (void*)c.jotMem : nullptr; }
MSABI const void* s_jotClass(void* o) {
  need(o == c.jotMem);
  return c.base + (c.jotIs ? 0xb2472b0 : 0xb2429f0);
}
MSABI bool s_isA(const void* ci, const void* target) {
  need(uint32_t((const uint8_t*)target - c.base) == 0xb2472b0);
  return call(1, kIsA), ci == target;
}
MSABI float* s_moverVel(void* m, float* out, uint8_t one) {
  need(m == c.mover && one == 1);
  call(1, kMoverVel), std::memcpy(out, &c.mv, 12);
  return out;
}
MSABI bool s_blocked(void* tm, uint64_t zero, const float* z) {
  need(tm == c.tm && zero == 0 && z[0] == 0 && z[1] == 0 && z[2] == 0);
  return call(1, kBlocked), c.blocked;
}
MSABI bool s_trav(void* tm, const void* e) { return need(tm == c.tm), call(1, kTrav), val(1, uint64_t(e)), c.trav; }
MSABI uint64_t* s_handle(uint64_t* out, const void* e) {
  call(1, kHandle), val(1, uint64_t(e)), *out = handleOf(e);
  return out;
}
MSABI bool s_request(void* ssm, const void* cls, const void* d) {
  need(ssm == c.ssm);
  const uint32_t k = uint32_t((const uint8_t*)cls - c.base);
  if (k == 0xb249ee0) return logTracker(1, d), c.ok;
  return logRequest(1, k, d), c.ok;
}
MSABI void s_consume(void* bc, uint32_t hash, float t, uint32_t a, uint8_t b) {
  need(bc == c.buttons);
  call(1, kConsume), val(1, hash), val(1, t), val(1, a), val(1, b);
}

Vec3 rvec(Rng& r, float a) {
  if (r.chance(5)) return {ext(r), ext(r), ext(r)};
  if (r.chance(10)) return {0.0f, 0.0f, 0.0f};
  return {r.uni(-a, a), r.uni(-a, a), r.uni(-a, a)};
}
Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }

int32_t randomType(Rng& r) {
  static const int32_t k[] = {0x24, 0x24, 0x25, 0x26, 0x2a, 0x2b, 0x2b, 0x2c, 0x2d, 0x2e, 0x2f, 0x30, 0x22, 0x23};
  return r.chance(10) ? int32_t(r.next() % 0x40) : k[r.next() % (sizeof k / 4)];
}
uint32_t randomFlags(Rng& r) {
  static const uint32_t bits[] = {1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x200, 0x400, 0x800, 0x1000};
  uint32_t f = 0;
  for (uint32_t b : bits)
    if (r.chance(20)) f |= b;
  return f;
}

void randomize(Rng& r, ts::Oracle& o, SwingJumpData& data) {
  put<uint32_t>(c.tm + 0x7c0, r.chance(85) ? 0u : uint32_t(r.next() & 0x4420));
  put<uint32_t>(c.tm + 0x7c4, (r.chance(20) ? 1u << 23 : 0u) | (r.chance(50) ? 1u << 14 : 0u));
  c.tm[0x802] = uint8_t(r.next());
  put(c.tm + 0x700, r.chance(90) ? unit(r) : rvec(r, 1));
  put(c.tm + 0x710, rvec(r, 100));
  put(c.tm + 0x760, r.chance(90) ? unit(r) : rvec(r, 1));
  put(c.tm + 0x76c, rvec(r, 1));
  const float stickMin = o.exe.ref<float>(0x99c181c);
  put(c.tm + 0x7d4, r.chance(10) ? stickMin : r.chance(70) ? r.uni(0, 1) : r.chance(50) ? r.uni(0, 0.05f) : ext(r));
  o.exe.ref<uint8_t>(0x99e7a04) = uint8_t(r.chance(50));
  o.exe.ref<uint32_t>(0xc10e708) = uint32_t(r.next());
  // Dodge manager fields 0x1087f60 / 0x10882a0 read.
  c.dodgeMgr[0x1d96] = uint8_t(r.next());
  put(c.dodgeMgr + 0x1cf4, r.chance(50) ? 0.0f : val(r, -1, 1));
  // Mover and tracker.
  put(c.mover + 0x2d4, rvec(r, 100));
  put(c.mover + 0x304, rvec(r, 1));
  put(c.mover + 0x3c4, rvec(r, 100));
  put(c.mover + 0x44c, r.chance(70) ? 1.0f / 30 : val(r, -0.1f, 0.1f));
  put(c.mover + 0x6e0, val(r, 0, 1));
  put(c.tracker + 0x2fc, r.chance(50) ? 0.0f : r.chance(10) ? 0.0001f : r.chance(30) ? r.uni(0, 0.002f) : val(r, 0, 2));
  c.ssm[0xe38] = uint8_t(r.chance(30));
  // Dodge entries.
  c.salt = int32_t(r.next() % 3);
  for (int i = 0; i < 3; ++i) {
    uint8_t* e = c.entries[i];
    put64(e, c.entryVt);
    e[8] = uint8_t(r.chance(90));
    e[0x18] = uint8_t(r.chance(50));
    put(e + 0x44, val(r, -0.5f, 1)), put(e + 0x48, val(r, -0.5f, 1));
    put(e + 0x98, r.chance(30) ? -1.0f : val(r, -10, 30));
    put(e + 0xb4, r.chance(50) ? 0.0f : val(r, -0.5f, 1));
    put(e + 0xb8, val(r, 0, 1));
    put(e + 0xc4, val(r, 0, 20));
    put(e + 0xc8, val(r, 0, 1));
    c.cls[i] = r.chance(45) ? 0xc5043bf2u : r.chance(80) ? 0xd92af381u : uint32_t(r.next());
  }
  // Answers.
  c.alt = r.chance(40), c.held = r.chance(50), c.actionDown = r.chance(40), c.pressed = r.chance(60);
  c.queued = r.chance(30);
  c.typeAnswer = randomType(r);
  for (Vec3& h : c.hint) h = r.chance(50) ? Vec3{0.0f, 0.0f, 0.0f} : r.chance(10) ? Vec3{NAN, 0.0f, 0.0f} : rvec(r, 1);
  for (bool& t : c.trk) t = r.chance(25);
  c.volHandle = r.next() ^ (r.chance(60) ? 1ull << 33 : 0);
  c.resolve = r.chance(70);
  c.entPos = rvec(r, 100);
  c.actorPos = rvec(r, 100);
  c.kind = r.chance(60) ? int32_t(10 + r.next() % 2) : int32_t(r.next() % 14);
  c.passDir = r.chance(70), c.dirOut = r.chance(90) ? unit(r) : rvec(r, 1);
  c.pathOn = r.chance(50), c.pathSet = r.chance(80);
  put64(c.pathHolder, c.pathSet ? c.path : nullptr);
  c.path[0x5f] = uint8_t(r.chance(60) ? 4 : r.next() % 8);
  c.pathT = val(r, 0, 1), c.tangent = r.chance(90) ? unit(r) : rvec(r, 1);
  c.assist = r.chance(30);
  c.topHandle = uint32_t(r.next());
  put(c.top + 0x1c, c.topHandle);
  c.jot = r.chance(40), c.jotIs = r.chance(60);
  put<uint32_t>(c.jotMem + 0x174, uint32_t(r.next()));
  c.mv = rvec(r, 20);
  c.blocked = r.chance(20), c.trav = r.chance(30), c.ok = r.chance(70);
  c.trkMode = int32_t(r.next() % 4);
  for (auto& b : c.entArg) b = uint8_t(r.next());
  // 0xf3ba60's inputs.
  for (auto& b : c.motion) b = uint8_t(r.next());
  JumpMotionConfig m{val(r, 0, 3), val(r, 0.1f, 1), r.chance(30) ? 0.0f : val(r, -0.2f, 1)};
  std::memcpy(c.motion + 0x20, &m, sizeof m);
  c.grav = r.chance(10) ? ext(r) : r.uni(-40, -5);
  c.stick = r.chance(10) ? ext(r) : r.uni(0, 1);
  c.ovr = r.chance(30);
  put<uint32_t>(c.ovrComp + 0x48, r.chance(20) ? 0u : uint32_t(r.next()));
  for (auto& b : c.travanim) b = uint8_t(r.next());
  data = SwingJumpData{};
  data.f0c = r.chance(50) ? 0x3e : uint32_t(r.next() % 0x40);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_transition_jump_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x29bd860, (const void*)&s_comp},     {0x29bea20, (const void*)&s_comp},       {0x107e070, (const void*)&s_travcfg},
      {0x107db10, (const void*)&s_travanim}, {0xf3c0d0, (const void*)&s_motion},      {0xf2fcf0, (const void*)&s_grav},
      {0x144da50, (const void*)&s_stick},    {0x10569d0, (const void*)&s_alt},        {0x1056430, (const void*)&s_held},
      {0x1056910, (const void*)&s_actionDown}, {0x1056720, (const void*)&s_pressed},  {0x11382a0, (const void*)&s_queued},
      {0x1087060, (const void*)&s_type},     {0x10862e0, (const void*)&s_entry},      {0x1087220, (const void*)&s_hint},
      {0xf310a0, (const void*)&s_trkTarget}, {0xfae210, (const void*)&s_volume},      {0x28a8970, (const void*)&s_resolve},
      {0x378800, (const void*)&s_pos},       {0x10863e0, (const void*)&s_kind},       {0x1085810, (const void*)&s_dir},
      {0xf30350, (const void*)&s_path},      {0x29e7250, (const void*)&s_pathParam},  {0x429df0, (const void*)&s_tangent},
      {0x1138d30, (const void*)&s_assist},   {0x3674340, (const void*)&s_top},        {0x29bd7b0, (const void*)&s_lookup},
      {0x29ba530, (const void*)&s_isA},      {0x34d2b10, (const void*)&s_handle},     {0x1056b90, (const void*)&s_consume},
      {0xf30360, (const void*)&s_trkMode},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  // The ClassInfo global 0x1105420 tests before a dead IsA; null skips it.
  o.exe.ref<uint64_t>(0xb223c48) = 0;
  TransitionJumpWorld w;
  w.stickMin = o.exe.ref<float>(0x99c181c);
  w.jumpDodgeTypeId = o.exe.ref<uint32_t>(0xb24652c) = 0x5a5a0001;
  w.airDodgeTypeId = o.exe.ref<uint32_t>(0xb242a6c) = 0x5a5a0002;
  w.trackerJumpTypeId = o.exe.ref<uint32_t>(0xb22e03c) = 0x5a5a0003;

  put64(c.comp + 0x80, c.owner);
  put64(c.tm, c.tmVt);
  put64(c.tm + 0x10, c.actor);
  put64(c.tm + 0x50, c.ssm);
  put64(c.tm + 0x60, c.buttons);
  put64(c.tm + 0x658, c.cache);
  c.tmVt[0xe8 / 8] = c.base + 0x1105fe0;
  c.tmVt[0x108 / 8] = (const void*)&s_trav;
  c.tmVt[0x7a0 / 8] = (const void*)&s_blocked;
  c.ssmVt[0x50 / 8] = (const void*)&s_request;
  put64(c.ssm, c.ssmVt);
  c.moverVt[0x80 / 8] = (const void*)&s_moverVel;
  put64(c.mover, c.moverVt);
  c.entryVt[1] = (const void*)&s_class;
  c.jotVt[0x48 / 8] = (const void*)&s_jotClass;
  put64(c.jotMem, c.jotVt);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x168, c.dodgeMgr);
  put64(c.cache + 0x1e8, c.vol);
  put64(c.cache + 0x250, c.tracker);
  auto o_jump = o.fn<MSABI bool (*)(void*, float, const Vec3*, uint8_t, uint32_t, const SwingJumpData*, const void*,
                                    float, int32_t)>(0x1105420);

  int n_true = 0;
  for (int i = 0; i < n; ++i) {
    SwingJumpData data;
    randomize(r, o, data);
    const float window = r.chance(70) ? 0.2f : r.uni(0, 1);
    const Vec3 dirv = r.chance(90) ? unit(r) : rvec(r, 1);
    const Vec3* dir = r.chance(30) ? &dirv : nullptr;
    const uint8_t kind = uint8_t(r.next() % 4);
    const uint32_t flags = randomFlags(r);
    const SwingJumpData* dp = r.chance(50) ? &data : nullptr;
    const void* entity = r.chance(30) ? c.entArg : nullptr;
    const float minTime = val(r, 0, 1);
    const int32_t type = r.chance(50) ? -1 : randomType(r);
    w.managerFlags = c.dodgeMgr[0x1d96];
    w.managerF1cf4 = get<float>(c.dodgeMgr + 0x1cf4);
    w.moverPos = get<Vec3>(c.mover + 0x2d4);
    w.moverPlatform = get<Vec3>(c.mover + 0x304);
    w.moverPrev = get<Vec3>(c.mover + 0x3c4);
    w.moverDt = get<float>(c.mover + 0x44c);
    w.moverF6e0 = get<float>(c.mover + 0x6e0);
    w.charge = get<float>(c.tracker + 0x2fc);
    w.assist = o.exe.ref<uint8_t>(0x99e7a04);
    w.frameTime = o.exe.ref<uint32_t>(0xc10e708);
    w.hasTracker = true;

    alignas(16) uint8_t tmPort[sizeof c.tm];
    std::memcpy(tmPort, c.tm, sizeof c.tm);
    for (int who = 0; who < 2; ++who) c.log[who].clear();
    c.trkN = 0, c.hintN = 0;
    const bool want = o_jump(c.tm, window, dir, kind, flags, dp, entity, minTime, type);
    c.trkN = 0, c.hintN = 0;
    static Port port;
    const bool got = TransitionJump(*reinterpret_cast<TransitionManager*>(tmPort), window, dir, kind, flags, dp, entity,
                                    minTime, type, w, port);
    k.eq_u32(got, want, "0x1105420 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1105420 calls", i);
    k.eq_bytes({tmPort, sizeof tmPort}, {c.tm, sizeof c.tm}, "0x1105420 tm", i);
    n_true += want;
  }
  std::fprintf(stderr, "0x1105420: %d cases, %d true; calls: %d entries, %d volume targets, %d ledge tangents, "
               "%d requests, %d traversal dodges, %d tracker modes, %d consumes\n",
               n, n_true, c.cnt[kEntry], c.cnt[kKind], c.cnt[kTangent], c.cnt[kRequest], c.cnt[kTrav],
               c.cnt[kTrkMode], c.cnt[kConsume]);

  auto o_spline = o.fn<MSABI bool (*)(void*, uint8_t, uint32_t, const SwingJumpData*, const void*, float)>(0x1105fe0);
  int n_spline = 0;
  for (int i = 0; i < n; ++i) {
    SwingJumpData data;
    randomize(r, o, data);
    if (r.chance(50)) c.typeAnswer = 0x2b;
    const uint8_t kind = uint8_t(r.next() % 4);
    const uint32_t flags = randomFlags(r);
    const SwingJumpData* dp = r.chance(50) ? &data : nullptr;
    w.hasTracker = r.chance(90);
    put64(c.cache + 0x250, w.hasTracker ? c.tracker : nullptr);
    for (int who = 0; who < 2; ++who) c.log[who].clear();
    c.trkN = 0;
    const bool want = o_spline(c.tm, kind, flags, dp, c.entArg, 0.5f);
    c.trkN = 0;
    static Port port;
    const bool got = TransitionSplineDodge(*reinterpret_cast<const TransitionManager*>(c.tm), kind, flags, dp, w, port);
    k.eq_u32(got, want, "0x1105fe0 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1105fe0 calls", i);
    n_spline += want;
  }
  put64(c.cache + 0x250, c.tracker);
  std::fprintf(stderr, "0x1105fe0: %d cases, %d requests granted\n", n, n_spline);

  o.exe.patch_jump(0x1086810, (const void*)&s_dataOf);
  auto o_offWall = o.fn<MSABI bool (*)(void*, const Vec3*, uint32_t, float, uint8_t)>(0x1108580);
  int n_wall = 0;
  for (int i = 0; i < n; ++i) {
    SwingJumpData data;
    randomize(r, o, data);
    put<uint32_t>(c.tm + 0x7c0, r.chance(85) ? 0u : uint32_t(r.next()));
    put<uint32_t>(c.tm + 0x7d0, r.chance(70) ? 0u : uint32_t(r.next()));
    c.dataNull = r.chance(10);
    const Vec3 normal = r.chance(80) ? unit(r) : rvec(r, 1);
    const uint32_t type = r.chance(45) ? 0x21u : r.chance(80) ? 0x23u : uint32_t(r.next() % 0x40);
    const float window = r.chance(70) ? 0.2f : r.uni(0, 1);
    const uint8_t force = uint8_t(r.chance(20));
    for (int who = 0; who < 2; ++who) c.log[who].clear();
    const bool want = o_offWall(c.tm, &normal, type, window, force);
    static Port port;
    OffWall env(port);
    const bool got = TransitionJumpDodgeOffWall(*reinterpret_cast<const TransitionManager*>(c.tm), normal, type, window,
                                                force != 0, w.jumpDodgeTypeId, env);
    k.eq_u32(got, want, "0x1108580 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1108580 calls", i);
    n_wall += want;
  }
  std::fprintf(stderr, "0x1108580: %d cases, %d requests granted\n", n, n_wall);
  return k.report();
}
