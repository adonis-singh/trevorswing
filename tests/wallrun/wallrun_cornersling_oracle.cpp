// Oracle test of HeroStateWallRunCornerSling and its driver (port/wallrun/cornersling.cpp): the original functions
// from Spider-Man2.exe with their engine calls patched to stubs, and the port, on random states. Compares the
// whole processor (0x200 bytes) and driver (0x210), the request, the results, the camera byte and the call logs.
//   0x1341f30 request ctor (0x119e0f0, 0x34d2b30, 0x34d2f80 real)
//   0x1128820 TransitionWallRunCornerSling with 0x1342840 / 0x13427f0 (input 0x29e1050 / 0x29df9b0, 0x1056720,
//     0x28a8970, 0x34d2ea0, 0x3535ac0, 0x34d2d20, [tm+0x50] vf+0x50, 0x1056b90 stubbed)
//   0x1341a70 OnEnter (State_OnEnter, 0x13423b0, 0x1342550, 0x307b620, BasisFromDirection real; 0x34d2e50,
//     0x28a8970, 0x119f190, 0x28cebc0, AnimGraph_Request, the mover's vf+0x80, 0x28ce590, [cache+0xa8] vf+0x50,
//     0x119e1c0, 0x28d2480, 0x28b6720, 0x3257000, 0x28ccad0, 0x29ba760, 0x107e070, 0x10ece70, 0x29ba730,
//     0x2a3eea0 stubbed), the setup 0x1342010 alone
//   0x1342ea0 web line and arm (0x28cc750, 0x107dd00, 0xaac7a0, 0xab5290, 0xab25e0 stubbed; EngineAtan2 real)
//   the motion batch 0x1341e40 (0x28c8f30, MoverStandard_Move stubbed), the frame batch 0x1341eb0
//   0x13423a0 / 0x1341f90 end tests (0x3673e50, State_TimeInPhase stubbed), 0x1341db0 OnExit (0x3674a80,
//     [cache+0xa8] vf+0x58, 0x119e210, 0x119e140 stubbed)
//   driver 0x13431b0 OnEnter (0x3678b70, 0x13439b0, 0x1343b50 real), 0x1343370 CheckTransitions (0x119f3f0,
//     the TM slot +0x5c8, 0x107dd60, 0xf2fcf0, the component lookups and vf+0x78 of 0xf3b8b0, 0x119fac0 stubbed;
//     0xf3b8b0, JumpData_Ctor / SetDirection / SetType real), 0x1343610 OnExit (0x119f330 stubbed), the camera
//     batch 0x13436e0 (State_TimeInState, 0x28cc700, 0x105fce0, 0x29ba130 stubbed)
// Needs the game files. Usage: wallrun_cornersling_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>

#include "msm2/wallrun_cornersling.h"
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

// NaN storm cases put NaNs with random payloads and signs in most inputs, so operand order shows in which one
// survives.
bool g_storm = false;
float nan(Rng& r) { return FloatFromBits(0x7fc00000u | uint32_t(r.next() & 0x803fffffu)); }
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY};
  const uint64_t i = r.next() % 10;
  return i == 9 ? nan(r) : k[i];
}
Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }
Vec3 ext3(Rng& r, Vec3 v) {
  if (g_storm)
    for (int j = 0; j < 3; ++j)
      if (r.chance(30)) (&v.x)[j] = nan(r);
  if (r.chance(3)) return {ext(r), ext(r), ext(r)};
  if (r.chance(2)) (&v.x)[r.next() % 3] = nan(r);
  return v;
}
float maybe(Rng& r, float v) { return g_storm && r.chance(30) ? nan(r) : r.chance(3) ? ext(r) : v; }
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
  Mat4 m = {{{a.x, a.y, a.z, 0}, {b.x, b.y, b.z, 0}, {c.x, c.y, c.z, 0},
             {r.uni(-200, 200), r.uni(-20, 100), r.uni(-200, 200), 1}}};
  if (g_storm)
    for (auto& row : m.r)
      for (int j = 0; j < 4; ++j)
        if (r.chance(10)) (&row.x)[j] = nan(r);
  return m;
}
// A sling direction: zero (exactly or with NaNs, which count as zero) in some cases.
Vec3 sling_of(Rng& r) {
  if (r.chance(8)) return {0.0f, r.chance(50) ? 0.0f : -0.0f, 0.0f};
  if (r.chance(4)) return {nan(r), 0.0f, r.chance(50) ? nan(r) : 0.0f};
  return ext3(r, unit(r));
}

enum Call : uint32_t {
  kResolve, kEntity, kFromEntity, kToEnt, kResolveRef, kInputFind, kAnalog, kPressed, kRequest, kConsume,
  kAttach, kArm, kAnimReq, kMoverVel, kRate, kA8Enter, kA8Exit, kFlagsSet, kFlagsClear, kRange, kRoot, kPos,
  kTravCfg, kCamCorner, kSound, kLayer, kSwingCfg, kLineStart, kLineTarget, kLineRelease, kFacing, kMove,
  kBaseExit, kDetach, kTip, kNearEnd, kWallRun, kConfig, kGravity, kComp, kPlatVel, kJump, kBaseLocalExit, kTis,
  kPhase, kHint, kUnschedule
};

struct Ctx {
  std::vector<uint8_t> log[2];
  const uint8_t* base = nullptr;
  alignas(16) uint8_t cache[0x300] = {}, actor[0x100] = {}, tm[0x800] = {}, tm48[0x60] = {}, tm658[0x110] = {},
                      tm100[0x90] = {}, tm50[0xe40] = {}, input[0x10] = {}, entry[0x10] = {}, buttons[0x10] = {},
                      went[0x10] = {}, graph[0x560] = {}, clip[0x410] = {}, a8[0x10] = {}, mover[0x10] = {},
                      cam180[0x10] = {}, cache80[0x10] = {}, trav[0x2000] = {}, wrcfg[0x160] = {},
                      swingcfg[0x800] = {}, lines[0x10] = {}, camera[0xe70] = {}, comp_obj[0x410] = {},
                      plat_ent[0x10] = {};
  alignas(16) float xform[0x20] = {};
  alignas(16) Mat4 actor_m{};
  const void* tm_vt[0xc0] = {};
  const void* tm50_vt[0x20] = {};
  const void* a8_vt[0x20] = {};
  const void* mover_vt[0x20] = {};
  const void* comp_vt[0x20] = {};
  const void* proc_self = nullptr;
  const void* drv_self = nullptr;
  WallRunCornerSling* proc = nullptr;
  uint32_t wall_h = 0, arm_hash = 0, line_next = 0, actor_id = 0;
  uint64_t wall_ref = 0;
  bool has_wall_ent = true, has_graph = true, has_a8 = true, has_lines = true, has_cache80 = true,
       has_camera = true, has_cam180 = true, has_actor_m = true, has_entry = true, r_analog = false,
       r_pressed = false, r_request = false, r_wallrun = false, r_jump = false, near_end = false, comp = false,
       ent_resolves = false;
  uint8_t facing = 0, cam_e64 = 0;
  Vec3 mover_v{}, root_t{}, pos{}, pv{}, turn_to{};
  float lt = 0, tip = 0, t_drv = 0, phase = 0, grav = 0, range[3] = {};
} c;

