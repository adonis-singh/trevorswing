// Oracle test of HeroStateWallRunAnimEntry and its driver (port/wallrun/animentry.cpp): the original functions from
// Spider-Man2.exe with their engine calls patched to stubs, and the port, on random states. Compares the whole
// processor (0x1e0 bytes) and driver (0x230), the request, the results, the camera manager bytes and the call logs.
//   0x140ee00 request ctor (0x1413b30, TransitionData_InitBase real)
//   0x140e870 processor OnEnter (base 0x1413870, State::OnEnter, vf20 0x140eac0 with 0x1413920, RotateVector
//     real; 0x34d2e50, 0x28a8970, 0x119f190, 0x119e1c0, 0xf331d0, AnimGraph_Request stubbed)
//   0x14138d0 processor OnExit ([cache+0xa8] vf+0x58, 0x119e140, 0x119e210 stubbed)
//   batch 1 0x140ed20 with the motion 0x140f110 (0x28cc330, 0x3256ed0, 0x28cc750, 0x1414080, Handle_Get,
//     EntityRegistry_Lookup, 0x28cbd60, HeroState_Move stubbed), batch 2 0x140ed90 (vf20)
//   driver 0x140f740 OnEnter (base 0x1414180, 0x3678b70, vf20 0x1414470, vf19 0x140fb20 with 0x14142d0, 0x14155f0
//     real; input, stick, ability lock, 0xf55f30, 0xf1ec40, camera vf+0x120, 0x1414020, the HeroMoverManager feet
//     calls, 0x29b9ef0 stubbed)
//   0x140f960 CheckTransitions (0x140f0e0, 0x14155c0, vf22 0x1414610 and its ctors real; the component lookups,
//     State_TimeInPhase, 0x1136cb0, the request calls and tm +0xb0 stubbed)
//   0x140fad0 driver OnExit (base 0x1414280 and 0x14156a0 real; 0x119f330, the ability unlock, 0xf20c50 and the
//     manager's vf+0x70 stubbed)
//   0x1410100 event (0x28cc330, 0x28cc750, 0x1414080, 0x1061090 stubbed)
//   driver batch 1 0x140fd90, batch 2 0x1410030 (vf19)
// Needs the game files. Usage: wallrun_animentry_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>

#include "msm2/wallrun_animentry.h"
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
Quat quat(Rng& r) {
  const Vec3 a = unit(r);
  const float h = r.uni(-1.5f, 1.5f), s = std::sin(h);
  Quat q{a.x * s, a.y * s, a.z * s, std::cos(h)};
  if (r.chance(3)) q.w = ext(r);
  return q;
}
// A root step: sometimes purely vertical or horizontal, or below the 0.001 limits.
Vec3 root_t(Rng& r) {
  Vec3 t = ext3(r, {r.uni(-1, 1), r.uni(-0.5f, 2), r.uni(-1, 1)});
  if (r.chance(8)) t.x = t.z = 0.0f;
  if (r.chance(8)) t.y = 0.0f;
  if (r.chance(5)) t.x = r.uni(-7e-4f, 7e-4f), t.z = r.uni(-7e-4f, 7e-4f);
  if (r.chance(5)) {
    const float e = r.chance(50) ? 0.001f : -0.001f;
    if (r.chance(50)) t.x = e, t.z = 0.0f;
    else t.x = 0.0f, t.z = e;
  }
  if (r.chance(5))
    t.y = r.chance(30)   ? r.uni(-1e-3f, 1e-3f)
          : r.chance(50) ? (r.chance(50) ? 0.001f : -0.001f)
                         : std::nextafter(0.001f, r.chance(50) ? 0.0f : 1.0f);
  return t;
}
const Mat4 kIdent = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

enum Call : uint32_t {
  kResolve, kEntity, kAttach, kFlagsSet, kFlagsClear, kDetach, kA8, kWallInfo, kAnimReq, kAnimLen, kAnimTime,
  kActorEvent, kReach, kRoot, kMove, kTis, kStick, kLock, kUnlock, kProbeSet, kC2d8Enter, kC2d8Exit, kBaseExit,
  kCamPt, kClear, kFeetA, kFeetB, kFeetC, kEvents, kMgrExit, kCamMove, kComp, kTip, kF7d4, kFall, kRequest
};

struct Ctx {
  std::vector<uint8_t> log[2];
  const uint8_t* base = nullptr;
  const void* self = nullptr;
  alignas(16) uint8_t cache[0x300] = {}, actor[0x90] = {}, actor_x[0x80] = {}, graph[0x560] = {},
                      clip[0x410] = {}, tm[0xb20] = {}, mgr[0x10] = {}, campt[0x40] = {}, a8[0x10] = {},
                      went[0x90] = {}, ability[0x10] = {}, a0[0x60] = {}, input[0x10] = {}, entry[0x10] = {},
                      c2d8[0x10] = {}, cam[2][0x200] = {};
  alignas(16) float xform[0x20] = {};
  alignas(16) WallRunProbe probe{};
  alignas(16) WallRunAnimEntry proc{};
  const void* tm_vt[0x20] = {};
  const void* cam_vt[0x30] = {};
  const void* mgr_vt[0x20] = {};
  const void* a8_vt[0x20] = {};
  const void* ability_vt[0x20] = {};
  uint32_t wall_h = 0;
  bool has_wall_ent = false, has_actor_m = false, has_a8 = false, has_mgr = false, has_cam = true;
  bool has_input = false, has_entry = false, held = false, has_probe = false, has_2d8 = false, has_ability = false;
  bool r_req = false, r_fall = false;
  launch::RootDelta root[2] = {};
  int n_root = 0;
  Vec3 stick{}, campt_v{};
  float tis = 0, stick_mag = 0, clear = 0, reach = 0, anim_len = 0, anim_t = 0, ev[2] = {}, tip = 0, f7d4 = 0;
  uint64_t next = 0;
  struct {
    Vec3 point, normal, vel;
    uint32_t handle;
  } pend{};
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
  c.n_root = 0;
}
uint32_t resolve_of(uint64_t ref) { return uint32_t(ref ^ (ref >> 29)) | 1; }
float event_of(uint32_t hash) { return c.ev[hash == 0xafea2ddeu]; }
const Mat4* actor_m() { return c.has_actor_m ? reinterpret_cast<const Mat4*>(c.actor_x) : nullptr; }

