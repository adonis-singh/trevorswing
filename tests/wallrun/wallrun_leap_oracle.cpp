// Oracle test of HeroStateWallRunLeap, its driver and TransitionWallRunLeap (port/wallrun/leap.cpp): the original
// functions from Spider-Man2.exe with their engine calls patched to stubs, and the port, on random states.
// Compares the whole processor (0x2f0 bytes), the requests, the results and the call logs.
//   0x1344d50 frames (0x3967b0 stubbed, Mat4_Inverse 0x3118560 real), 0x13452c0 / 0x1344e70 conversions
//   0x1344a30 clips (0x28ce180, 0x28b6720, 0x28cc150, 0x3256dd0, 0x3257000 and the DDL calls stubbed)
//   0x1343e90 OnEnter (0x34d2e50, 0x29ba760, 0x119f190, 0x119e1c0, AnimGraph_Request, 0x28ce590, the mover's
//     vf+0x80, 0x29ba730, 0x2a3eea0 and [cache+0xa8] stubbed)
//   0x1344460 OnExit (0x3674a80, 0x119e210, 0x119e140, 0xab25e0 stubbed)
//   0x1345ae0 motion through batch A 0x1344560, with 0x1345860 phases and 0x13460a0 hands (MoverStandard_Move, the
//     feet, the component lookups, 0x1346690, 0x3673d20, 0x1414080, 0xaac7a0, 0xab5290 stubbed); batch B 0x13445d0
//   0x1344d10 landing, CheckTransitions 0x1346430 and the batch 0x1346520 (0x119f3f0, 0x2c82a80, the TM slots
//     +0x5c8 / +0xb0, 0xf331d0 stubbed)
//   TransitionWallRunLeap 0x1128640 (the ctor 0x1344650 and setters 0x1345710 / 0x1345770 real; the button cache,
//     0xf30780, 0xf50c70, 0xf508b0, 0x34d2ea0, 0x3535ac0, 0x35361d0 and the request slot stubbed)
// Needs the game files. Usage: wallrun_leap_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>

#include "msm2/wallrun_leap.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::wallrun;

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