constexpr uint32_t kPlatH = 0xfedcba98u;  // even, so never a resolve_of value, and above any wall handle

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
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
void put_ptr(uint8_t* at, const void* p) { put(at, uint64_t(p)); }
void clear_logs() {
  for (auto& l : c.log) l.clear();
}
uint32_t resolve_of(uint64_t ref) { return uint32_t(ref ^ (ref >> 29)) | 1; }
int range_of(uint32_t hash) { return hash == 0xc2b52c3bu ? 0 : hash == 0x430d2232u ? 1 : 2; }
const uint8_t* ent_of(uint32_t h) { return h == c.wall_h && c.has_wall_ent ? c.went : nullptr; }
Vec3 xf(const Vec3& v, const uint8_t* e) { return e ? Vec3{v.y, v.z, v.x} : v; }
// The ctor 0x1341f30 leaves the base's +0x1d..+0x20 and +0x23 as they were.
void log_data(int who, const uint8_t* d) {
  call(who, kRequest), put_bytes(who, d, 0x1d), put_bytes(who, d + 0x21, 2), put_bytes(who, d + 0x24, 0x2c);
}
// JumpData_Ctor 0x12dec80 leaves +0x1d..+0x20, +0x23, +0x93, +0x9a bits 2..7 and +0x9b as they were.
void log_jump(int who, const uint8_t* d) {
  call(who, kJump), put_bytes(who, d, 0x1d), put_bytes(who, d + 0x21, 2), put_bytes(who, d + 0x24, 0x93 - 0x24);
  put_bytes(who, d + 0x94, 0x9a - 0x94), val(who, uint8_t(d[0x9a] & 3));
}
bool log_platform(int who, Vec3* v) {
  call(who, kComp);
  if (!c.comp) return false;
  call(who, kEntity), val(who, kPlatH);
  if (c.ent_resolves) return false;
  call(who, kPlatVel);
  *v = c.pv;
  return true;
}
// 0x28c8f30: the facing it was given and the request; it turns the facing to c.turn_to when it returns nonzero.
uint8_t turn(int who, Vec3* facing, const uint8_t* params) {
  call(who, kFacing), val(who, *facing), put_bytes(who, params, 0x1b);
  if (c.facing) *facing = c.turn_to;
  return c.facing;
}

struct TPort final : WallRunCornerSlingTransitionCalls {
  bool Blocked() override { return get<uint32_t>(c.tm + 0x7c0) >> 25 & 1; }
  Vec3 Stick() override { return get<Vec3>(c.tm + 0x760); }
  bool JumpAnalog() override {
    if (!get<const void*>(c.tm48 + 0x50)) return false;
    call(0, kInputFind), val(0, 0x5f911068u);
    if (!c.has_entry) return false;
    call(0, kAnalog), val(0, 0u);
    return c.r_analog;
  }
  bool JumpPressed() override {
    call(0, kPressed), val(0, 0x5f911068u), val(0, 0.3f), val(0, 0u), val(0, uint8_t(0));
    return c.r_pressed;
  }
  uint32_t WallHandle() override {
    const uint32_t h = get<uint32_t>(c.tm100 + 0x88);
    call(0, kEntity), val(0, h);
    return ent_of(h) ? c.wall_h : 0;
  }
  uint64_t WallRef(uint32_t handle) override {
    call(0, kEntity), val(0, handle);
    const uint8_t* e = ent_of(handle);
    call(0, kFromEntity), val(0, uint8_t(e != nullptr));
    return e ? c.wall_ref : 0;
  }
  Vec3 ToEntity(const Vec3& v, uint32_t handle) override {
    call(0, kEntity), val(0, handle);
    const uint8_t* e = ent_of(handle);
    call(0, kToEnt), val(0, v), val(0, uint8_t(e != nullptr));
    return xf(v, e);
  }
  Vec3 ToEntityRef(const Vec3& v, uint64_t ref) override {
    call(0, kResolveRef), val(0, ref);
    const uint8_t* e = ref == c.wall_ref && c.has_wall_ent ? c.went : nullptr;
    call(0, kToEnt), val(0, v), val(0, uint8_t(e != nullptr));
    return xf(v, e);
  }
  bool Request(const WallRunCornerSlingData& q) override {
    log_data(0, reinterpret_cast<const uint8_t*>(&q));
    return c.r_request;
  }
  bool TmE38() override { return c.tm50[0xe38]; }
  void ConsumeJump() override { call(0, kConsume), val(0, 0x5f911068u), val(0, 0.0f), val(0, 0u), val(0, uint8_t(0)); }
};

// The calls the processor and the driver share.
template <class B>
struct Common : B {
  uint32_t ResolveHandle(uint64_t ref) override {
    call(0, kResolve), val(0, ref);
    return resolve_of(ref);
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* s) override {
    call(0, kEntity), val(0, handle);
    const uint8_t* e = ent_of(handle);
    if (!e) return false;
    const uint8_t* x = get<const uint8_t*>(e);
    if (!x) return false;
    std::memcpy(m, x, sizeof *m);
    std::memcpy(s, x + 0x70, sizeof *s);
    return true;
  }
  Vec3 MoverVelocity() override {
    call(0, kMoverVel), val(0, uint8_t(1));
    return c.mover_v;
  }
  void SoundEvent(uint32_t hash) override { call(0, kSound), val(0, hash), val(0, c.actor_id); }
};