void log_request(int who, const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& vel, float speed,
                 float min_speed, uint32_t anim, float f1f8, float timer, const uint8_t* b6x) {
  call(who, kRequest), val(who, point), val(who, normal), val(who, handle), val(who, vel), val(who, speed);
  val(who, min_speed), val(who, anim), val(who, f1f8), val(who, timer);
  put_bytes(who, b6x, 0x9);
}

// The calls the processor and the driver share.
template <class B>
struct Common : B {
  uint32_t ResolveHandle(uint64_t ref) override {
    call(0, kResolve), val(0, ref);
    return resolve_of(ref);
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* s) override {
    call(0, kEntity), val(0, handle);
    if (handle != c.wall_h || !c.has_wall_ent) return false;
    const uint8_t* x = get<const uint8_t*>(c.went);
    if (!x) return false;
    std::memcpy(m, x, sizeof *m);
    std::memcpy(s, x + 0x70, sizeof *s);
    return true;
  }
  float AnimLength() override {
    call(0, kAnimLen);
    return c.anim_len;
  }
  float AnimTime() override {
    call(0, kAnimTime);
    return c.anim_t;
  }
  float ActorEvent(uint32_t hash) override {
    call(0, kActorEvent), val(0, hash);
    return event_of(hash);
  }
  float HandReach() override {
    call(0, kReach);
    return c.reach;
  }
  const Mat4* ActorMatrix() override { return actor_m(); }
};

struct ProcPort final : Common<WallRunAnimEntryCalls> {
  void MoverWallAttach(uint32_t handle) override { call(0, kAttach), val(0, handle); }
  void MoverFlagsSet() override { call(0, kFlagsSet); }
  void ExitA8() override {
    if (c.has_a8) call(0, kA8), val(0, 4u);
  }
  void MoverWallDetach() override { call(0, kDetach), val(0, uint8_t(1)); }
  void MoverFlagsClear() override { call(0, kFlagsClear); }
  float ActorScaleZ() override { return get<float>(c.actor_x + 0x78); }
  void WallInfo(const Vec3& normal, const Vec3& dir) override { call(0, kWallInfo), val(0, normal), val(0, dir); }
  void AnimRequest(uint32_t anim) override {
    call(0, kAnimReq), val(0, anim), val(0, 0u), val(0, -1.0f), val(0, uint64_t(0));
  }
  launch::RootDelta FrameRoot() override {
    launch::RootDelta d;
    std::memcpy(&d.q, c.graph + 0x53c, sizeof d.q);
    std::memcpy(&d.t, c.graph + 0x54c, sizeof d.t);
    return d;
  }
  void PlayingClip(float* length, float* phase) override {
    *length = get<float>(c.clip + 0x400);
    *phase = get<float>(c.clip + 0x3f0);
  }
  launch::RootDelta Root(float t0, float t1) override {
    call(0, kRoot), val(0, t0), val(0, t1);
    return c.root[c.n_root++ % 2];
  }
  void Move(const Vec3& disp, const Vec3& facing) override {
    call(0, kMove), val(0, disp), val(0, facing), val(0, 0u);
  }
};