// NaNs with random payloads and signs, so operand order shows in which one survives.
float nan(Rng& r) { return FloatFromBits(0x7fc00000u | uint32_t(r.next() & 0x803fffffu)); }
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY};
  const uint64_t i = r.next() % 10;
  return i == 9 ? nan(r) : k[i];
}
Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }
Vec3 ext3(Rng& r, Vec3 v) {
  if (r.chance(3)) return {ext(r), ext(r), ext(r)};
  if (r.chance(2)) (&v.x)[r.next() % 3] = nan(r);
  return v;
}
float maybe(Rng& r, float v) { return r.chance(3) ? ext(r) : v; }
float near(Rng& r, float v) {
  switch (r.next() % 4) {
    case 0: return v;
    case 1: return std::nextafter(v, INFINITY);
    case 2: return std::nextafter(v, -INFINITY);
    default: return maybe(r, r.uni(0, 2 * v));
  }
}
Vec3 cross(const Vec3& a, const Vec3& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Mat4 rot(Rng& r) {
  const Vec3 a = unit(r), t = unit(r);
  const Vec3 b = Norm(cross(t, a)), c = cross(a, b);
  return {{{a.x, a.y, a.z, 0}, {b.x, b.y, b.z, 0}, {c.x, c.y, c.z, 0},
           {r.uni(-200, 200), r.uni(-20, 100), r.uni(-200, 200), 1}}};
}
const Mat4 kIdent = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

enum Call : uint32_t {
  kResolve, kPos, kEntity, kMatrix, kAttach, kFlagsSet, kFlagsClear, kDetach, kA8Enter, kA8Exit, kAnimReq, kRate,
  kClipFind, kClipRelease, kWingsuit, kHand, kRange, kMoverVel, kSound, kBaseExit, kRumble, kMove, kFeet1, kFeet2,
  kFeet3, kTip, kReach, kLineStart, kLineTarget, kLineRelease, kFps, kWallRun, kFall, kWallInfo, kPressed, kNormal,
  kProbe, kContact, kRef, kDir, kPoint, kRequest, kConsume
};

struct Ctx {
  std::vector<uint8_t> log[2];
  const void* self = nullptr;
  const uint8_t* base = nullptr;
  alignas(16) uint8_t cache[0x300] = {}, actor[0x90] = {}, hero[0x90] = {}, tm[0x800] = {}, graph[0xb0] = {};
  alignas(16) uint8_t probe[0x90] = {}, a8[0x10] = {}, mover[0x10] = {}, mgr[0x10] = {};
  alignas(16) uint8_t lines[0x10] = {}, drvcomp[0x10] = {}, btn[0x10] = {}, ssm[0xe40] = {}, W[0x10] = {};
  alignas(16) uint8_t ent[2][0x10] = {}, clip[3][0x410] = {}, entry[0x10] = {}, alloc[0x10] = {};
  alignas(16) WallRunLeapContact contact{};
  alignas(16) Mat4 ent_m[2]{};
  const void* tm_vt[0xc0] = {};
  const void* a8_vt[0x20] = {};
  const void* mover_vt[0x20] = {};
  const void* ssm_vt[0x20] = {};
  WallRunLeap* proc = nullptr;
  uint32_t hero_h = 0, wall_h = 0, self_h = 0, ik_next = 0;
  bool has_ent[2] = {}, has_probe = false, has_a8 = false, has_drvcomp = false, has_lines = false;
  bool has_clip[3] = {}, has_entry = false, has_contact = false;
  uint32_t clip_id[3] = {}, last_id = 0, entry_time = 0;
  int32_t hand = 0;
  float range = 0, tip = 0, reach = 0, fps = 0;
  Vec3 pos{}, mvel{};
  bool r_ik[2] = {}, r_wallrun = false, r_fall = false;
  int n_ik = 0;
  uint8_t probe88[2] = {};
  // The transition.
  bool r_pressed = false, r_probe = false, r_request = false;
  Vec3 wnormal{}, t_point{}, t_normal{};
  uint32_t t_handle = 0;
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
template <class T>
std::span<const uint8_t> bytes(const T& v) {
  return {reinterpret_cast<const uint8_t*>(&v), sizeof v};
}
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}
void put_ptr(uint8_t* at, const void* p) {
  const uint64_t v = uint64_t(p);
  std::memcpy(at, &v, 8);
}
void clear_logs() {
  for (auto& l : c.log) l.clear();
  c.n_ik = 0;
}

int ent_of(uint32_t h) {
  for (int j = 0; j < 2; ++j)
    if (c.has_ent[j] && h == (j ? c.wall_h : c.hero_h)) return j;
  return -1;
}
int clip_of(uint32_t id) {
  for (int j = 0; j < 3; ++j)
    if (c.has_clip[j] && id == c.clip_id[j]) return j;
  return -1;
}
uint32_t probe_id(uint32_t anim) { return anim * 0x9e3779b9u; }
uint32_t key_of(const uint8_t* e) { return uint32_t(get<uint16_t>(e + 8) & 0x7ff) << 20 | (get<uint32_t>(e + 0xc) & 0xfffff); }
uint64_t ref_of(const uint8_t* e) { return e ? uint64_t(e - c.ent[0]) * 0x10001ull + 0x5150 : 0x77; }
// Some function of the vector and the entity, the same on both sides.
Vec3 to_entity(const Vec3& v, const uint8_t* e, float k) {
  const float s = e ? float(e - c.ent[0]) + k : -k;
  return {v.y * s, v.z - s, v.x + 2.0f * s};
}
// TransitionData_InitBase 0x3674cd0 leaves +0x1d..+0x20 and +0x23 as they were.
void log_request(int who, const uint8_t* q) {
  call(who, kRequest), put_bytes(who, q, 0x1d), put_bytes(who, q + 0x21, 2), put_bytes(who, q + 0x24, 0x58 - 0x24);
}

struct Port final : WallRunLeapCalls {
  uint32_t ResolveHandle(uint64_t ref) override {
    call(0, kResolve), val(0, ref);
    return uint32_t(ref >> 7);
  }
  Vec3 ActorPosition() override {
    call(0, kPos);
    return c.pos;
  }
  bool EntityMatrix(uint32_t handle, Mat4* m) override {
    call(0, kEntity), val(0, handle);
    const int j = ent_of(handle);
    if (j < 0) return false;
    call(0, kMatrix);
    *m = c.ent_m[j];
    return true;
  }
  void MoverWallAttach(uint32_t handle) override { call(0, kAttach), val(0, handle); }
  void MoverFlagsSet() override { call(0, kFlagsSet); }
  void MoverFlagsClear() override { call(0, kFlagsClear); }
  void MoverWallDetach() override { call(0, kDetach), val(0, uint8_t(1)); }
  void ProbeLeap(bool on) override {
    if (c.has_probe) c.probe88[0] = on;
  }
  void A8Enter() override { call(0, kA8Enter), val(0, 4u); }
  void A8Exit() override {
    if (c.has_a8) call(0, kA8Exit), val(0, 4u);
  }
  void AnimRequest(uint32_t anim) override { call(0, kAnimReq), val(0, anim), val(0, 0u), val(0, -1.0f), val(0, 0ull); }
  void AnimRate(float rate) override { call(0, kRate), val(0, rate), val(0, 0u); }
  bool AnimReady() override { return !(c.graph[0xa0] & 1) || (c.graph[0xa8] & 1); }
  const void* ClipFind(uint32_t anim) override {
    call(0, kClipFind), val(0, anim);
    c.last_id = probe_id(anim);
    const int j = clip_of(c.last_id);
    return j < 0 ? nullptr : c.clip[j];
  }
  float ClipLength(const void* clip) override { return get<float>(static_cast<const uint8_t*>(clip) + 0x400); }
  void ClipRelease() override { call(0, kClipRelease), val(0, c.last_id); }
  const void* FindWingsuit(const void* clip, uint32_t hash) override {
    call(0, kWingsuit), val(0, uint64_t(static_cast<const uint8_t*>(clip) - c.clip[0])), val(0, hash);
    return c.has_entry ? c.entry : nullptr;
  }
  uint32_t WingsuitTime(const void* entry) override { return get<uint32_t>(static_cast<const uint8_t*>(entry) + 8); }
  int32_t WingsuitHand(const void* entry) override {
    const uint64_t w = get<uint64_t>(static_cast<const uint8_t*>(entry));
    if (!(w & 1)) return 0;
    call(0, kHand), val(0, (w & ~1ull) + 8);
    return c.hand;
  }
  float ConfigRange(const void* clip, uint32_t hash) override {
    call(0, kRange), val(0, uint64_t(static_cast<const uint8_t*>(clip) - c.clip[0])), val(0, hash);
    return c.range;
  }
  Vec3 MoverVelocity() override {
    call(0, kMoverVel), val(0, 0u);
    return c.mvel;
  }
  void EnterSound() override {
    call(0, kSound), val(0, 0xbb51c20ull), val(0, 0x60517c29u), val(0, c.self_h), val(0, 0ull), val(0, 0u);
    val(0, uint8_t(0)), val(0, 0ull), val(0, 0u), val(0, uint8_t(1)), val(0, 0.0f), val(0, 0.0f), val(0, 0ull);
    val(0, 0ull);
  }
  void BaseExit() override { call(0, kBaseExit); }
  void LaunchRumble() override {
    if (c.has_drvcomp) call(0, kRumble);
  }
  void Move(const Vec3& disp, const Vec3& facing) override { call(0, kMove), val(0, disp), val(0, facing); }
  void Feet(const Vec3& v) override {
    call(0, kFeet1), val(0, v), val(0, uint8_t(1)), val(0, 0.0f), val(0, uint8_t(1)), val(0, uint8_t(0));
    call(0, kFeet2), val(0, v), val(0, uint8_t(1)), val(0, 0.0f), val(0, uint8_t(1));
    call(0, kFeet3), val(0, v), val(0, uint8_t(1)), val(0, 0.0f), val(0, uint8_t(1));
  }
  float TimeInPhase() override {
    call(0, kTip), val(0, 0u);
    return c.tip;
  }
  float HandReach() override {
    call(0, kReach);
    return c.reach;
  }
  bool HasWebLines() override { return c.has_lines; }
  bool LineStart(uint32_t* id, uint32_t hand) override {
    call(0, kLineStart), val(0, *id), val(0, 3u), val(0, hand), val(0, 0ull), val(0, 0u), val(0, 0u);
    const bool ok = c.r_ik[hand];
    if (ok) *id = c.ik_next + hand;
    return ok;
  }
  void LineTarget(uint32_t id, uint32_t entity, const Vec3& p) override {
    call(0, kLineTarget), val(0, id), val(0, entity), val(0, p), val(0, uint8_t(0));
  }
  void LineRelease(uint32_t* id) override {
    call(0, kLineRelease), val(0, *id), val(0, 0u), val(0, 0u);
    *id = ~*id;
  }
  float FrameRate() override {
    call(0, kFps);
    return c.fps;
  }
};

struct LocalPort final : WallRunLeapLocalCalls {
  bool TryWallRun() override {
    call(0, kWallRun), val(0, 0x4043u), val(0, 0u), val(0, 0xf0be60c6u), val(0, 0.0f);
    return c.r_wallrun;
  }
  bool Fall(const Vec3& v) override {
    call(0, kFall), val(0, v), val(0, uint8_t(1)), val(0, 0u);
    return c.r_fall;
  }
  void WallInfo(const Vec3& n, const Vec3& v) override { call(0, kWallInfo), val(0, n), val(0, v); }
};

struct TransitionPort final : WallRunLeapTransitionCalls {
  bool LeapPressed() override {
    call(0, kPressed), val(0, 0xd69724b0u), val(0, 0.2f), val(0, 0ull), val(0, uint8_t(0));
    return c.r_pressed;
  }
  Vec3 WallNormal() override {
    call(0, kNormal);
    return c.wnormal;
  }
  bool ProbeTarget(Vec3* point, Vec3* normal, uint32_t* handle) override {
    call(0, kProbe), val(0, *handle);
    *point = c.t_point, *normal = c.t_normal, *handle = c.t_handle;
    return c.r_probe;
  }
  const WallRunLeapContact* Contact() override {
    call(0, kContact);
    return c.has_contact ? &c.contact : nullptr;
  }
  uint32_t HeroKey() override {
    call(0, kEntity), val(0, c.hero_h);
    const int j = ent_of(c.hero_h);
    return j < 0 ? 0 : key_of(c.ent[j]);
  }
  const uint8_t* entity(uint32_t key) {
    call(0, kEntity), val(0, key);
    const int j = ent_of(key);
    return j < 0 ? nullptr : c.ent[j];
  }
  uint64_t EntityRef(uint32_t key) override {
    const uint8_t* e = entity(key);
    call(0, kRef);
    return ref_of(e);
  }
  Vec3 DirToEntity(const Vec3& v, uint32_t key) override {
    const uint8_t* e = entity(key);
    call(0, kDir), val(0, v);
    return to_entity(v, e, 1.5f);
  }
  Vec3 PointToEntity(const Vec3& p, uint32_t key) override {
    const uint8_t* e = entity(key);
    call(0, kPoint), val(0, p);
    return to_entity(p, e, 3.25f);
  }
  bool Request(const WallRunLeapRequest& q) override {
    log_request(0, reinterpret_cast<const uint8_t*>(&q));
    return c.r_request;
  }
  bool SsmE38() override { return c.ssm[0xe38]; }
  void LeapConsume() override { call(0, kConsume), val(0, 0xd69724b0u), val(0, 0.0f), val(0, 0ull), val(0, uint8_t(0)); }
};

// Processor stubs.
MSABI uint32_t* s_resolve(const uint64_t* ref, uint32_t* out) {
  call(1, kResolve), val(1, *ref);
  *out = uint32_t(*ref >> 7);
  return out;
}
MSABI const Vec3* s_pos(const void* self) {
  need(self == c.self);
  call(1, kPos);
  return &c.pos;
}
MSABI const uint8_t* s_entity(const uint32_t* h) {
  call(1, kEntity), val(1, *h);
  const int j = ent_of(*h);
  return j < 0 ? nullptr : c.ent[j];
}
MSABI Mat4* s_matrix(const uint8_t* e, Mat4* out) {
  call(1, kMatrix);
  *out = c.ent_m[e == c.ent[1]];
  return out;
}
MSABI uint32_t* s_attach(const void* self, uint32_t* out, uint32_t handle) {
  need(self == c.self);
  call(1, kAttach), val(1, handle);
  *out = 0;
  return out;
}
MSABI void s_flags_set(const void* actor) {
  need(actor == c.actor);
  call(1, kFlagsSet);
}
MSABI void s_flags_clear(const void* actor) {
  need(actor == c.actor);
  call(1, kFlagsClear);
}
MSABI void s_detach(const void* self, uint8_t flag) {
  need(self == c.self);
  call(1, kDetach), val(1, flag);
}
MSABI void s_a8_enter(const void* o, uint32_t v) {
  need(o == c.a8);
  call(1, kA8Enter), val(1, v);
}
MSABI void s_a8_exit(const void* o, uint32_t v) {
  need(o == c.a8);
  call(1, kA8Exit), val(1, v);
}
MSABI uint32_t* s_anim_req(const void* g, uint32_t* h, uint32_t anim, uint32_t z, float f, uint64_t z2) {
  need(g == c.graph);
  call(1, kAnimReq), val(1, anim), val(1, z), val(1, f), val(1, z2);
  *h = 0;
  return h;
}
MSABI void s_rate(const void* g, float rate, uint32_t z) {
  need(g == c.graph);
  call(1, kRate), val(1, rate), val(1, z);
}
MSABI uint32_t* s_clip_probe(const void* g, uint32_t* out, uint32_t anim, uint32_t z) {
  need(g == c.graph && z == 0);
  call(1, kClipFind), val(1, anim);
  *out = probe_id(anim);
  return out;
}
MSABI const void* s_clip_lookup(const uint8_t* reg, uint32_t id) {
  need(reg == c.base + 0xba9da60);
  const int j = clip_of(id);
  return j < 0 ? nullptr : c.clip[j];
}
MSABI void s_clip_release(const void* g, uint32_t id) {
  need(g == c.graph);
  call(1, kClipRelease), val(1, id);
}
MSABI const void* s_wingsuit(const void* actor, const uint8_t* clip, uint32_t hash) {
  need(actor == c.actor);
  call(1, kWingsuit), val(1, uint64_t(clip - c.clip[0])), val(1, hash);
  return c.has_entry ? c.entry : nullptr;
}
MSABI float s_range(const void* actor, const uint8_t* clip, uint32_t hash) {
  need(actor == c.actor);
  call(1, kRange), val(1, uint64_t(clip - c.clip[0])), val(1, hash);
  return c.range;
}
// The StartWebLineEvent DDL: the ctor clears the object, vf10 its hand, the decode sets the hand.
MSABI uint8_t* s_ddl_ctor(uint8_t* obj) {
  std::memset(obj, 0, 0x178);
  return obj;
}
MSABI bool s_ddl_reset(uint8_t* obj) {
  std::memset(obj + 0x138, 0, 4);
  return true;
}
MSABI void* s_ddl_reader(uint8_t* tmp, const uint8_t* payload, uint64_t, uint64_t) {
  call(1, kHand), val(1, uint64_t(payload));
  put_ptr(tmp, payload);
  return tmp;
}
MSABI void* s_ddl_alloc() { return c.alloc; }
MSABI bool s_ddl_decode(uint8_t* obj, const uint8_t*, const uint8_t* schema, const void* alloc) {
  need(schema == c.base + 0x9c7e920 && alloc != nullptr);
  std::memcpy(obj + 0x138, &c.hand, 4);
  return true;
}
MSABI void s_ddl_nop(void*) {}
MSABI Vec3* s_mover_vel(const void* m, Vec3* out, uint32_t z) {
  need(m == c.mover);
  call(1, kMoverVel), val(1, z);
  *out = c.mvel;
  return out;
}
MSABI uint32_t* s_self_handle(const void* self, uint32_t* out) {
  need(self == c.self);
  *out = c.self_h;
  return out;
}
MSABI void s_sound(const uint8_t* sys, uint32_t hash, uint32_t h, uint64_t a3, uint32_t a4, uint8_t a5, uint64_t a6,
                   uint32_t a7, uint8_t a8, float a9, float a10, uint64_t a11, uint64_t a12) {
  call(1, kSound), val(1, uint64_t(sys - c.base)), val(1, hash), val(1, h), val(1, a3), val(1, a4), val(1, a5);
  val(1, a6), val(1, a7), val(1, a8), val(1, a9), val(1, a10), val(1, a11), val(1, a12);
}
MSABI void s_base_exit(const void* self) {
  need(self == c.self);
  call(1, kBaseExit);
}
const uint8_t* comp_at(const uint8_t* a) { return a + (get<uint16_t>(a + 0x88) ? 0x80 : 0x58); }
MSABI const void* s_comp(const uint8_t* at, const uint8_t* cls) {
  need(at == comp_at(c.actor) && cls == c.base + 0xb24c340);
  return c.has_drvcomp ? c.drvcomp : nullptr;
}
MSABI void s_rumble(const void* comp) {
  need(comp == c.drvcomp);
  call(1, kRumble);
}
MSABI void s_move(const void* m, const Vec3* disp, const Vec3* facing, uint32_t a, uint8_t b) {
  need(m == c.mover && a == 0 && b == 0);
  call(1, kMove), val(1, *disp), val(1, *facing);
}
MSABI void s_feet1(const void* m, const Vec3* v, uint8_t a, float f, uint8_t b, uint8_t d) {
  need(m == c.mgr);
  call(1, kFeet1), val(1, *v), val(1, a), val(1, f), val(1, b), val(1, d);
}
MSABI void s_feet2(const void* m, const Vec3* v, uint8_t a, float f, uint8_t b) {
  need(m == c.mgr);
  call(1, kFeet2), val(1, *v), val(1, a), val(1, f), val(1, b);
}
MSABI void s_feet3(const void* m, const Vec3* v, uint8_t a, float f, uint8_t b) {
  need(m == c.mgr);
  call(1, kFeet3), val(1, *v), val(1, a), val(1, f), val(1, b);
}
MSABI float s_tip(const void* self, uint32_t phase) {
  need(self == c.self);
  call(1, kTip), val(1, phase);
  return c.tip;
}
MSABI float s_reach(const void* cache) {
  need(cache == c.cache);
  call(1, kReach);
  return c.reach;
}
MSABI bool s_line_start(const void* lines, uint32_t* id, uint32_t a, uint32_t hand, uint64_t b, uint32_t d, uint32_t e) {
  need(lines == c.lines && hand < 2);
  call(1, kLineStart), val(1, *id), val(1, a), val(1, hand), val(1, b), val(1, d), val(1, e);
  const bool ok = c.r_ik[hand];
  if (ok) *id = c.ik_next + hand;
  return ok;
}
MSABI void s_line_target(const void* lines, uint32_t id, uint32_t entity, const Vec3* p, uint8_t z) {
  need(lines == c.lines);
  call(1, kLineTarget), val(1, id), val(1, entity), val(1, *p), val(1, z);
}
MSABI void s_line_release(const void* lines, uint32_t* id, uint32_t a, uint32_t b) {
  need(lines == c.lines);
  call(1, kLineRelease), val(1, *id), val(1, a), val(1, b);
  *id = ~*id;
}
MSABI float s_fps(const uint8_t* clock) {
  need(clock == c.base + 0xc0b28b0);
  call(1, kFps);
  return c.fps;
}
// Driver stubs.
MSABI WallRunLeap* s_proc_of(const void*) { return c.proc; }
MSABI bool s_wallrun(const void* tm, uint32_t a, uint32_t b, uint32_t hash, float f) {
  need(tm == c.tm);
  call(1, kWallRun), val(1, a), val(1, b), val(1, hash), val(1, f);
  return c.r_wallrun;
}
MSABI bool s_fall(const void* tm, const Vec3* v, uint8_t a, uint32_t b) {
  need(tm == c.tm);
  call(1, kFall), val(1, *v), val(1, a), val(1, b);
  return c.r_fall;
}
MSABI void s_wall_info(const void* actor, const Vec3* n, const Vec3* v, const void* z) {
  need(actor == c.actor && z == nullptr);
  call(1, kWallInfo), val(1, *n), val(1, *v);
}
// Transition stubs.
MSABI bool s_pressed(const void* btn, uint32_t hash, float w, uint64_t z, uint8_t z2) {
  need(btn == c.btn);
  call(1, kPressed), val(1, hash), val(1, w), val(1, z), val(1, z2);
  return c.r_pressed;
}
MSABI void s_consume(const void* btn, uint32_t hash, float w, uint64_t z, uint8_t z2) {
  need(btn == c.btn);
  call(1, kConsume), val(1, hash), val(1, w), val(1, z), val(1, z2);
}
MSABI Vec3* s_wall_normal(Vec3* out, const void* actor) {
  need(actor == c.actor);
  call(1, kNormal);
  *out = c.wnormal;
  return out;
}
MSABI bool s_probe_target(const void* W, Vec3* p, Vec3* n, uint32_t* h) {
  need(W == c.W);
  call(1, kProbe), val(1, *h);
  *p = c.t_point, *n = c.t_normal, *h = c.t_handle;
  return c.r_probe;
}
MSABI const void* s_contact(const void* W) {
  need(W == c.W);
  call(1, kContact);
  return c.has_contact ? &c.contact : nullptr;
}
MSABI void s_ref(uint64_t* ref, const uint8_t* e) {
  call(1, kRef);
  *ref = ref_of(e);
}
MSABI Vec3* s_dir(Vec3* out, const Vec3* v, const uint8_t* e) {
  call(1, kDir), val(1, *v);
  *out = to_entity(*v, e, 1.5f);
  return out;
}
MSABI Vec3* s_point(Vec3* out, const Vec3* p, const uint8_t* e) {
  call(1, kPoint), val(1, *p);
  *out = to_entity(*p, e, 3.25f);
  return out;
}
MSABI bool s_request(const void* ssm, const uint8_t* cls, const uint8_t* q) {
  need(ssm == c.ssm && cls == c.base + 0xb24c240);
  log_request(1, q);
  return c.r_request;
}

void random_proc(Rng& r, WallRunLeap& p) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof p]>(p)) b = uint8_t(r.next());
  p.actor = uint64_t(c.actor);
  p.cache = uint64_t(c.cache);
  p.hero_handle = r.chance(85) ? c.hero_h : uint32_t(r.next());
  p.wall_handle = r.chance(85) ? c.wall_h : uint32_t(r.next());
  p.hero_to_world = r.chance(10) ? kIdent : rot(r);
  p.hero_to_local = r.chance(80) ? Inverse(p.hero_to_world) : rot(r);
  p.wall_to_world = r.chance(10) ? kIdent : rot(r);
  p.wall_to_local = r.chance(80) ? Inverse(p.wall_to_world) : rot(r);
  const Vec3 base = {r.uni(-50, 50), r.uni(0, 40), r.uni(-50, 50)};
  p.pos = ext3(r, base);
  p.target = ext3(r, {base.x + r.uni(-12, 12), base.y + r.uni(-3, 8), base.z + r.uni(-12, 12)});
  p.from_normal = ext3(r, unit(r));
  p.normal = ext3(r, unit(r));
  if (r.chance(5)) p.normal = {0, p.normal.y, 0};
  p.f294 = ext3(r, unit(r));
  p.offset = r.chance(10) ? Vec3{0, 0, 0} : ext3(r, unit(r) * (r.chance(20) ? near(r, 0.01f) : r.uni(0, 1)));
  p.vel = ext3(r, unit(r) * r.uni(0, 30));
  if (r.chance(10)) p.vel = {0, p.vel.y, 0};
  if (r.chance(10)) p.vel.y = near(r, r.chance(50) ? 30.0f : 45.0f);
  for (Vec3* v : {&p.l_vel, &p.l_pos, &p.l_from_normal, &p.l_target, &p.l_normal, &p.l_f294, &p.l_offset})
    *v = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
  p.decel = maybe(r, r.uni(0, 20));
  p.fall = maybe(r, r.uni(0, 60));
  p.launch_len = maybe(r, r.uni(0.05f, 0.5f));
  p.flight_len = maybe(r, r.uni(0.05f, 1.0f));
  p.land_len = r.chance(10) ? near(r, 0.2f) : maybe(r, r.uni(0.05f, 0.5f));
  p.flight_time = maybe(r, r.uni(0, 1.5f));
  p.elapsed = r.chance(20) ? std::nextafter(p.flight_time - p.land_len, r.chance(50) ? INFINITY : -INFINITY)
                           : maybe(r, r.uni(0, 1.5f));
  p.grab_time = r.chance(10) ? near(r, 0.25f) : maybe(r, r.uni(0, 0.5f));
  p.release_time = maybe(r, r.uni(0, 0.5f));
  p.hands = uint8_t(r.next());
  p.lines[0] = uint32_t(r.next()), p.lines[1] = uint32_t(r.next());
  p.phase = r.chance(90) ? uint8_t(r.next() % 4) : uint8_t(r.next());
  p.line_set = r.chance(50) ? 0 : uint8_t(r.next());
  p.time_scale = r.chance(10) ? nan(r) : r.chance(50) ? 1.0f : maybe(r, r.uni(0, 2));
  static const uint8_t kFlags[] = {0, 1, 2, 3, 0x81, 0xfd};
  p.batch_flags = r.chance(80) ? 1 : kFlags[r.next() % 6];
}