struct Port final : Common<WallRunCornerSlingCalls> {
  void MoverWallAttach(uint32_t handle) override { call(0, kAttach), val(0, handle); }
  void ArmAngle(float a) override { call(0, kArm), val(0, c.arm_hash), val(0, a); }
  void AnimRequest(uint32_t anim) override { call(0, kAnimReq), val(0, anim), val(0, 0u), val(0, -1.0f), val(0, 0ull); }
  void AnimRate(float rate) override { call(0, kRate), val(0, rate), val(0, 0u); }
  void A8Enter() override { call(0, kA8Enter), val(0, 4u); }
  void MoverFlagsSet() override { call(0, kFlagsSet); }
  bool HasCamera180() override { return c.has_cam180; }
  float CameraFov() override {
    call(0, kTravCfg);
    return get<float>(c.trav + 0x1fb4);
  }
  void CameraCorner(float fov) override { call(0, kCamCorner), val(0, fov), val(0, uint8_t(0x1a)); }
  const void* PlayingClip() override { return c.clip; }
  float ClipLength(const void* clip) override { return get<float>(static_cast<const uint8_t*>(clip) + 0x400); }
  float ConfigRange(const void* clip, uint32_t hash) override {
    call(0, kRange), val(0, uint64_t(static_cast<const uint8_t*>(clip) - c.clip)), val(0, hash);
    return c.range[range_of(hash)];
  }
  bool AnimNearEnd(float t) override {
    call(0, kNearEnd), val(0, t), val(0, 0u);
    return c.near_end;
  }
  Vec3 ClipRoot() override {
    call(0, kRoot);
    return c.root_t;
  }
  Vec3 ActorPosition() override {
    call(0, kPos);
    return c.pos;
  }
  bool HasGraph() override { return c.has_graph; }
  float LayerTime() override {
    call(0, kLayer), val(0, 0u);
    return c.lt;
  }
  bool HasWebLines() override { return c.has_lines; }
  bool HasCache80() override { return c.has_cache80; }
  void LineStart(uint32_t* id, bool right) override {
    call(0, kSwingCfg);
    call(0, kLineStart), val(0, *id), val(0, 1u), val(0, uint32_t(right)), val(0, 0x7d8ull), val(0, 0u), val(0, 0u);
    *id = c.line_next;
  }
  void LineTarget(uint32_t id, uint32_t handle, const Vec3& p) override {
    call(0, kLineTarget), val(0, id), val(0, handle), val(0, p), val(0, uint8_t(0));
  }
  void LineRelease(uint32_t* id) override {
    call(0, kLineRelease), val(0, *id), val(0, 0u), val(0, 0u);
    *id = ~*id;
  }
  const Mat4* ActorMatrix() override { return c.has_actor_m ? &c.actor_m : nullptr; }
  Vec3 GraphVelocity() override { return get<Vec3>(c.graph + 0x54c); }
  uint8_t Facing(Vec3* facing, const FacingRequest& r) override {
    uint8_t prm[0x1b];
    put(prm, r.dir), put(prm + 0xc, r.max_rate), put(prm + 0x10, r.f10), put(prm + 0x14, r.f14);
    prm[0x18] = r.f18, prm[0x19] = r.f19, prm[0x1a] = r.f1a;
    return turn(0, facing, prm);
  }
  void Move(const Vec3& vel, const Vec3& facing, uint8_t turned) override {
    call(0, kMove), val(0, vel), val(0, facing), val(0, turned), val(0, uint8_t(0));
  }
  void BaseExit() override { call(0, kBaseExit); }
  void A8Exit() override {
    if (c.has_a8) call(0, kA8Exit), val(0, 4u);
  }
  void MoverFlagsClear() override { call(0, kFlagsClear); }
  void MoverWallDetach() override { call(0, kDetach), val(0, uint8_t(1)); }
  float TimeInPhase() override {
    call(0, kTip), val(0, 0u);
    return c.tip;
  }
};

struct LPort final : Common<WallRunCornerSlingLocalCalls> {
  void CameraCorner(bool on) override {
    if (c.has_camera) c.cam_e64 = on;
  }
  bool TryWallRun() override {
    call(0, kWallRun), val(0, 0u), val(0, 0u), val(0, 0u), val(0, 0.0f);
    return c.r_wallrun;
  }
  WallRunCornerSlingJump CornerJump() override {
    call(0, kConfig);
    WallRunCornerSlingJump j;
    std::memcpy(&j, c.wrcfg + 0x140, sizeof j);
    return j;
  }
  float HeroGravity() override {
    call(0, kGravity);
    return c.grav;
  }
  bool PlatformVelocity(Vec3* v) override { return log_platform(0, v); }
  bool RequestJump(const state::FallData& d) override {
    log_jump(0, reinterpret_cast<const uint8_t*>(&d));
    return c.r_jump;
  }
  void BaseLocalExit() override { call(0, kBaseLocalExit); }
  float TimeInState() override {
    call(0, kTis);
    return c.t_drv;
  }
  float LayerPhase() override {
    call(0, kPhase), val(0, 0u);
    return c.phase;
  }
  void CameraHint(const WallRunCornerCameraHint& h) override {
    call(0, kHint), val(0, 0u), put_bytes(0, &h, 0x38), val(0, h.f40);
  }
  void Unschedule() override { call(0, kUnschedule), val(0, uint16_t(1)); }
};