struct Port final : Common<WallRunAnimEntryLocalCalls> {
  bool RequestWallRun(const WallRunReentry& q) override {
    const uint8_t b[9] = {q.anim_start, q.anim_keep_clip, q.f6a, 0, q.f6c, 0, q.f2f2, q.flatten, 0};
    log_request(0, q.point, q.normal, q.handle, q.vel_dir, q.speed, q.min_speed, q.anim_override, 1e30f, q.timer238,
                b);
    return c.r_req;
  }
  float TimeInState() override {
    call(0, kTis);
    return c.tis;
  }
  bool CacheActionHeld(uint32_t hash) override {
    need(hash == 0x74465ea1);
    return c.has_input && c.has_entry && c.held;
  }
  Vec3 StickWorld(float* mag, float* angle) override {
    call(0, kStick), val(0, *mag), val(0, uint8_t(angle != nullptr));
    *mag = c.stick_mag;
    return c.stick;
  }
  void AbilityLock() override { call(0, kLock), val(0, 1u), val(0, 3u), val(0, 0.0f); }
  void CameraEnterFlags() override {
    c.cam[0][0xd0] |= 0x80;
    const uint32_t one = 1, two = 2;
    std::memcpy(c.cam[0] + 0x80, &one, 4);
    std::memcpy(c.cam[0] + 0x84, &two, 4);
  }
  void ProbeSetWall(const Vec3& point, const Vec3& normal, const Vec3& disp) override {
    if (c.has_probe) call(0, kProbeSet), val(0, point), val(0, normal), val(0, disp), val(0, uint8_t(0));
  }
  void Cache2d8Enter() override {
    if (c.has_2d8) call(0, kC2d8Enter);
  }
  void BaseExit() override { call(0, kBaseExit), val(0, c.next); }
  void AbilityUnlock() override {
    if (c.has_ability) call(0, kUnlock), val(0, 1u), val(0, 3u);
  }
  void Cache2d8Exit() override {
    if (c.has_2d8) call(0, kC2d8Exit);
  }
  Vec3 CameraPoint() override {
    call(0, kCamPt);
    return c.campt_v;
  }
  void CameraBack(const Vec3& back) override {
    const uint16_t z = 0;
    std::memcpy(c.cam[0] + 0x13c, &back, 12);
    std::memcpy(c.cam[0] + 0x148, &z, 2);
  }
  float Clearance() override {
    call(0, kClear);
    return c.clear;
  }
  void Feet(const Vec3& v) override {
    call(0, kFeetA), val(0, v), val(0, uint8_t(1)), val(0, 0.0f), val(0, uint8_t(1)), val(0, uint8_t(0));
    call(0, kFeetB), val(0, v), val(0, uint8_t(1)), val(0, 0.0f), val(0, uint8_t(1));
    call(0, kFeetC), val(0, v), val(0, uint8_t(1)), val(0, 0.0f), val(0, uint8_t(1));
  }
  void RegisterEvent() override {
    call(0, kEvents), val(0, uint64_t(0x14100f0)), val(0, get<uint64_t>(c.base + 0xba5b4d0)), val(0, 0x10101u);
  }
  void CameraHintClear() override {
    if (c.has_cam) std::memset(c.cam[0] + 0x13c, 0, 12);
  }
  void ManagerExit(float t) override {
    if (c.has_mgr) call(0, kMgrExit), val(0, t);
  }
  void CameraMove(const Vec3& target) override { call(0, kCamMove), val(0, target); }
  const WallRunAnimEntry& Remote() override {
    call(0, kComp);
    return c.proc;
  }
  float RemoteTimeInPhase() override {
    call(0, kTip);
    return c.tip;
  }
  float TmF7d4() override {
    call(0, kF7d4);
    return c.f7d4;
  }
  bool Fall() override {
    call(0, kFall), val(0, Vec3{0, 0, 0}), val(0, uint8_t(1)), val(0, 0u);
    return c.r_fall;
  }
};