void random_engine(Rng& r, const WallRunLeap& p) {
  for (int j = 0; j < 2; ++j) {
    c.has_ent[j] = r.chance(85);
    c.ent_m[j] = r.chance(10) ? kIdent : rot(r);
    for (int b = 8; b < 0x10; ++b) c.ent[j][b] = uint8_t(r.next());
  }
  c.has_probe = r.chance(80);
  put_ptr(c.cache + 0x290, c.has_probe ? c.probe : nullptr);
  c.has_a8 = r.chance(80);
  put_ptr(c.cache + 0xa8, c.has_a8 ? c.a8 : nullptr);
  c.has_lines = r.chance(85);
  c.has_drvcomp = r.chance(80);
  const uint16_t sel = r.chance(50) ? 0 : uint16_t(r.next());
  std::memcpy(c.actor + 0x88, &sel, 2);
  c.graph[0xa0] = uint8_t(r.next()), c.graph[0xa8] = uint8_t(r.next());
  c.pos = ext3(r, {p.target.x + r.uni(-12, 12), p.target.y + r.uni(-8, 3), p.target.z + r.uni(-12, 12)});
  if (r.chance(5)) c.pos = p.target;
  c.mvel = ext3(r, unit(r) * r.uni(0, 20));
  if (r.chance(10)) c.mvel.y = near(r, 8.0f);
  c.tip = r.chance(15) ? (r.chance(50) ? near(r, p.grab_time) : near(r, p.release_time)) : maybe(r, r.uni(0, 0.6f));
  c.reach = maybe(r, r.uni(0, 0.5f));
  c.r_ik[0] = r.chance(70), c.r_ik[1] = r.chance(70);
  c.ik_next = uint32_t(r.next());
  c.fps = r.chance(5) ? ext(r) : r.chance(50) ? 30.0f : r.uni(20, 120);
  c.self_h = uint32_t(r.next());
  for (int j = 0; j < 3; ++j) {
    c.has_clip[j] = r.chance(80);
    const float len = maybe(r, r.uni(0.05f, 1.5f));
    std::memcpy(c.clip[j] + 0x400, &len, 4);
  }
  static const uint32_t kAnims[3] = {0x370fd02e, 0x8fa5cff3, 0x6f4eda9f};
  for (int j = 0; j < 3; ++j) c.clip_id[j] = probe_id(kAnims[j]);
  c.has_entry = r.chance(80);
  const uint64_t w = (uint64_t(c.alloc) & ~1ull) | (r.chance(70) ? 1 : 0);
  put_ptr(c.entry, (const void*)w);
  c.entry_time = r.chance(10) ? uint32_t(r.next()) : __builtin_bit_cast(uint32_t, r.uni(0, 0.5f));
  std::memcpy(c.entry + 8, &c.entry_time, 4);
  static const int32_t kHands[] = {0, 1, 2, 3, -1};
  c.hand = kHands[r.next() % 5];
  c.range = r.chance(20) ? -r.uni(0, 1) : maybe(r, r.uni(0, 0.5f));
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_leap_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x34d2e50, (const void*)&s_resolve},     {0x29ba760, (const void*)&s_pos},
      {0x28a8970, (const void*)&s_entity},      {0x3967b0, (const void*)&s_matrix},
      {0x119f190, (const void*)&s_attach},      {0x119e1c0, (const void*)&s_flags_set},
      {0x119e210, (const void*)&s_flags_clear}, {0x119e140, (const void*)&s_detach},
      {0x28c7080, (const void*)&s_anim_req},    {0x28ce590, (const void*)&s_rate},
      {0x28ce180, (const void*)&s_clip_probe},  {0x28b6720, (const void*)&s_clip_lookup},
      {0x28cc150, (const void*)&s_clip_release}, {0x3256dd0, (const void*)&s_wingsuit},
      {0x3257000, (const void*)&s_range},       {0x20defa0, (const void*)&s_ddl_ctor},
      {0x20f51e0, (const void*)&s_ddl_reset},   {0x309fe10, (const void*)&s_ddl_reader},
      {0x30a47d0, (const void*)&s_ddl_alloc},   {0x30a38f0, (const void*)&s_ddl_decode},
      {0x20ed710, (const void*)&s_ddl_nop},     {0x20dfc10, (const void*)&s_ddl_nop},
      {0x29ba730, (const void*)&s_self_handle}, {0x2a3eea0, (const void*)&s_sound},
      {0x3674a80, (const void*)&s_base_exit},   {0x29bd860, (const void*)&s_comp},
      {0x29bea20, (const void*)&s_comp},        {0x1346690, (const void*)&s_rumble},
      {0x35145b0, (const void*)&s_move},        {0x350d190, (const void*)&s_feet1},
      {0x350d2f0, (const void*)&s_feet2},       {0x350d030, (const void*)&s_feet3},
      {0x3673d20, (const void*)&s_tip},         {0x1414080, (const void*)&s_reach},
      {0xaac7a0, (const void*)&s_line_start},   {0xab5290, (const void*)&s_line_target},
      {0xab25e0, (const void*)&s_line_release},   {0x2c82a80, (const void*)&s_fps},
      {0x119f3f0, (const void*)&s_proc_of},     {0xf331d0, (const void*)&s_wall_info},
      {0x1056720, (const void*)&s_pressed},     {0x1056b90, (const void*)&s_consume},
      {0xf30780, (const void*)&s_wall_normal},  {0xf50c70, (const void*)&s_probe_target},
      {0xf508b0, (const void*)&s_contact},      {0x34d2ea0, (const void*)&s_ref},
      {0x3535ac0, (const void*)&s_dir},         {0x35361d0, (const void*)&s_point},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  // The identity 0x14a019980 is filled at game start.
  std::memcpy(&o.exe.ref<float>(0xa019980), &kIdent, sizeof kIdent);
  const uint32_t type_id = 0x5a17e0a3;
  o.exe.ref<uint32_t>(0xb24c2bc) = type_id;

  c.tm_vt[0xb0 / 8] = (const void*)&s_fall;
  c.tm_vt[0x5c8 / 8] = (const void*)&s_wallrun;
  put_ptr(c.tm, c.tm_vt);
  c.a8_vt[0x50 / 8] = (const void*)&s_a8_enter;
  c.a8_vt[0x58 / 8] = (const void*)&s_a8_exit;
  put_ptr(c.a8, c.a8_vt);
  c.mover_vt[0x80 / 8] = (const void*)&s_mover_vel;
  put_ptr(c.mover, c.mover_vt);
  c.ssm_vt[0x50 / 8] = (const void*)&s_request;
  put_ptr(c.ssm, c.ssm_vt);
  put_ptr(c.cache + 0x50, c.graph);
  put_ptr(c.cache + 0xf0, c.mgr);
  put_ptr(c.cache + 0xf8, c.mover);
  put_ptr(c.cache + 0x100, c.hero);
  put_ptr(c.cache + 0x2e8, c.lines);
  put_ptr(c.tm + 0x10, c.actor);
  put_ptr(c.tm + 0x50, c.ssm);
  put_ptr(c.tm + 0x60, c.btn);
  put_ptr(c.tm + 0x658, c.cache);
  c.hero_h = 0x1234567, c.wall_h = 0x2345678;
  std::memcpy(c.hero + 0x88, &c.hero_h, 4);

  auto o_frames = o.fn<MSABI void (*)(void*)>(0x1344d50);
  auto o_toworld = o.fn<MSABI void (*)(void*)>(0x13452c0);
  auto o_tolocal = o.fn<MSABI void (*)(void*)>(0x1344e70);
  auto o_clips = o.fn<MSABI void (*)(void*)>(0x1344a30);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x1343e90);
  auto o_exit = o.fn<MSABI void (*)(void*)>(0x1344460);
  auto o_phases = o.fn<MSABI void (*)(void*)>(0x1345860);
  auto o_hands = o.fn<MSABI void (*)(void*)>(0x13460a0);
  auto o_batch_a = o.fn<MSABI void (*)(void* const*, int, float)>(0x1344560);
  auto o_batch_b = o.fn<MSABI void (*)(void* const*, int, float)>(0x13445d0);
  auto o_ct = o.fn<MSABI bool (*)(void*)>(0x1346430);
  auto o_face = o.fn<MSABI void (*)(void* const*, int, float)>(0x1346520);
  auto o_transition = o.fn<MSABI bool (*)(void*)>(0x1128640);

  Port port;
  LocalPort lport;
  TransitionPort tport;
  int n_phase[3] = {}, n_ik = 0, n_rel = 0, n_ct = 0, n_wr = 0, n_req = 0, n_leap = 0, n_left = 0;
  auto has_call = [](Call kc) {
    for (size_t j = 0; j + 4 <= c.log[1].size(); j += 1)
      if (get<uint32_t>(&c.log[1][j]) == kc) return true;
    return false;
  };
  auto probe_byte = [&](int who) {
    if (c.has_probe) val(who, who ? c.probe[0x88] : c.probe88[0]);
  };

  for (int i = 0; i < n; ++i) {
    alignas(16) WallRunLeap p;
    random_proc(r, p);
    random_engine(r, p);

    {
      alignas(16) WallRunLeap a = p, b = p;
      clear_logs();
      c.self = &a;
      o_frames(&a);
      LeapFrames(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1344d50 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1344d50 calls", i);
      a = p, b = p;
      o_toworld(&a);
      LeapToWorld(b);
      k.eq_bytes(bytes(b), bytes(a), "0x13452c0 processor", i);
      a = p, b = p;
      o_tolocal(&a);
      LeapToLocal(b);
      k.eq_bytes(bytes(b), bytes(a), "0x1344e70 processor", i);
      a = p, b = p;
      clear_logs();
      o_clips(&a);
      LeapClips(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1344a30 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1344a30 calls", i);
      n_left += (a.hands & 3) == 1;
    }

    // 0x1343e90 on a request from random bytes.
    {
      alignas(8) WallRunLeapRequest q;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) b = uint8_t(r.next());
      q.hero_ref = uint64_t(r.chance(85) ? c.hero_h : uint32_t(r.next())) << 7;
      q.wall_ref = uint64_t(r.chance(85) ? c.wall_h : uint32_t(r.next())) << 7;
      q.l_from_normal = ext3(r, unit(r));
      q.l_point = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
      q.l_normal = ext3(r, unit(r));
      alignas(16) WallRunLeap a = p, b = p;
      c.probe[0x88] = c.probe88[0] = uint8_t(r.next());
      put_ptr(c.cache + 0xa8, c.a8);
      clear_logs();
      c.self = &a;
      o_enter(&a, &q);
      probe_byte(1);
      c.self = &b;
      LeapOnEnter(b, q, port);
      probe_byte(0);
      k.eq_bytes(bytes(b), bytes(a), "0x1343e90 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1343e90 calls", i);
      put_ptr(c.cache + 0xa8, c.has_a8 ? c.a8 : nullptr);
      if (r.chance(50)) p = a;
    }

    // 0x1345860 and 0x13460a0 alone.
    {
      alignas(16) WallRunLeap a = p, b = p;
      clear_logs();
      c.self = &a;
      o_phases(&a);
      c.self = &b;
      LeapPhases(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1345860 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1345860 calls", i);
      if (p.phase < 3) n_phase[p.phase] += a.phase != p.phase;
      a = p, b = p;
      clear_logs();
      c.self = &a;
      o_hands(&a);
      c.self = &b;
      LeapHands(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x13460a0 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x13460a0 calls", i);
      n_ik += has_call(kLineTarget);
      n_rel += has_call(kLineRelease);
    }

    // Batch A over three copies with their own flags and time scales, one processor per call; then batch B.
    {
      alignas(16) WallRunLeap a[3], b[3];
      void* ap[4] = {};
      const float dt = r.chance(5) ? nan(r) : r.chance(3) ? ext(r) : r.uni(0, 0.05f);
      for (int j = 0; j < 3; ++j) {
        a[j] = p;
        if (j) {
          a[j].phase = uint8_t(r.next() % 4);
          a[j].time_scale = r.chance(50) ? 1.0f : r.uni(0, 2);
          static const uint8_t kFlags[] = {0, 1, 2, 3, 0x81, 0xfd};
          a[j].batch_flags = r.chance(70) ? 1 : kFlags[r.next() % 6];
        }
        b[j] = a[j];
        ap[j] = &a[j];
      }
      clear_logs();
      for (int j = 0; j < 3; ++j) {
        c.self = &a[j];
        o_batch_a(&ap[j], 1, dt);
        c.self = &b[j];
        LeapUpdate(b[j], dt, port);
      }
      for (int j = 0; j < 3; ++j) k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x1344560 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1344560 calls", i);
      clear_logs();
      for (int j = 0; j < 3; ++j) {
        b[j] = a[j];
        c.self = &a[j];
        o_batch_b(&ap[j], 1, dt);
        LeapRefresh(b[j], port);
      }
      for (int j = 0; j < 3; ++j) k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x13445d0 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x13445d0 calls", i);
      p = a[0];
    }

    // The driver: CheckTransitions and the batch 0x1346520.
    {
      alignas(16) WallRunLeapLocal d;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof d]>(d)) b = uint8_t(r.next());
      d.actor = uint64_t(c.actor);
      d.tm = uint64_t(c.tm);
      static const uint8_t kFlags[] = {0, 1, 2, 3, 0x81, 0xfd};
      d.batch_flags = r.chance(80) ? 1 : kFlags[r.next() % 6];
      if (r.chance(30)) {
        const float f = c.fps == 0.0f ? 30.0f : c.fps;
        p.elapsed = std::nextafter(p.flight_time - 1.0f / f, r.chance(50) ? INFINITY : -INFINITY);
      }
      c.r_wallrun = r.chance(50), c.r_fall = r.chance(50);
      c.proc = &p;
      clear_logs();
      const bool ra = o_ct(&d);
      const bool rb = LeapCheckTransitions(p, port, lport);
      k.eq_u32(rb, ra, "0x1346430 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1346430 calls", i);
      n_ct += ra;
      n_wr += has_call(kWallRun);
      void* dp[2] = {&d, nullptr};
      clear_logs();
      o_face(dp, 1, 0.0f);
      LeapFace(d, p, lport);
      k.eq_bytes(c.log[0], c.log[1], "0x1346520 calls", i);
    }

    // 0x1344460.
    {
      alignas(16) WallRunLeap a = p, b = p;
      put_ptr(c.cache + 0x2e8, c.has_lines ? c.lines : nullptr);
      c.probe[0x88] = c.probe88[0] = uint8_t(r.next());
      clear_logs();
      c.self = &a;
      o_exit(&a);
      probe_byte(1);
      c.self = &b;
      LeapOnExit(b, port);
      probe_byte(0);
      k.eq_bytes(bytes(b), bytes(a), "0x1344460 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1344460 calls", i);
      put_ptr(c.cache + 0x2e8, c.lines);
    }

    // TransitionWallRunLeap.
    {
      WallRunLeapTm tm;
      tm.f7c0 = uint32_t(r.next()) & (r.chance(80) ? ~(1u << 23) : ~0u);
      tm.stick = ext3(r, unit(r));
      tm.stick_mag = r.chance(20) ? near(r, 0.02f) : maybe(r, r.uni(0, 1));
      c.wnormal = ext3(r, unit(r));
      if (r.chance(15)) c.wnormal = {-tm.stick.x * 0.5f, -tm.stick.y * 0.5f, -tm.stick.z * 0.5f};
      std::memcpy(c.tm + 0x7c0, &tm.f7c0, 4);
      std::memcpy(c.tm + 0x760, &tm.stick, 12);
      std::memcpy(c.tm + 0x7d4, &tm.stick_mag, 4);
      c.r_pressed = r.chance(80), c.r_probe = r.chance(80), c.r_request = r.chance(70);
      c.t_point = ext3(r, {r.uni(-50, 50), r.uni(0, 40), r.uni(-50, 50)});
      c.t_normal = ext3(r, unit(r));
      c.t_handle = r.chance(80) ? c.wall_h : uint32_t(r.next());
      c.has_contact = r.chance(50);
      c.contact.active = uint8_t(r.chance(50) ? 0 : r.next());
      c.contact.done = uint8_t(r.chance(50) ? 0 : r.next());
      c.ssm[0xe38] = uint8_t(r.chance(50) ? 0 : r.next());
      put_ptr(c.cache + 0x290, c.W);
      clear_logs();
      const bool ra = o_transition(c.tm);
      const bool rb = TransitionWallRunLeap(tm, type_id, tport);
      k.eq_u32(rb, ra, "0x1128640 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1128640 calls", i);
      n_req += has_call(kRequest);
      n_leap += ra;
    }
  }
  std::fprintf(stderr,
               "%d cases: %d left hands, phase ends %d/%d/%d, %d web line starts, %d line releases, %d landings, "
               "%d driver exits, %d leap requests, %d leaps\n",
               n, n_left, n_phase[0], n_phase[1], n_phase[2], n_ik, n_rel, n_wr, n_ct, n_req,
               n_leap);
  return k.report();
}