// Transition stubs.
MSABI const void* s_input_find(const void* o, const uint8_t* key) {
  need(o == c.input && get<uint64_t>(key) == uint64_t(c.input));
  call(1, kInputFind), val(1, get<uint32_t>(key + 0x14));
  return c.has_entry ? c.entry : nullptr;
}
MSABI bool s_analog(const void* o, const void* e, uint32_t z) {
  need(o == c.input && e == c.entry);
  call(1, kAnalog), val(1, z);
  return c.r_analog;
}
MSABI bool s_pressed(const void* bc, uint32_t action, float window, uint32_t a, uint64_t b) {
  need(bc == c.buttons);
  call(1, kPressed), val(1, action), val(1, window), val(1, a), val(1, uint8_t(b));
  return c.r_pressed;
}
MSABI const uint8_t* s_entity(const uint32_t* h) {
  call(1, kEntity), val(1, *h);
  return *h == kPlatH ? c.plat_ent : ent_of(*h);
}
MSABI uint64_t* s_from_entity(uint64_t* out, const uint8_t* e) {
  need(e == nullptr || e == c.went);
  call(1, kFromEntity), val(1, uint8_t(e != nullptr));
  *out = e ? c.wall_ref : 0;
  return out;
}
MSABI Vec3* s_to_entity(Vec3* out, const Vec3* v, const uint8_t* e) {
  need(e == nullptr || e == c.went);
  call(1, kToEnt), val(1, *v), val(1, uint8_t(e != nullptr));
  *out = xf(*v, e);
  return out;
}
MSABI const uint8_t* s_resolve_ref(const uint64_t* ref) {
  call(1, kResolveRef), val(1, *ref);
  return *ref == c.wall_ref && c.has_wall_ent ? c.went : nullptr;
}
MSABI bool s_request(const void* o, const uint8_t* cls, const uint8_t* d) {
  need(o == c.tm50 && cls == c.base + 0xb24c040);
  log_data(1, d);
  return c.r_request;
}
MSABI void s_consume(const void* bc, uint32_t action, float f, uint32_t a, uint64_t b) {
  need(bc == c.buttons);
  call(1, kConsume), val(1, action), val(1, f), val(1, a), val(1, uint8_t(b));
}
// Processor stubs.
MSABI uint32_t* s_resolve(const uint64_t* ref, uint32_t* out) {
  call(1, kResolve), val(1, *ref);
  *out = resolve_of(*ref);
  return out;
}
MSABI uint32_t* s_wall_attach(const void* self, uint32_t* out, uint32_t handle) {
  need(self == c.proc_self);
  call(1, kAttach), val(1, handle);
  *out = 0;
  return out;
}
MSABI void s_set_float(const void* g, uint32_t hash, float v) {
  need(g == c.graph);
  call(1, kArm), val(1, hash), val(1, v);
}
MSABI uint32_t* s_anim_req(const void* g, uint32_t* h, uint32_t anim, uint32_t z, float f, uint64_t z2) {
  need(g == c.graph);
  call(1, kAnimReq), val(1, anim), val(1, z), val(1, f), val(1, z2);
  *h = 0;
  return h;
}
MSABI Vec3* s_mover_vel(const void* m, Vec3* out, uint8_t one) {
  need(m == c.mover);
  call(1, kMoverVel), val(1, one);
  *out = c.mover_v;
  return out;
}
MSABI void s_rate(const void* g, float rate, uint32_t z) {
  need(g == c.graph);
  call(1, kRate), val(1, rate), val(1, z);
}
MSABI void s_a8_enter(const void* o, uint32_t v) {
  need(o == c.a8);
  call(1, kA8Enter), val(1, v);
}
MSABI void s_a8_exit(const void* o, uint32_t v) {
  need(o == c.a8);
  call(1, kA8Exit), val(1, v);
}
MSABI void s_flags_set(const void* actor) {
  need(actor == c.actor);
  call(1, kFlagsSet);
}
MSABI void s_flags_clear(const void* actor) {
  need(actor == c.actor);
  call(1, kFlagsClear);
}
MSABI uint32_t* s_handle_get(const uint8_t* p, uint32_t* h, uint32_t z) {
  need(p == c.graph + 0x70 && z == 0);
  *h = 0x1234;
  return h;
}
MSABI const void* s_registry(const uint8_t* reg, uint32_t h) {
  need(reg == c.base + 0xba9da60 && h == 0x1234);
  return c.clip;
}
MSABI float s_range(const void* actor, const uint8_t* clip, uint32_t hash) {
  need(actor == c.actor);
  call(1, kRange), val(1, uint64_t(clip - c.clip)), val(1, hash);
  return c.range[range_of(hash)];
}
MSABI uint8_t* s_root(const void* g, uint8_t* out) {
  need(g == c.graph);
  call(1, kRoot);
  put(out + 0x14, c.root_t);
  return out;
}
MSABI const Vec3* s_actor_pos(const void* self) {
  need(self == c.proc_self);
  call(1, kPos);
  return &c.pos;
}
MSABI const uint8_t* s_trav(const void* p) {
  need(p == c.cache80);
  call(1, kTravCfg);
  return c.trav;
}
MSABI void s_cam_corner(const void* cam, float fov, uint8_t k, const char*) {
  need(cam == c.cam180);
  call(1, kCamCorner), val(1, fov), val(1, k);
}
MSABI uint32_t* s_actor_id(const void* self, uint32_t* out) {
  need(self == c.proc_self || self == c.drv_self);
  *out = c.actor_id;
  return out;
}
MSABI void s_sound(const uint8_t* list, uint32_t hash, uint32_t id) {
  need(list == c.base + 0xbb51c20);
  call(1, kSound), val(1, hash), val(1, id);
}
MSABI float s_layer(const void* g, uint32_t z) {
  need(g == c.graph);
  call(1, kLayer), val(1, z);
  return c.lt;
}
MSABI const uint8_t* s_swingcfg() {
  call(1, kSwingCfg);
  return c.swingcfg;
}
MSABI bool s_line_start(const void* lines, uint32_t* id, uint32_t a, uint32_t hand, const uint8_t* cfg, uint32_t d,
                        uint32_t e) {
  need(lines == c.lines);
  call(1, kLineStart), val(1, *id), val(1, a), val(1, hand & 0xff), val(1, uint64_t(cfg - c.swingcfg)), val(1, d);
  val(1, e);
  *id = c.line_next;
  return true;
}
MSABI void s_line_target(const void* lines, uint32_t id, uint32_t handle, const Vec3* p, uint8_t release) {
  need(lines == c.lines);
  call(1, kLineTarget), val(1, id), val(1, handle), val(1, *p), val(1, release);
}
MSABI void s_line_release(const void* lines, uint32_t* id, uint32_t a, uint32_t b) {
  need(lines == c.lines);
  call(1, kLineRelease), val(1, *id), val(1, a), val(1, b);
  *id = ~*id;
}
MSABI uint8_t s_facing(const void* g, Vec3* facing, const uint8_t* params) {
  need(g == c.graph);
  return turn(1, facing, params);
}
MSABI void s_move(const void* m, const Vec3* vel, const Vec3* facing, uint8_t turned, uint8_t z) {
  need(m == c.mover);
  call(1, kMove), val(1, *vel), val(1, *facing), val(1, turned), val(1, z);
}
MSABI void s_base_exit(const void* self) {
  need(self == c.proc_self);
  call(1, kBaseExit);
}
MSABI void s_detach(const void* self, uint8_t flag) {
  need(self == c.proc_self);
  call(1, kDetach), val(1, flag);
}
MSABI float s_tip(const void* self, uint32_t z) {
  need(self == c.proc_self);
  call(1, kTip), val(1, z);
  return c.tip;
}
MSABI bool s_near_end(const void* self, float t, uint32_t z) {
  need(self == c.proc_self);
  call(1, kNearEnd), val(1, t), val(1, z);
  return c.near_end;
}
// Driver stubs.
MSABI WallRunCornerSling* s_proc_of(const void* d) {
  need(d == c.drv_self);
  return c.proc;
}
MSABI bool s_wallrun(const void* tm, uint32_t a, uint32_t b, uint32_t d, float f) {
  need(tm == c.tm);
  call(1, kWallRun), val(1, a), val(1, b), val(1, d), val(1, f);
  return c.r_wallrun;
}
MSABI const uint8_t* s_config(const void* p) {
  need(p == c.cache80);
  call(1, kConfig);
  return c.wrcfg;
}
MSABI float s_gravity(const void* actor) {
  need(actor == c.actor);
  call(1, kGravity);
  return c.grav;
}
MSABI void* s_comp(const uint8_t* cls) {
  need(cls == c.base + 0xc22b320);
  call(1, kComp);
  return c.comp ? c.comp_obj : nullptr;
}
MSABI void* s_comp_860(const uint8_t* list, const uint8_t* cls) { return need(list == c.actor + 0x80), s_comp(cls); }
MSABI void* s_comp_a20(const uint8_t* list, const uint8_t* cls) { return need(list == c.actor + 0x58), s_comp(cls); }
MSABI const void* s_plat_resolve(const uint8_t* e) {
  need(e == c.plat_ent);
  return c.ent_resolves ? e : nullptr;
}
MSABI Vec3* s_plat_vel(const void* comp, Vec3* out) {
  need(comp == c.comp_obj);
  call(1, kPlatVel);
  *out = c.pv;
  return out;
}
MSABI bool s_request_jump(const void* d, const uint8_t* cls, const uint8_t* data) {
  need(d == c.drv_self && cls == c.base + 0xb245e90);
  log_jump(1, data);
  return c.r_jump;
}
MSABI void s_base_local_exit(const void* d) {
  need(d == c.drv_self);
  call(1, kBaseLocalExit);
}
MSABI float s_tis(const void* self) {
  need(self == c.drv_self);
  call(1, kTis);
  return c.t_drv;
}
MSABI float s_phase(const void* g, uint32_t z) {
  need(g == c.graph);
  call(1, kPhase), val(1, z);
  return c.phase;
}
MSABI void s_hint(const void* cam, uint32_t* out, uint32_t z, const uint8_t* h) {
  need(cam == c.camera && get<uint64_t>(h + 0x38) == uint64_t(c.base + 0x545bb28));
  call(1, kHint), val(1, z), put_bytes(1, h, 0x38), val(1, get<uint32_t>(h + 0x40));
  *out = 0;
}
MSABI void s_unschedule(const void* d, uint16_t phase) {
  need(d == c.drv_self);
  call(1, kUnschedule), val(1, phase);
}