// Originals' stubs.
MSABI uint32_t* s_resolve(const uint64_t* ref, uint32_t* out) {
  call(1, kResolve), val(1, *ref);
  *out = resolve_of(*ref);
  return out;
}
MSABI void* s_entity(const uint32_t* h) {
  call(1, kEntity), val(1, *h);
  return *h == c.wall_h && c.has_wall_ent ? c.went : nullptr;
}
MSABI uint32_t* s_wall_attach(const void* self, uint32_t* out, uint32_t handle) {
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
MSABI void s_a8(const void* o, uint32_t v) {
  need(o == c.a8);
  call(1, kA8), val(1, v);
}
MSABI void s_wall_info(const void* actor, const Vec3* n, const Vec3* v, const void* z) {
  need(actor == c.actor && z == nullptr);
  call(1, kWallInfo), val(1, *n), val(1, *v);
}
MSABI void s_anim_req(const void* g, void*, uint32_t anim, uint32_t z, float f, uint64_t z2) {
  need(g == c.graph);
  call(1, kAnimReq), val(1, anim), val(1, z), val(1, f), val(1, z2);
}
MSABI float s_anim_len(const void* g, uint32_t z) {
  need(g == c.graph && z == 0);
  call(1, kAnimLen);
  return c.anim_len;
}
MSABI float s_anim_time(const void* g, uint32_t z) {
  need(g == c.graph && z == 0);
  call(1, kAnimTime);
  return c.anim_t;
}
MSABI float s_actor_event(const void* actor, uint32_t hash, uint32_t z) {
  need(actor == c.actor && z == 0);
  call(1, kActorEvent), val(1, hash);
  return event_of(hash);
}
MSABI float s_reach(const void* cache) {
  need(cache == c.cache);
  call(1, kReach);
  return c.reach;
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
MSABI uint8_t* s_root(const void* g, uint8_t* out, float t0, float t1) {
  need(g == c.graph);
  call(1, kRoot), val(1, t0), val(1, t1);
  std::memcpy(out + 4, &c.root[c.n_root++ % 2], sizeof(launch::RootDelta));
  return out;
}
MSABI void s_move(const void* self, const Vec3* disp, const Vec3* facing, uint32_t z) {
  need(self == c.self);
  call(1, kMove), val(1, *disp), val(1, *facing), val(1, z);
}
MSABI float s_tis(const void* self) {
  need(self == c.self);
  call(1, kTis);
  return c.tis;
}
MSABI void* s_input_entry(void* obj, const uint8_t* key) {
  need(obj == c.input && get<uint32_t>(key + 0x14) == 0x74465ea1);
  return c.has_entry ? c.entry : nullptr;
}
MSABI bool s_analog_above(void* obj, void* entry, int z) {
  need(obj == c.input && entry == c.entry && z == 0);
  return c.held;
}
MSABI Vec3* s_stick(Vec3* out, void*, float* mag, float* angle) {
  call(1, kStick), val(1, *mag), val(1, uint8_t(angle != nullptr));
  *mag = c.stick_mag;
  *out = c.stick;
  return out;
}
MSABI void s_lock(void* o, uint32_t a, uint32_t b, float f) {
  need(o == c.ability);
  call(1, kLock), val(1, a), val(1, b), val(1, f);
}
MSABI void s_unlock(void* o, uint32_t a, uint32_t b) {
  need(o == c.ability);
  call(1, kUnlock), val(1, a), val(1, b);
}
MSABI void s_probe_set(void* W, const Vec3* p, const Vec3* n, const Vec3* d, uint8_t z) {
  need(W == &c.probe);
  call(1, kProbeSet), val(1, *p), val(1, *n), val(1, *d), val(1, z);
}
MSABI void s_2d8_enter(void* p) {
  need(p == c.c2d8);
  call(1, kC2d8Enter);
}
MSABI void s_2d8_exit(void* p) {
  need(p == c.c2d8);
  call(1, kC2d8Exit);
}
MSABI void s_base_exit(const void* self, uint64_t next) {
  need(self == c.self);
  call(1, kBaseExit), val(1, next);
}
MSABI const uint8_t* s_cam_pt(const uint8_t* cam) {
  need(cam == c.cam[1]);
  call(1, kCamPt);
  std::memcpy(c.campt + 0x30, &c.campt_v, 12);
  return c.campt;
}
MSABI float s_clear(const void* cache) {
  need(cache == c.cache);
  call(1, kClear);
  return c.clear;
}
MSABI void s_feet_a(const void* m, const Vec3* v, uint8_t a, float f, uint8_t b, uint8_t d) {
  need(m == c.mgr);
  call(1, kFeetA), val(1, *v), val(1, a), val(1, f), val(1, b), val(1, d);
}
MSABI void s_feet_b(const void* m, const Vec3* v, uint8_t a, float f, uint8_t b) {
  need(m == c.mgr);
  call(1, kFeetB), val(1, *v), val(1, a), val(1, f), val(1, b);
}
MSABI void s_feet_c(const void* m, const Vec3* v, uint8_t a, float f, uint8_t b) {
  need(m == c.mgr);
  call(1, kFeetC), val(1, *v), val(1, a), val(1, f), val(1, b);
}
MSABI void s_events(const void* self, const uint8_t* desc) {
  need(self == c.self);
  call(1, kEvents), val(1, get<uint64_t>(desc) - uint64_t(c.base)), val(1, get<uint64_t>(desc + 0x18));
  val(1, get<uint32_t>(desc + 0x28));
}
MSABI void s_mgr_exit(const void* m, float t) {
  need(m == c.mgr);
  call(1, kMgrExit), val(1, t);
}
MSABI void s_cam_move(const void* cam, uint32_t z, const Vec3* target, uint64_t z2) {
  need(cam == c.cam[1] && z == 0 && z2 == 0);
  call(1, kCamMove), val(1, *target);
}
const uint8_t* comp_at(const uint8_t* a) { return a + (get<uint16_t>(a + 0x88) ? 0x80 : 0x58); }
MSABI const void* s_comp(const uint8_t* at, const uint8_t* cls) {
  need(at == comp_at(c.actor) && cls == c.base + 0xb25d0a0);
  call(1, kComp);
  return &c.proc;
}
MSABI float s_tip(const void* p, uint32_t z) {
  need(p == &c.proc && z == 0);
  call(1, kTip);
  return c.tip;
}
MSABI float s_f7d4(const void* tm) {
  need(tm == c.tm);
  call(1, kF7d4);
  return c.f7d4;
}
MSABI bool s_fall(const void* tm, const Vec3* v, uint8_t a, uint32_t b) {
  need(tm == c.tm);
  call(1, kFall), val(1, *v), val(1, a), val(1, b);
  return c.r_fall;
}
MSABI void* s_setpn(void* q, const Vec3* p, const Vec3* n, uint32_t h) {
  c.pend.point = *p, c.pend.normal = *n, c.pend.handle = h;
  return q;
}
MSABI void s_setvel(void*, const Vec3* v) { c.pend.vel = *v; }
MSABI bool s_request(const void* self, const uint8_t* cls, const uint8_t* q) {
  need(self == c.self && cls == c.base + 0xb25edc0);
  log_request(1, c.pend.point, c.pend.normal, c.pend.handle, c.pend.vel, get<float>(q + 0x54), get<float>(q + 0x58),
              get<uint32_t>(q + 0x5c), get<float>(q + 0x60), get<float>(q + 0x64), q + 0x68);
  return c.r_req;
}

// Actor, wall entity, the engine objects of the base OnEnter / OnExit.
void random_world(Rng& r) {
  c.has_actor_m = r.chance(90);
  const Mat4 am = rot(r);
  for (auto& b : c.actor_x) b = uint8_t(r.next());
  std::memcpy(c.actor_x, &am, sizeof am);
  const float sz = r.chance(10) ? (r.chance(50) ? 0.0f : -r.uni(0, 2)) : r.chance(5) ? ext(r) : r.uni(0.5f, 2);
  std::memcpy(c.actor_x + 0x78, &sz, 4);
  put_ptr(c.actor, c.has_actor_m ? c.actor_x : nullptr);
  const uint16_t sel = r.chance(50) ? 0 : uint16_t(r.next());
  std::memcpy(c.actor + 0x88, &sel, 2);

  c.wall_h = uint32_t(r.next()) | 1;
  c.has_wall_ent = r.chance(85);
  const Mat4 wm = rot(r);
  std::memcpy(c.xform, &wm, sizeof wm);
  for (int j = 0; j < 3; ++j) c.xform[0x1c + j] = r.chance(5) ? ext(r) : r.uni(0.2f, 3.0f);
  put_ptr(c.went, r.chance(92) ? c.xform : nullptr);

  c.has_input = r.chance(90), c.has_entry = r.chance(90), c.held = r.chance(50);
  put_ptr(c.a0 + 0x50, c.has_input ? c.input : nullptr);
  c.tis = r.uni(0, 1);
  c.stick = ext3(r, unit(r));
  c.stick_mag = maybe(r, r.uni(0, 1));
  c.has_probe = r.chance(80), c.has_2d8 = r.chance(60), c.has_ability = true;
  put_ptr(c.cache + 0x290, c.has_probe ? &c.probe : nullptr);
  put_ptr(c.cache + 0x2d8, c.has_2d8 ? c.c2d8 : nullptr);
  put_ptr(c.cache + 0x60, c.ability);
  for (auto& b : c.cam[1]) b = uint8_t(r.next());
  put_ptr(c.cam[1], c.cam_vt);
  std::memcpy(c.cam[0], c.cam[1], sizeof c.cam[0]);
  c.has_cam = true;
  put_ptr(c.cache + 0x108, c.cam[1]);
  c.has_mgr = true;
  put_ptr(c.cache + 0xf0, c.mgr);
  c.has_a8 = r.chance(80);
  put_ptr(c.cache + 0xa8, c.has_a8 ? c.a8 : nullptr);
  c.campt_v = ext3(r, {r.uni(-50, 50), r.uni(-5, 50), r.uni(-50, 50)});
  c.clear = r.chance(5) ? ext(r) : r.uni(0, 0.5f);
  c.reach = r.chance(5) ? ext(r) : r.uni(0, 0.8f);
  c.next = r.next();
}

// The clip window and the anim graph around it.
void random_clip(Rng& r, float start, float end) {
  c.anim_len = maybe(r, r.uni(0.3f, 1.5f));
  for (auto& e : c.ev) e = r.chance(20) ? -r.uni(0, 1) : maybe(r, r.uni(0, 1.2f));
  switch (r.next() % 5) {
    case 0: c.anim_t = near(r, start); break;
    case 1: c.anim_t = near(r, end); break;
    case 2: c.anim_t = r.chance(30) ? ext(r) : -r.uni(0, 0.1f); break;
    default: c.anim_t = maybe(r, r.uni(std::fmin(start, end), std::fmax(start, end)));
  }
  const float len = r.chance(5) ? 0.0f : maybe(r, r.uni(0.3f, 1.5f));
  const float phase = r.chance(5) ? 0.0f : maybe(r, r.uni(0, 1));
  std::memcpy(c.clip + 0x400, &len, 4);
  std::memcpy(c.clip + 0x3f0, &phase, 4);
  const Quat fq = quat(r);
  const Vec3 ft = root_t(r);
  std::memcpy(c.graph + 0x53c, &fq, sizeof fq);
  std::memcpy(c.graph + 0x54c, &ft, sizeof ft);
  for (auto& d : c.root) d = {quat(r), root_t(r)};
}

static const uint8_t kFlags[] = {0, 1, 2, 3, 0x81, 0xfd};

void random_proc(Rng& r, WallRunAnimEntry& p) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof p]>(p)) b = uint8_t(r.next());
  put_ptr(reinterpret_cast<uint8_t*>(&p), c.base + 0x546b6a0);
  p.actor = uint64_t(c.actor);
  p.cache = uint64_t(c.cache);
  p.time_scale = r.chance(g_storm ? 40 : 5) ? nan(r) : r.chance(50) ? 1.0f : r.uni(0, 2);
  p.batch_flags = r.chance(80) ? 1 : kFlags[r.next() % 6];
  p.wall_handle = r.chance(85) ? c.wall_h : uint32_t(r.next());
  p.to_world = r.chance(15) ? kIdent : rot(r);
  p.to_local = r.chance(80) ? Inverse(p.to_world) : rot(r);
  p.start = r.chance(10) ? 0.0f : maybe(r, r.uni(0, 0.4f));
  p.end = r.chance(5) ? p.start : maybe(r, r.uni(0.2f, 1.2f));
  p.first = r.chance(30) ? 1 : r.chance(80) ? 0 : uint8_t(r.next());
  p.l_point = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
  p.point = ext3(r, {r.uni(-200, 200), r.uni(-20, 100), r.uni(-200, 200)});
  p.l_normal = ext3(r, unit(r));
  p.normal = ext3(r, unit(r));
  p.l_dir = ext3(r, unit(r));
  p.dir = ext3(r, unit(r));
}