static const uint8_t kFlags[] = {0, 1, 2, 3, 0x81, 0xfd};

// The wall entity: its handle from the +8 / +0xc fields as TransitionWallRunCornerSling builds it, its transform
// with a scale row at +0x70 (some scales 0 or NaN).
void random_wall(Rng& r) {
  put(c.went + 8, uint16_t(r.next()));
  put(c.went + 0xc, uint32_t(r.next()));
  c.wall_h = (uint32_t(get<uint16_t>(c.went + 8) & 0x7ff) << 20) | (get<uint32_t>(c.went + 0xc) & 0xfffff);
  c.has_wall_ent = r.chance(85);
  put_ptr(c.went, r.chance(90) ? c.xform : nullptr);
  const Mat4 m = rot(r);
  std::memcpy(c.xform, &m, sizeof m);
  for (int j = 0; j < 3; ++j)
    c.xform[0x1c + j] = r.chance(5) ? (r.chance(50) ? 0.0f : nan(r)) : r.chance(60) ? 1.0f : r.uni(0.5f, 2);
  c.wall_ref = r.next() | 1;
}

void random_proc(Rng& r, WallRunCornerSling& p) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof p]>(p)) b = uint8_t(r.next());
  p.actor = uint64_t(c.actor);
  p.cache = uint64_t(c.cache);
  p.time_scale = maybe(r, r.uni(0, 2));
  p.batch_flags = r.chance(80) ? 1 : kFlags[r.next() % 6];
  p.wall_handle = r.chance(80) ? c.wall_h : uint32_t(r.next()) | 1;
  p.to_world = rot(r);
  p.to_local = rot(r);
  p.vel_dir = ext3(r, unit(r));
  p.l_vel_dir = ext3(r, unit(r));
  p.dir = ext3(r, unit(r));
  if (r.chance(5)) p.dir = {0, 0, 0};
  p.l_dir = ext3(r, unit(r));
  p.sling = sling_of(r);
  p.l_sling = sling_of(r);
  p.point = ext3(r, {r.uni(-200, 200), r.uni(0, 80), r.uni(-200, 200)});
  p.l_point = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
  p.anim_end = r.chance(30) ? FloatFromBits(0x7149f2ca) : maybe(r, r.uni(0, 1));
  p.gain_vel = r.chance(30) ? 5.0f : maybe(r, r.uni(0, 5));
  p.gain_dir = r.chance(30) ? 5.0f : maybe(r, r.uni(0, 5));
  p.line_from = maybe(r, r.uni(0, 0.4f));
  p.line_to = maybe(r, r.uni(0.2f, 1));
  p.line = r.chance(50) ? 0 : uint32_t(r.next());
}