void random_driver(Rng& r, WallRunAnimEntryLocal& d) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof d]>(d)) b = uint8_t(r.next());
  put_ptr(reinterpret_cast<uint8_t*>(&d), c.base + 0x546b770);
  d.actor = uint64_t(c.actor);
  d.tm = uint64_t(c.tm);
  d.cache = uint64_t(c.cache);
  d.time_scale = r.chance(50) ? 1.0f : r.uni(0, 2);
  d.batch_flags = r.chance(80) ? 1 : kFlags[r.next() % 6];
  d.wall_handle = r.chance(85) ? c.wall_h : uint32_t(r.next());
  d.to_world = r.chance(15) ? kIdent : rot(r);
  d.to_local = r.chance(80) ? Inverse(d.to_world) : rot(r);
  d.base_stick_mag = maybe(r, r.uni(0, 1));
  d.reenter_handle = uint32_t(r.next());
  d.window_end = r.chance(30) ? 1e30f : r.chance(5) ? ext(r) : r.uni(0, 1.5f);
  d.point = ext3(r, {r.uni(-200, 200), r.uni(-20, 100), r.uni(-200, 200)});
  d.l_point = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
  d.normal = ext3(r, unit(r));
  d.l_normal = ext3(r, unit(r));
  d.cam = ext3(r, {r.uni(-200, 200), r.uni(-20, 100), r.uni(-200, 200)});
  d.l_cam = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
  d.reenter = r.chance(40) ? 0 : r.chance(80) ? 1 : uint8_t(r.next());
}

// The probe the driver's batch 1 and the re-entry read without a null check.
void random_probe(Rng& r) {
  c.has_probe = true;
  put_ptr(c.cache + 0x290, &c.probe);
  WallRunProbe& W = c.probe;
  W.valid = uint8_t(r.chance(70) ? 1 + r.next() % 255 : 0);
  W.wall_handle = uint32_t(r.next());
  W.normal = ext3(r, Norm({r.uni(-1, 1), r.uni(-0.3f, 0.3f), r.uni(-1, 1)}));
  W.point = ext3(r, {r.uni(-200, 200), r.uni(-20, 100), r.uni(-200, 200)});
  W.has_top = uint8_t(r.chance(50) ? 0 : r.next());
  W.top_gap = r.chance(10) ? 2.3f : maybe(r, r.uni(0, 5));
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_animentry_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x34d2e50, (const void*)&s_resolve},     {0x28a8970, (const void*)&s_entity},
      {0x119f190, (const void*)&s_wall_attach}, {0x119e1c0, (const void*)&s_flags_set},
      {0x119e210, (const void*)&s_flags_clear}, {0x119e140, (const void*)&s_detach},
      {0xf331d0, (const void*)&s_wall_info},    {0x28c7080, (const void*)&s_anim_req},
      {0x28cc330, (const void*)&s_anim_len},    {0x28cc750, (const void*)&s_anim_time},
      {0x3256ed0, (const void*)&s_actor_event}, {0x1414080, (const void*)&s_reach},
      {0x28d2480, (const void*)&s_handle_get},  {0x28b6720, (const void*)&s_registry},
      {0x28cbd60, (const void*)&s_root},        {0x119e880, (const void*)&s_move},
      {0x3673d70, (const void*)&s_tis},         {0x29e1050, (const void*)&s_input_entry},
      {0x29df9b0, (const void*)&s_analog_above}, {0x144e060, (const void*)&s_stick},
      {0xf55f30, (const void*)&s_probe_set},    {0xf1ec40, (const void*)&s_2d8_enter},
      {0xf20c50, (const void*)&s_2d8_exit},     {0x119f330, (const void*)&s_base_exit},
      {0x1414020, (const void*)&s_clear},       {0x350d190, (const void*)&s_feet_a},
      {0x350d2f0, (const void*)&s_feet_b},      {0x350d030, (const void*)&s_feet_c},
      {0x29b9ef0, (const void*)&s_events},      {0x1061090, (const void*)&s_cam_move},
      {0x29bd860, (const void*)&s_comp},        {0x29bea20, (const void*)&s_comp},
      {0x3673d20, (const void*)&s_tip},         {0x1136cb0, (const void*)&s_f7d4},
      {0x14140a0, (const void*)&s_setpn},       {0x14206e0, (const void*)&s_setvel},
      {0x119fac0, (const void*)&s_request},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  // The identity 0x14a019980 is filled at game start.
  std::memcpy(&o.exe.ref<float>(0xa019980), &kIdent, sizeof kIdent);
  const uint32_t req_type = 0x5d0a011c;
  o.exe.ref<uint32_t>(0xb25d11c) = req_type;

  c.tm_vt[0xb0 / 8] = (const void*)&s_fall;
  put_ptr(c.tm, c.tm_vt);
  c.cam_vt[0x120 / 8] = (const void*)&s_cam_pt;
  c.mgr_vt[0x70 / 8] = (const void*)&s_mgr_exit;
  put_ptr(c.mgr, c.mgr_vt);
  c.a8_vt[0x58 / 8] = (const void*)&s_a8;
  put_ptr(c.a8, c.a8_vt);
  c.ability_vt[0x50 / 8] = (const void*)&s_lock;
  c.ability_vt[0x58 / 8] = (const void*)&s_unlock;
  put_ptr(c.ability, c.ability_vt);
  put_ptr(c.cache + 0x50, c.graph);
  put_ptr(c.cache + 0xa0, c.a0);

  auto o_ctor = o.fn<MSABI void* (*)(void*)>(0x140ee00);
  auto o_p_enter = o.fn<MSABI void (*)(void*, const void*)>(0x140e870);
  auto o_p_exit = o.fn<MSABI void (*)(void*, uint64_t)>(0x14138d0);
  auto o_p_batch1 = o.fn<MSABI void (*)(void* const*, int, float)>(0x140ed20);
  auto o_p_batch2 = o.fn<MSABI void (*)(void* const*, int, float)>(0x140ed90);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x140f740);
  auto o_ct = o.fn<MSABI bool (*)(void*)>(0x140f960);
  auto o_exit = o.fn<MSABI void (*)(void*, uint64_t)>(0x140fad0);
  auto o_event = o.fn<MSABI void (*)(void*, float)>(0x1410100);
  auto o_batch1 = o.fn<MSABI void (*)(void* const*, int, float)>(0x140fd90);
  auto o_batch2 = o.fn<MSABI void (*)(void* const*, int, float)>(0x1410030);

  auto has_call = [](Call kc) {
    for (size_t j = 0; j + 4 <= c.log[1].size(); ++j)
      if (get<uint32_t>(&c.log[1][j]) == kc) return true;
    return false;
  };
  int n_mode1 = 0, n_first = 0, n_inside = 0, n_outside = 0, n_wait = 0, n_reenter = 0, n_req = 0, n_fall = 0;
  int n_seen = 0, n_window = 0, n_at_actor = 0, n_exact = 0;
  ProcPort pport;
  Port port;
  for (int i = 0; i < n; ++i) {
    g_storm = r.chance(10);
    random_world(r);

    // 0x140ee00: all but the base's +0x1d..+0x20 and +0x23.
    {
      alignas(8) uint8_t a[0x4c];
      for (auto& b : a) b = uint8_t(r.next());
      o_ctor(a);
      const WallRunAnimEntryRequest b = NewAnimEntryRequest(req_type);
      const auto* bb = reinterpret_cast<const uint8_t*>(&b);
      k.eq_bytes(std::span(bb, 0x1d), std::span(a, 0x1d), "0x140ee00 request", i);
      k.eq_bytes(std::span(bb + 0x21, 2), std::span(a + 0x21, 2), "0x140ee00 request", i);
      k.eq_bytes(std::span(bb + 0x24, 0x4c - 0x24), std::span(a + 0x24, 0x4c - 0x24), "0x140ee00 request", i);
    }

    alignas(16) WallRunAnimEntry p;
    random_proc(r, p);

    // 0x140e870.
    {
      alignas(8) WallRunAnimEntryRequest q;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) b = uint8_t(r.next());
      q.point = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
      q.normal = ext3(r, unit(r));
      q.mode = r.chance(40) ? 0 : r.chance(80) ? 1 : uint32_t(r.next());
      if (r.chance(80)) c.wall_h = resolve_of(q.wall_ref);
      alignas(16) WallRunAnimEntry a = p, b = p;
      clear_logs();
      c.self = &a;
      o_p_enter(&a, &q);
      c.self = &b;
      AnimEntryOnEnter(b, q, pport);
      k.eq_bytes(bytes(b), bytes(a), "0x140e870 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x140e870 calls", i);
      n_mode1 += q.mode == 1;
      if (r.chance(50)) p = a;
    }

    // Batch 1 (the motion), then batch 2, over three copies with their own flags and time scales.
    {
      random_clip(r, p.start, p.end);
      alignas(16) WallRunAnimEntry a[3], b[3];
      void* ap[3];
      for (int j = 0; j < 3; ++j) {
        a[j] = p;
        if (j) {
          a[j].time_scale = r.chance(50) ? 1.0f : r.uni(0, 2);
          a[j].batch_flags = r.chance(70) ? 1 : kFlags[r.next() % 6];
        }
        b[j] = a[j];
        ap[j] = &a[j];
      }
      const float dt = r.chance(g_storm ? 40 : 5) ? nan(r) : r.chance(3) ? ext(r) : r.uni(0, 0.05f);
      for (int j = 0; j < 3; ++j) {
        clear_logs();
        c.self = &a[j];
        o_p_batch1(&ap[j], 1, dt);
        c.self = &b[j];
        c.n_root = 0;
        AnimEntryUpdate(b[j], dt, pport);
        k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x140ed20 processor", i);
        k.eq_bytes(c.log[0], c.log[1], "0x140ed20 calls", i);
        if (j || !has_call(kMove)) continue;
        n_first += has_call(kAnimLen);
        n_inside += has_call(kRoot);
        n_outside += !has_call(kRoot);
      }
      for (int j = 0; j < 3; ++j) {
        clear_logs();
        c.self = &a[j];
        o_p_batch2(&ap[j], 1, dt);
        c.self = &b[j];
        AnimEntryRefresh(b[j], pport);
        k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x140ed90 processor", i);
        k.eq_bytes(c.log[0], c.log[1], "0x140ed90 calls", i);
      }
      p = a[0];
    }

    // 0x14138d0.
    {
      alignas(16) WallRunAnimEntry a = p, b = p;
      clear_logs();
      c.self = &a;
      o_p_exit(&a, r.next());
      c.self = &b;
      AnimEntryOnExit(pport);
      k.eq_bytes(bytes(b), bytes(a), "0x14138d0 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x14138d0 calls", i);
    }

    alignas(16) WallRunAnimEntryLocal d;
    random_driver(r, d);

    // 0x140f740.
    {
      alignas(8) WallRunAnimEntryRequest q;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) b = uint8_t(r.next());
      q.point = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
      q.normal = ext3(r, unit(r));
      if (r.chance(80)) c.wall_h = resolve_of(q.wall_ref);
      alignas(16) WallRunAnimEntryLocal a = d, b = d;
      clear_logs();
      c.self = &a;
      o_enter(&a, &q);
      c.self = &b;
      AnimEntryDriverOnEnter(b, q, port);
      k.eq_bytes(bytes(b), bytes(a), "0x140f740 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x140f740 calls", i);
      k.eq_bytes(c.cam[0], c.cam[1], "0x140f740 camera", i);
      if (r.chance(50)) d = a;
      std::memcpy(c.cam[0], c.cam[1], sizeof c.cam[0]);
    }

    // Driver batch 1, then batch 2, over three drivers.
    {
      random_probe(r);
      random_clip(r, 0.0f, d.window_end);
      alignas(16) WallRunAnimEntryLocal a[3], b[3];
      void* ap[3];
      for (int j = 0; j < 3; ++j) {
        if (j) random_driver(r, a[j]);
        else a[j] = d;
        b[j] = a[j];
        ap[j] = &a[j];
      }
      const float dt = r.uni(0, 0.05f);
      for (int j = 0; j < 3; ++j) {
        clear_logs();
        c.self = &a[j];
        o_batch1(&ap[j], 1, dt);
        c.self = &b[j];
        AnimEntryDriverUpdate(b[j], c.probe, port);
        k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x140fd90 driver", i);
        k.eq_bytes(c.log[0], c.log[1], "0x140fd90 calls", i);
        if (j) continue;
        n_seen += a[j].reenter != 0;
        n_window += has_call(kAnimLen);
      }
      for (int j = 0; j < 3; ++j) {
        clear_logs();
        c.self = &a[j];
        o_batch2(&ap[j], 1, dt);
        c.self = &b[j];
        AnimEntryDriverRefresh(b[j], port);
        k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x1410030 driver", i);
        k.eq_bytes(c.log[0], c.log[1], "0x1410030 calls", i);
      }
      d = a[0];
    }

    // 0x1410100.
    {
      random_clip(r, 0.0f, d.window_end);
      if (r.chance(40)) c.anim_t = near(r, std::fmin(d.window_end, c.anim_len) + 0.07f);
      float value = r.chance(5) ? ext(r) : r.uni(0, 0.1f);
      alignas(16) WallRunAnimEntryLocal a = d, b = d;
      if (r.chance(5)) {
        // e - t == 0.001f exactly needs e in [2^-10, 2^-9), where e and 0.001f share an exponent.
        a.window_end = b.window_end = r.uni(0.0011f, 0.0019f) - 0.07f;
        c.anim_len = std::fmax(c.anim_len, 0.0f);
        c.anim_t = (a.window_end + 0.07f) - 0.001f;
        value = r.uni(0, 1e-3f);
        n_exact += (a.window_end + 0.07f) - c.anim_t == 0.001f;
      }
      clear_logs();
      c.self = &a;
      o_event(&a, value);
      c.self = &b;
      AnimEntryDriverEvent(b, value, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1410100 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1410100 calls", i);
      n_at_actor += !(std::fmin(d.window_end, c.anim_len) + 0.07f > c.anim_t);
    }

    // 0x140f960.
    {
      random_probe(r);
      random_proc(r, c.proc);
      c.tip = r.chance(30) ? near(r, c.proc.end) : maybe(r, r.uni(0, 1.5f));
      c.f7d4 = maybe(r, r.uni(0, 3));
      c.r_req = r.chance(60), c.r_fall = r.chance(50);
      WallRunReentryTm tm;
      tm.dir = ext3(r, unit(r));
      tm.time = r.chance(40) ? r.uni(0, 1) : r.chance(50) ? 0.0f : maybe(r, -r.uni(0, 1));
      std::memcpy(c.tm + 0xb04, &tm.dir, 12);
      std::memcpy(c.tm + 0xb10, &tm.time, 4);
      alignas(16) WallRunAnimEntryLocal a = d, b = d;
      clear_logs();
      c.self = &a;
      const bool ra = o_ct(&a);
      c.self = &b;
      const bool rb = AnimEntryDriverCheckTransitions(b, c.probe, tm, port);
      k.eq_u32(rb, ra, "0x140f960 result", i);
      k.eq_bytes(bytes(b), bytes(a), "0x140f960 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x140f960 calls", i);
      n_wait += !has_call(kF7d4);
      n_reenter += has_call(kF7d4) && d.reenter;
      n_req += has_call(kRequest);
      n_fall += has_call(kFall);
    }

    // 0x140fad0.
    {
      c.has_cam = r.chance(85);
      put_ptr(c.cache + 0x108, c.has_cam ? c.cam[1] : nullptr);
      c.has_mgr = r.chance(85);
      put_ptr(c.cache + 0xf0, c.has_mgr ? c.mgr : nullptr);
      c.has_ability = r.chance(80);
      put_ptr(c.cache + 0x60, c.has_ability ? c.ability : nullptr);
      alignas(16) WallRunAnimEntryLocal a = d;
      clear_logs();
      c.self = &a;
      o_exit(&a, c.next);
      AnimEntryDriverOnExit(port);
      k.eq_bytes(bytes(a), bytes(d), "0x140fad0 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x140fad0 calls", i);
      k.eq_bytes(c.cam[0], c.cam[1], "0x140fad0 camera", i);
    }
  }
  std::fprintf(stderr,
               "%d cases: %d mode-1 entries; motions %d first, %d inside / %d outside the window; driver %d probe "
               "walls, %d window reads, %d events at the actor, %d with 0.001 left; transitions %d waiting, %d re-entries tried, %d "
               "requests, %d falls\n",
               n, n_mode1, n_first, n_inside, n_outside, n_seen, n_window, n_at_actor, n_exact, n_wait, n_reenter, n_req,
               n_fall);
  return k.report();
}