void random_engine(Rng& r, const WallRunCornerSling& p) {
  c.has_graph = true, c.has_a8 = true, c.has_camera = true;
  c.has_lines = r.chance(85);
  c.has_cache80 = r.chance(90);
  c.has_cam180 = r.chance(80);
  c.has_actor_m = r.chance(90);
  put_ptr(c.cache + 0x50, c.graph);
  put_ptr(c.cache + 0x80, c.cache80);
  put_ptr(c.cache + 0xa8, c.a8);
  put_ptr(c.cache + 0x108, c.camera);
  put_ptr(c.cache + 0x180, c.has_cam180 ? c.cam180 : nullptr);
  put_ptr(c.cache + 0x2e8, c.has_lines ? c.lines : nullptr);
  c.actor_m = rot(r);
  put_ptr(c.actor, c.has_actor_m ? &c.actor_m : nullptr);
  put(c.actor + 0x88, uint16_t(r.chance(50) ? 0 : r.next()));
  put(c.graph + 0x54c, ext3(r, unit(r) * r.uni(0, 30)));
  c.mover_v = ext3(r, unit(r) * (r.chance(30) ? 25.0f : r.uni(0, 50)));
  if (r.chance(5)) c.mover_v.x = c.mover_v.z = 0.0f;
  c.root_t = ext3(r, unit(r) * r.uni(0, 3));
  if (r.chance(5)) c.root_t = {0, 0, 0};
  c.pos = ext3(r, {r.uni(-200, 200), r.uni(0, 80), r.uni(-200, 200)});
  if (r.chance(5)) c.pos = {p.point.x, p.point.y - 1.7f, p.point.z};
  switch (r.next() % 3) {
    case 0: c.lt = near(r, p.line_from); break;
    case 1: c.lt = near(r, p.line_to); break;
    default: c.lt = maybe(r, r.uni(0, 1));
  }
  c.tip = r.chance(30) ? near(r, p.anim_end) : maybe(r, r.uni(0, 1));
  c.t_drv = r.chance(30) ? near(r, 0.05f) : maybe(r, r.uni(0, 0.5f));
  c.phase = maybe(r, r.uni(0, 1));
  c.near_end = r.chance(40);
  c.facing = r.chance(30) ? 0 : uint8_t(r.next());
  c.turn_to = ext3(r, unit(r));
  c.line_next = uint32_t(r.next());
  c.actor_id = uint32_t(r.next());
  c.grav = maybe(r, r.uni(10, 40));
  put(c.trav + 0x1fb4, maybe(r, r.uni(-90, 90)));
  const float jcfg[5] = {maybe(r, r.uni(0, 10)), r.chance(60) ? 32.0f : maybe(r, r.uni(0, 40)),
                         r.chance(60) ? 20.0f : maybe(r, r.uni(0, 30)), r.chance(60) ? 0.15f : maybe(r, r.uni(0.05f, 1)),
                         r.chance(60) ? 0.5f : maybe(r, r.uni(0, 3))};
  std::memcpy(c.wrcfg + 0x140, jcfg, sizeof jcfg);
  for (auto& v : c.range) v = r.chance(25) ? -r.uni(0, 1) : r.chance(5) ? -0.0f : maybe(r, r.uni(0, 1));
  put(c.clip + 0x400, maybe(r, r.uni(0.1f, 1.5f)));
  c.comp = r.chance(40), c.ent_resolves = r.chance(30);
  c.pv = ext3(r, unit(r) * r.uni(0, 10));
  c.r_wallrun = r.chance(40), c.r_jump = r.chance(50);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_cornersling_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);
  c.arm_hash = o.fn<MSABI uint32_t (*)(const char*, uint32_t)>(0x307b620)("Arm_Angle", 0xedb88320u);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x29e1050, (const void*)&s_input_find},  {0x29df9b0, (const void*)&s_analog},
      {0x1056720, (const void*)&s_pressed},     {0x28a8970, (const void*)&s_entity},
      {0x34d2ea0, (const void*)&s_from_entity}, {0x3535ac0, (const void*)&s_to_entity},
      {0x34d2d20, (const void*)&s_resolve_ref}, {0x1056b90, (const void*)&s_consume},
      {0x34d2e50, (const void*)&s_resolve},     {0x119f190, (const void*)&s_wall_attach},
      {0x28cebc0, (const void*)&s_set_float},   {0x28c7080, (const void*)&s_anim_req},
      {0x28ce590, (const void*)&s_rate},        {0x119e1c0, (const void*)&s_flags_set},
      {0x119e210, (const void*)&s_flags_clear}, {0x28d2480, (const void*)&s_handle_get},
      {0x28b6720, (const void*)&s_registry},    {0x3257000, (const void*)&s_range},
      {0x28ccad0, (const void*)&s_root},        {0x29ba760, (const void*)&s_actor_pos},
      {0x107e070, (const void*)&s_trav},        {0x10ece70, (const void*)&s_cam_corner},
      {0x29ba730, (const void*)&s_actor_id},    {0x2a3eea0, (const void*)&s_sound},
      {0x28cc750, (const void*)&s_layer},       {0x107dd00, (const void*)&s_swingcfg},
      {0xaac7a0, (const void*)&s_line_start},   {0xab5290, (const void*)&s_line_target},
      {0xab25e0, (const void*)&s_line_release}, {0x28c8f30, (const void*)&s_facing},
      {0x35145b0, (const void*)&s_move},        {0x3674a80, (const void*)&s_base_exit},
      {0x119e140, (const void*)&s_detach},      {0x3673d20, (const void*)&s_tip},
      {0x3673e50, (const void*)&s_near_end},    {0x119f3f0, (const void*)&s_proc_of},
      {0x107dd60, (const void*)&s_config},      {0xf2fcf0, (const void*)&s_gravity},
      {0x29bd860, (const void*)&s_comp_860},    {0x29bea20, (const void*)&s_comp_a20},
      {0x35357e0, (const void*)&s_plat_resolve}, {0x119fac0, (const void*)&s_request_jump},
      {0x119f330, (const void*)&s_base_local_exit}, {0x3673d70, (const void*)&s_tis},
      {0x28cc700, (const void*)&s_phase},       {0x105fce0, (const void*)&s_hint},
      {0x29ba130, (const void*)&s_unschedule},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  const Mat4 ident = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  // The identity 0x14a019980 is filled at game start.
  std::memcpy(&o.exe.ref<float>(0xa019980), &ident, sizeof ident);
  const uint32_t req_type = 0x51a6c0de, jump_type = 0x5a17e0a3;
  o.exe.ref<uint32_t>(0xb24c0bc) = req_type;
  o.exe.ref<uint32_t>(0xb245f0c) = jump_type;

  c.tm_vt[0x5c8 / 8] = (const void*)&s_wallrun;
  put_ptr(c.tm, c.tm_vt);
  put_ptr(c.tm + 0x48, c.tm48);
  put_ptr(c.tm + 0x50, c.tm50);
  put_ptr(c.tm + 0x60, c.buttons);
  put_ptr(c.tm + 0x658, c.tm658);
  put_ptr(c.tm658 + 0x100, c.tm100);
  c.tm50_vt[0x50 / 8] = (const void*)&s_request;
  put_ptr(c.tm50, c.tm50_vt);
  c.a8_vt[0x50 / 8] = (const void*)&s_a8_enter;
  c.a8_vt[0x58 / 8] = (const void*)&s_a8_exit;
  put_ptr(c.a8, c.a8_vt);
  c.mover_vt[0x80 / 8] = (const void*)&s_mover_vel;
  put_ptr(c.mover, c.mover_vt);
  put_ptr(c.cache + 0xf8, c.mover);
  c.comp_vt[0x78 / 8] = (const void*)&s_plat_vel;
  put_ptr(c.comp_obj, c.comp_vt);
  put(c.comp_obj + 0x400, kPlatH);

  auto o_ctor = o.fn<MSABI void* (*)(void*)>(0x1341f30);
  auto o_trans = o.fn<MSABI bool (*)(void*, const Vec3*, const Vec3*, const Vec3*, bool)>(0x1128820);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x1341a70);
  auto o_setup = o.fn<MSABI void (*)(void*)>(0x1342010);
  auto o_exit = o.fn<MSABI void (*)(void*)>(0x1341db0);
  auto o_arm = o.fn<MSABI void (*)(void*, bool)>(0x1342ea0);
  auto o_motion = o.fn<MSABI void (*)(void* const*, int, float)>(0x1341e40);
  auto o_frames = o.fn<MSABI void (*)(void* const*, int, float)>(0x1341eb0);
  auto o_done = o.fn<MSABI bool (*)(void*)>(0x13423a0);
  auto o_up = o.fn<MSABI bool (*)(void*)>(0x1341f90);
  auto o_lenter = o.fn<MSABI void (*)(void*, const void*)>(0x13431b0);
  auto o_ct = o.fn<MSABI bool (*)(void*)>(0x1343370);
  auto o_lexit = o.fn<MSABI void (*)(void*)>(0x1343610);
  auto o_camera = o.fn<MSABI void (*)(void* const*, int, float)>(0x13436e0);

  TPort tport;
  Port port;
  LPort lport;
  int n_req = 0, n_bend = 0, n_line = 0, n_rel = 0, n_wr = 0, n_jump = 0, n_carry = 0, n_hint = 0, n_small = 0;
  auto has_call = [](Call kc) {
    for (size_t j = 0; j + 4 <= c.log[1].size(); j += 1)
      if (get<uint32_t>(&c.log[1][j]) == kc) return true;
    return false;
  };
  auto random_data = [&](WallRunCornerSlingData& q) {
    for (auto& b : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) b = uint8_t(r.next());
    q.wall_ref = r.chance(80) ? c.wall_ref : r.next();
    q.vel_dir = ext3(r, unit(r));
    q.dir = ext3(r, unit(r));
    q.sling = sling_of(r);
    if (r.chance(80)) c.wall_h = resolve_of(q.wall_ref);
  };

  for (int i = 0; i < n; ++i) {
    g_storm = r.chance(10);
    random_wall(r);
    alignas(16) WallRunCornerSling p;
    random_proc(r, p);
    random_engine(r, p);

    // The request ctor; the base's +0x1d..+0x20, +0x23 stay as they were.
    {
      alignas(8) uint8_t a[0x50];
      for (auto& b : a) b = uint8_t(r.next());
      o_ctor(a);
      const WallRunCornerSlingData b = NewCornerSlingData(req_type);
      const auto* bb = reinterpret_cast<const uint8_t*>(&b);
      static const std::pair<int, int> kWritten[] = {{0, 0x1d}, {0x21, 0x23}, {0x24, 0x50}};
      for (const auto [from, to] : kWritten)
        k.eq_bytes(std::span(bb + from, to - from), std::span(a + from, to - from), "0x1341f30 request", i);
    }

    // TransitionWallRunCornerSling: the stick near the -0.6 gate, dir near the 0.2 gate against vel_dir.
    {
      uint32_t f7c0 = uint32_t(r.next());
      if (r.chance(85)) f7c0 &= ~(1u << 25);
      put(c.tm + 0x7c0, f7c0);
      Vec3 vel_dir = ext3(r, unit(r));
      Vec3 dir = ext3(r, unit(r));
      if (r.chance(30)) dir = ext3(r, Norm(vel_dir * 0.2f + unit(r) * r.uni(0, 1)));
      if (r.chance(5)) {
        // dir . vel_dir on the 0.2 gate exactly.
        vel_dir = {1.0f, 0.0f, 0.0f};
        dir = {r.chance(50) ? 0.2f : std::nextafter(0.2f, r.chance(50) ? 1.0f : 0.0f), r.uni(-1, 1), r.uni(-1, 1)};
      }
      const Vec3 w3bc = sling_of(r);
      Vec3 stick = ext3(r, unit(r) * r.uni(0, 1));
      if (r.chance(10)) stick = dir * -0.6f;
      put(c.tm + 0x760, stick);
      const bool force = r.chance(20);
      put_ptr(c.tm48 + 0x50, r.chance(90) ? c.input : nullptr);
      c.has_entry = r.chance(80);
      c.r_analog = r.chance(20), c.r_pressed = r.chance(30), c.r_request = r.chance(80);
      c.tm50[0xe38] = uint8_t(r.chance(50) ? 0 : r.next() | 1);
      put(c.tm100 + 0x88, r.chance(80) ? c.wall_h : c.wall_h ^ 0x10u);
      clear_logs();
      const bool ra = o_trans(c.tm, &vel_dir, &dir, &w3bc, force);
      const bool rb = TransitionCornerSling(vel_dir, dir, w3bc, force, req_type, tport);
      k.eq_u32(rb, ra, "0x1128820 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1128820 calls", i);
      n_req += has_call(kRequest);
      const sf dot = (sf(dir.y) * vel_dir.y + sf(vel_dir.x) * dir.x) + sf(vel_dir.z) * dir.z;
      n_bend += has_call(kRequest) && dot > sf(0.2f);
    }

    // 0x1341a70 on a request from random bytes.
    {
      alignas(8) WallRunCornerSlingData q;
      random_data(q);
      alignas(16) WallRunCornerSling a = p, b = p;
      clear_logs();
      c.proc_self = &a;
      o_enter(&a, &q);
      c.proc_self = &b;
      CornerSlingOnEnter(b, q, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1341a70 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1341a70 calls", i);
      if (r.chance(50)) p = a;
    }

    // 0x1342010 alone, on the random processor.
    {
      alignas(16) WallRunCornerSling a = p, b = p;
      clear_logs();
      c.proc_self = &a;
      o_setup(&a);
      c.proc_self = &b;
      CornerSlingSetup(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1342010 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1342010 calls", i);
    }

    // 0x1342ea0 alone, the graph sometimes missing.
    {
      alignas(16) WallRunCornerSling a = p, b = p;
      const bool release = r.chance(10);
      c.has_graph = r.chance(90);
      c.has_cache80 = r.chance(90);
      put_ptr(c.cache + 0x50, c.has_graph ? c.graph : nullptr);
      put_ptr(c.cache + 0x80, c.has_cache80 ? c.cache80 : nullptr);
      clear_logs();
      c.proc_self = &a;
      o_arm(&a, release);
      c.proc_self = &b;
      CornerSlingArm(b, release, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1342ea0 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1342ea0 calls", i);
      n_line += has_call(kLineTarget);
      n_rel += has_call(kLineRelease);
      c.has_graph = true;
      put_ptr(c.cache + 0x50, c.graph);
    }

    // The motion and frame batches over three copies with their own flags, one processor per call.
    for (const bool motion : {true, false}) {
      alignas(16) WallRunCornerSling a[3], b[3];
      void* ap[3] = {};
      const float dt = r.chance(5) ? nan(r) : r.uni(0, 0.05f);
      for (int j = 0; j < 3; ++j) {
        a[j] = p;
        if (j) a[j].batch_flags = r.chance(70) ? 1 : kFlags[r.next() % 6];
        b[j] = a[j];
        ap[j] = &a[j];
      }
      clear_logs();
      for (int j = 0; j < 3; ++j) {
        c.proc_self = &a[j];
        (motion ? o_motion : o_frames)(&ap[j], 1, dt);
        c.proc_self = &b[j];
        if (motion) CornerSlingUpdate(b[j], port);
        else CornerSlingRefresh(b[j], port);
      }
      for (int j = 0; j < 3; ++j)
        k.eq_bytes(bytes(b[j]), bytes(a[j]), motion ? "0x1341e40 processor" : "0x1341eb0 processor", i);
      k.eq_bytes(c.log[0], c.log[1], motion ? "0x1341e40 calls" : "0x1341eb0 calls", i);
      const sf ss = (sf(p.sling.x) * p.sling.x + sf(p.sling.y) * p.sling.y) + sf(p.sling.z) * p.sling.z;
      n_small += motion && ss < sf(FloatFromBits(0x26901d7d));
      p = a[0];
    }
    put_ptr(c.cache + 0x80, c.cache80);
    c.has_cache80 = true;

    // The end tests.
    {
      c.proc_self = &p;
      clear_logs();
      const bool da = o_done(&p), db = CornerSlingClipDone(port);
      k.eq_u32(db, da, "0x13423a0 result", i);
      const bool ua = o_up(&p), ub = CornerSlingTimeUp(p, port);
      k.eq_u32(ub, ua, "0x1341f90 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x13423a0 / 0x1341f90 calls", i);
    }

    // The driver: OnEnter, CheckTransitions, the camera batch, OnExit.
    {
      alignas(16) WallRunCornerSlingLocal d;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof d]>(d)) b = uint8_t(r.next());
      d.actor = uint64_t(c.actor);
      d.tm = uint64_t(c.tm);
      d.cache = uint64_t(c.cache);
      d.batch_flags = r.chance(80) ? 1 : kFlags[r.next() % 6];
      alignas(8) WallRunCornerSlingData q;
      random_data(q);
      alignas(16) WallRunCornerSlingLocal a = d, b = d;
      c.camera[0xe64] = c.cam_e64 = uint8_t(r.next());
      clear_logs();
      c.drv_self = &a;
      o_lenter(&a, &q);
      c.drv_self = &b;
      CornerSlingLocalOnEnter(b, q, lport);
      k.eq_bytes(bytes(b), bytes(a), "0x13431b0 driver", i);
      k.eq_u32(c.cam_e64, c.camera[0xe64], "0x13431b0 camera +0xe64", i);
      k.eq_bytes(c.log[0], c.log[1], "0x13431b0 calls", i);
      d = a;
      if (r.chance(10)) d.sling = r.chance(50) ? Vec3{0, d.sling.y, 0} : ext3(r, d.sling);
      if (r.chance(10)) d.speed = maybe(r, r.uni(0, 40));

      c.proc = &p;
      c.proc_self = &p;
      c.drv_self = &d;
      clear_logs();
      const bool ra = o_ct(&d);
      const bool rb = CornerSlingCheckTransitions(d, p, jump_type, port, lport);
      k.eq_u32(rb, ra, "0x1343370 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1343370 calls", i);
      n_wr += has_call(kWallRun) && c.r_wallrun;
      n_jump += has_call(kJump);
      n_carry += has_call(kPlatVel);

      a = d, b = d;
      void* dp[1] = {&a};
      clear_logs();
      c.drv_self = &a;
      o_camera(dp, 1, 0.0f);
      c.drv_self = &b;
      CornerSlingCamera(b, lport);
      k.eq_bytes(bytes(b), bytes(a), "0x13436e0 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x13436e0 calls", i);
      n_hint += has_call(kHint);

      a = d, b = d;
      c.has_camera = r.chance(80);
      put_ptr(c.cache + 0x108, c.has_camera ? c.camera : nullptr);
      c.camera[0xe64] = c.cam_e64 = uint8_t(r.next());
      clear_logs();
      c.drv_self = &a;
      o_lexit(&a);
      c.drv_self = &b;
      CornerSlingLocalOnExit(lport);
      k.eq_bytes(bytes(b), bytes(a), "0x1343610 driver", i);
      k.eq_u32(c.cam_e64, c.camera[0xe64], "0x1343610 camera +0xe64", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1343610 calls", i);
      put_ptr(c.cache + 0x108, c.camera);
      c.has_camera = true;
    }

    // 0x1341db0, the graph and the a8 object sometimes missing.
    {
      c.has_graph = r.chance(90);
      c.has_a8 = r.chance(80);
      put_ptr(c.cache + 0x50, c.has_graph ? c.graph : nullptr);
      put_ptr(c.cache + 0xa8, c.has_a8 ? c.a8 : nullptr);
      alignas(16) WallRunCornerSling a = p, b = p;
      clear_logs();
      c.proc_self = &a;
      o_exit(&a);
      c.proc_self = &b;
      CornerSlingOnExit(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1341db0 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1341db0 calls", i);
    }
  }
  std::fprintf(stderr,
               "%d cases: %d requests (%d with dir bent off vel_dir), %d web lines, %d line releases, %d short sling "
               "motions, %d wall runs, %d jumps (%d platform carries), %d camera hints\n",
               n, n_req, n_bend, n_line, n_rel, n_small, n_wr, n_jump, n_carry, n_hint);
  return k.report();
}
