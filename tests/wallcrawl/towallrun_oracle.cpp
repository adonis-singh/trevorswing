// Oracle test of HeroStateWallCrawlToWallRun (port/wallcrawl/towallrun.cpp): the original functions from
// Spider-Man2.exe with their engine calls patched to stubs, and the port, on random states. Compares the whole
// state or driver, the call logs and the camera and mover bytes the originals write.
//   0x140b630 shared OnEnter (base 0x1413870, State::OnEnter, vf20 0x140bd80 with 0x1413920 and 0x140cae0, the
//     clip 0x140c1e0 with AngleBetween, the yaw 0x1413d20, the probe offset 0x140c060, Mat3 products real; the
//     handle, entity, mover, anim graph, clip, HMM, probe and ability calls stubbed)
//   0x140bbf0 shared OnExit (base 0x14138d0 real; [cache+0xa8] vf+0x58, the mover and HMM calls stubbed)
//   0x140bde0 batch A on 1 or 2 states (0x140cae0, the motion 0x140d560 with TurnAway 0x1413b90, the probe step
//     0x140cfc0, the hover 0x1413e00 with AngleBetween and tanf 0x506fca7 and the matrix helpers real; the graph
//     and clip queries, HeroState_Move, the mover, position, feet, TimeInPhase and 0x107dd60 stubbed)
//   0x140be80 batch B (0x1414140, vf20 real)
//   0x140dc10 driver OnEnter (base 0x1414180, 0x3678b70, vf20 0x1414470, vf19 0x140deb0 real; input, stick,
//     ability lock, 0x34d2e50, 0xf55f30, 0xf1ec40 and the camera 0xf7e220 stubbed)
//   0x140dca0 CheckTransitions (0x140c6c0, 0x140bf20, the options ctor 0x14155c0, vf22 0x1414610 with the
//     request ctor 0x14204d0 real; the component lookup, TimeInPhase, the TM slots and the request calls stubbed)
//   0x1414280 driver OnExit, 0x140df10 / 0x140e000 driver batches (0x1415710, vf19 real; TimeInState stubbed)
// Needs the game files. Usage: wallcrawl_towallrun_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <span>
#include <vector>

#include "msm2/wallcrawl_towallrun.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::wallcrawl;
using wallrun::WallRunReentry;
using wallrun::WallRunReentryTm;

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
Vec3 cross(const Vec3& a, const Vec3& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Mat4 rot(Rng& r) {
  const Vec3 a = unit(r), t = unit(r);
  const Vec3 b = Norm(cross(t, a)), c = cross(a, b);
  return {{{a.x, a.y, a.z, 0}, {b.x, b.y, b.z, 0}, {c.x, c.y, c.z, 0},
           {r.uni(-200, 200), r.uni(-20, 100), r.uni(-200, 200), 1}}};
}
Mat3 rot3(Rng& r) {
  const Mat4 m = rot(r);
  Mat3 o{{{m.r[0].x, m.r[0].y, m.r[0].z}, {m.r[1].x, m.r[1].y, m.r[1].z}, {m.r[2].x, m.r[2].y, m.r[2].z}}};
  if (r.chance(2)) (&o.r[r.next() % 3].x)[r.next() % 3] = ext(r);
  return o;
}
Quat quat(Rng& r) {
  const Vec3 a = unit(r);
  const float h = r.uni(-1.6f, 1.6f), s = std::sin(h);
  Quat q{a.x * s, a.y * s, a.z * s, std::cos(h)};
  if (r.chance(3)) q.x = ext(r);
  return q;
}
Vec3 pos(Rng& r) { return ext3(r, {r.uni(-50, 50), r.uni(-5, 50), r.uni(-50, 50)}); }

enum Call : uint32_t {
  kResolve, kEntity, kAttach, kFlagsSet, kFlagsClear, kDetach, kA8, kWallInfo, kRestart, kAnimReq, kVar, kHmmExitA,
  kHmmExitB, kPosition, kProbeSet, kLock, kUnlock, kRange, kMoverUp, kHmmSpeedA, kHmmSpeedB, kHmmSpeedC, kAnimTime,
  kRootDelta, kRoot, kMove, kPose, kSetPos, kTip, kFeetA, kFeetB, kFeetC, kTis, kStick, kC2d8Enter,
  kC2d8Exit, kBaseExit, kCamCrawl, kRemoteComp, k7a0, kTopMount, kToLedge, kAnimToWallRun, kFall, kRequest
};

struct Ctx {
  std::vector<uint8_t> log[2];
  const uint8_t* base = nullptr;
  const void* self[2] = {};  // the states or drivers under test (original side)
  const void* tip_self = nullptr;
  alignas(16) uint8_t cache[0x300] = {}, actor[0x90] = {}, actor_x[0x80] = {}, graph[0x640] = {}, clip[0x410] = {},
                      tm[0xb20] = {}, mover[2][0x780] = {}, hmm[0x10] = {}, a8[0x10] = {}, went[0x90] = {},
                      ability[0x10] = {}, a0[0x60] = {}, input[0x10] = {}, entry[0x10] = {}, c2d8[0x10] = {},
                      cam[2][0x400] = {}, hobj[2][0x160] = {}, cfg_comp[0x10] = {}, cfg[0xc0] = {};
  alignas(16) float xform[0x20] = {};
  alignas(16) WallRunProbe probe{};
  const void* tm_vt[0x120] = {};
  const void* a8_vt[0x20] = {};
  const void* ability_vt[0x20] = {};
  const void* drv_vt[0x20] = {};
  const void* proc_vt[0x20] = {};
  alignas(16) ToWallRunShared proc{};
  WallRunReentryTm rtm{};
  uint32_t wall_h = 0, last_anim = 0;
  bool has_wall_ent = false, has_actor_m = false, has_a8 = false, has_mover = false, has_hmm = false;
  bool has_input = false, has_entry = false, held = false, has_probe = false, has_2d8 = false, has_ability = false;
  bool has_cfg_comp = false, has_cfg = false;
  launch::RootDelta rd{}, root{};
  Vec3 pos{}, stick{};
  float range[2] = {}, anim_t = 0, tip = 0, tis = 0, stick_mag = 0;
  uint64_t next = 0;
  bool r_7a0 = false, r_top = false, r_ledge = false, r_animwr = false, r_fall = false, r_req = false;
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
bool is_self(const void* p) { return p && (p == c.self[0] || p == c.self[1]); }
bool has_call(Call k) {
  for (size_t i = 0; i + 4 <= c.log[1].size(); ++i)
    if (get<uint32_t>(&c.log[1][i]) == k) return true;
  return false;
}

uint32_t resolve_of(uint64_t ref) { return uint32_t(ref ^ (ref >> 29)) | 1; }
float range_of(uint32_t hash) {
  need(hash == 0xafea2dde || hash == 0x3bff28c9);
  return c.range[hash == 0x3bff28c9];
}
void log_request(int who, const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& vel, float speed,
                 float min_speed, uint32_t anim, float f1f8, float timer, const uint8_t* b6x) {
  call(who, kRequest), val(who, point), val(who, normal), val(who, handle), val(who, vel), val(who, speed);
  val(who, min_speed), val(who, anim), val(who, f1f8), val(who, timer);
  put_bytes(who, b6x, 0x9);
}

struct Port final : ToWallRunCalls {
  bool RequestWallRun(const WallRunReentry& q) override {
    // +0x68..+0x70 with the ctor's zeros at +0x6b, +0x6d and +0x70.
    const uint8_t b[9] = {q.anim_start, q.anim_keep_clip, q.f6a, 0, q.f6c, 0, q.f2f2, q.flatten, 0};
    log_request(0, q.point, q.normal, q.handle, q.vel_dir, q.speed, q.min_speed, q.anim_override, 1e30f, q.timer238,
                b);
    return c.r_req;
  }
  uint32_t ResolveHandle(uint64_t ref) override {
    call(0, kResolve), val(0, ref);
    return resolve_of(ref);
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* s) override {
    call(0, kEntity), val(0, handle);
    if (!c.has_wall_ent) return false;
    const uint8_t* x = get<const uint8_t*>(c.went);
    if (!x) return false;
    std::memcpy(m, x, sizeof *m);
    std::memcpy(s, x + 0x70, sizeof *s);
    return true;
  }
  void MoverWallAttach(uint32_t handle) override { call(0, kAttach), val(0, handle); }
  void MoverFlagsSet() override { call(0, kFlagsSet); }
  void ExitA8() override {
    if (c.has_a8) call(0, kA8), val(0, 4u);
  }
  void MoverWallDetach() override { call(0, kDetach), val(0, uint8_t(1)); }
  void MoverFlagsClear() override { call(0, kFlagsClear); }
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
  void AbilityUnlock() override {
    if (c.has_ability) call(0, kUnlock), val(0, 1u), val(0, 3u);
  }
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
  void Cache2d8Exit() override {
    if (c.has_2d8) call(0, kC2d8Exit);
  }

  bool ActorTransform(Mat4* m, Vec3* s) override {
    if (!c.has_actor_m) return false;
    std::memcpy(m, c.actor_x, sizeof *m);
    std::memcpy(s, c.actor_x + 0x70, sizeof *s);
    return true;
  }
  Vec3 ActorPosition() override {
    call(0, kPosition);
    return c.pos;
  }
  void SetActorPosition(const Vec3& p) override {
    if (c.has_actor_m) call(0, kSetPos), val(0, p);
  }
  void WallInfo(const Vec3& normal, const Vec3& dir) override { call(0, kWallInfo), val(0, normal), val(0, dir); }
  void GraphRestart() override { call(0, kRestart); }
  void AnimRequest(uint32_t anim) override {
    call(0, kAnimReq), val(0, anim), val(0, 0u), val(0, -1.0f), val(0, uint64_t(0));
  }
  void GraphVar(uint32_t hash, float v) override { call(0, kVar), val(0, hash), val(0, v); }
  void HmmCrawlExit() override {
    call(0, kHmmExitA), call(0, kHmmExitB);
    c.hobj[0][0x157] |= 4;
  }
  const WallRunProbe* ProbeComponent() override { return c.has_probe ? &c.probe : nullptr; }
  void ProbeSetWallTimed(const Vec3& point, const Vec3& normal, const Vec3& disp) override {
    call(0, kProbeSet), val(0, point), val(0, normal), val(0, disp), val(0, uint8_t(1));
  }
  uint64_t CurrentClip() override { return uint64_t(c.clip); }
  float ClipRange(uint64_t clip, uint32_t hash) override {
    need(clip == uint64_t(c.clip));
    call(0, kRange), val(0, hash);
    return range_of(hash);
  }
  float ClipDuration(uint64_t clip) override { return get<float>(reinterpret_cast<const uint8_t*>(clip) + 0x400); }
  float ClipPhase(uint64_t clip) override { return get<float>(reinterpret_cast<const uint8_t*>(clip) + 0x3f0); }
  float AnimTime() override {
    call(0, kAnimTime);
    return c.anim_t;
  }
  launch::RootDelta ClipRootDelta() override {
    call(0, kRootDelta);
    return c.rd;
  }
  launch::RootDelta Root(uint64_t clip, float t0, float t1) override {
    call(0, kRoot), val(0, uint8_t(clip == uint64_t(c.clip))), val(0, t0), val(0, t1);
    return c.root;
  }
  Vec3 GraphVelocity() override { return get<Vec3>(c.graph + 0x54c); }
  Quat GraphRotation() override { return get<Quat>(c.graph + 0x5b4); }
  void HeroMove(const Vec3& disp, const Vec3& facing) override { call(0, kMove), val(0, disp), val(0, facing); }
  bool HasMover() override { return c.has_mover; }
  void MoverF104(const Vec3& v) override { std::memcpy(c.mover[0] + 0x104, &v, 12); }
  void MoverUp(const Vec3& up) override { call(0, kMoverUp), val(0, up); }
  void MoverMode(int32_t m) override { std::memcpy(c.mover[0] + 0x628, &m, 4); }
  void MoverPose(const Vec3& disp, const Mat3& R) override {
    c.mover[0][0x77c] |= 4;
    call(0, kPose), val(0, disp), val(0, R);
  }
  bool HasHmm() override { return c.has_hmm; }
  void HmmSpeed(float v) override {
    call(0, kHmmSpeedA), val(0, v), call(0, kHmmSpeedB), val(0, v), call(0, kHmmSpeedC), val(0, v);
  }
  void Feet(const Vec3& v) override {
    call(0, kFeetA), val(0, v), val(0, uint8_t(1)), val(0, 0.0f), val(0, uint8_t(1)), val(0, uint8_t(0));
    call(0, kFeetB), val(0, v), val(0, uint8_t(1)), val(0, 0.0f), val(0, uint8_t(1));
    call(0, kFeetC), val(0, v), val(0, uint8_t(1)), val(0, 0.0f), val(0, uint8_t(1));
  }
  float TimeInPhase() override {
    call(0, kTip);
    return c.tip;
  }
  bool HeroConfigB0(float* v) override {
    if (!c.has_cfg_comp || !c.has_cfg) return false;
    *v = get<float>(c.cfg + 0xb0);
    return true;
  }

  ToWallRunShared& Remote() override {
    call(0, kRemoteComp);
    return c.proc;
  }
  void CameraFromCrawl() override { call(0, kCamCrawl); }
  bool Try7a0(const Vec3& v) override {
    call(0, k7a0), val(0, v);
    return c.r_7a0;
  }
  bool TryTopMount(const Vec3& normal, const Vec3& dir, float speed, bool low) override {
    call(0, kTopMount), val(0, normal), val(0, dir), val(0, speed), val(0, uint8_t(low));
    return c.r_top;
  }
  bool TryToLedge(const Vec3& normal, const Vec3& dir) override {
    call(0, kToLedge), val(0, normal), val(0, dir);
    return c.r_ledge;
  }
  bool TryAnimToWallRun(const Vec3& normal, const Vec3& dir, uint32_t handle, float speed, float time) override {
    call(0, kAnimToWallRun), val(0, normal), val(0, dir), val(0, handle), val(0, speed), val(0, time);
    return c.r_animwr;
  }
  bool Fall() override {
    call(0, kFall), val(0, Vec3{0, 0, 0}), val(0, uint8_t(1)), val(0, 0u);
    return c.r_fall;
  }
  const WallRunReentryTm& ReentryTm() override {
    std::memcpy(&c.rtm.dir, c.tm + 0xb04, 12);
    std::memcpy(&c.rtm.time, c.tm + 0xb10, 4);
    return c.rtm;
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
  return c.has_wall_ent ? c.went : nullptr;
}
MSABI const void* s_comp(const uint8_t* at, const uint8_t* cls) {
  need(at == c.actor + (get<uint16_t>(c.actor + 0x88) ? 0x80 : 0x58));
  if (cls == c.base + 0xb220220) return c.has_cfg_comp ? c.cfg_comp : nullptr;
  if (cls == c.base + 0xb1f48c0) return c.has_probe ? &c.probe : nullptr;
  need(cls == c.base + 0xb25cda0);
  call(1, kRemoteComp);
  return &c.proc;
}
MSABI const void* s_config(const void* comp) {
  need(comp == c.cfg_comp);
  return c.has_cfg ? c.cfg : nullptr;
}
MSABI uint32_t* s_wall_attach(const void* self, uint32_t* out, uint32_t handle) {
  need(is_self(self));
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
  need(is_self(self));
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
MSABI void s_restart(const void* g, uint32_t z) {
  need(g == c.graph && z == 0);
  call(1, kRestart);
}
MSABI void s_anim_req(const void* g, void*, uint32_t anim, uint32_t z, float f, uint64_t z2) {
  need(g == c.graph);
  c.last_anim = anim;
  call(1, kAnimReq), val(1, anim), val(1, z), val(1, f), val(1, z2);
}
MSABI void s_var(const void* g, uint32_t hash, float v) {
  need(g == c.graph);
  call(1, kVar), val(1, hash), val(1, v);
}
MSABI void s_hmm_exit_a(const void* m) {
  need(m == c.hmm);
  call(1, kHmmExitA);
}
MSABI uint8_t* s_hmm_exit_b(const void* m) {
  need(m == c.hmm);
  call(1, kHmmExitB);
  return c.hobj[1];
}
MSABI const Vec3* s_position(const void* self) {
  need(is_self(self));
  call(1, kPosition);
  return &c.pos;
}
MSABI void s_probe_set(void* W, const Vec3* p, const Vec3* n, const Vec3* d, uint8_t timed) {
  need(W == &c.probe);
  call(1, kProbeSet), val(1, *p), val(1, *n), val(1, *d), val(1, timed);
}
MSABI void s_lock(void* o, uint32_t a, uint32_t b, float f) {
  need(o == c.ability);
  call(1, kLock), val(1, a), val(1, b), val(1, f);
}
MSABI void s_unlock(void* o, uint32_t a, uint32_t b) {
  need(o == c.ability);
  call(1, kUnlock), val(1, a), val(1, b);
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
MSABI float s_range(const void* actor, const void* clip, uint32_t hash) {
  need(actor == c.actor && clip == c.clip);
  call(1, kRange), val(1, hash);
  return range_of(hash);
}
MSABI void s_mover_up(const uint8_t* m, const Vec3* up) {
  need(m == c.mover[1] + 0x5f4);
  call(1, kMoverUp), val(1, *up);
}
MSABI void s_hmm_speed_a(const void* m, float v) {
  need(m == c.hmm);
  call(1, kHmmSpeedA), val(1, v);
}
MSABI void s_hmm_speed_b(const void* m, float v) {
  need(m == c.hmm);
  call(1, kHmmSpeedB), val(1, v);
}
MSABI void s_hmm_speed_c(const void* m, float v) {
  need(m == c.hmm);
  call(1, kHmmSpeedC), val(1, v);
}
MSABI float s_anim_time(const void* g, uint32_t z) {
  need(g == c.graph && z == 0);
  call(1, kAnimTime);
  return c.anim_t;
}
MSABI uint8_t* s_root_delta(const void* g, uint8_t* out) {
  need(g == c.graph);
  call(1, kRootDelta);
  std::memcpy(out + 4, &c.rd, sizeof c.rd);
  return out;
}
MSABI uint8_t* s_root(const void* g, const void* clip, uint8_t* out, float t0, float t1) {
  need(g == c.graph);
  call(1, kRoot), val(1, uint8_t(clip == c.clip)), val(1, t0), val(1, t1);
  std::memcpy(out + 4, &c.root, sizeof c.root);
  return out;
}
MSABI void s_move(const void* self, const Vec3* d, const Vec3* f, uint64_t z) {
  need(is_self(self) && z == 0);
  call(1, kMove), val(1, *d), val(1, *f);
}
MSABI void s_pose(const uint8_t* m, const Vec3* d, const Mat3* R) {
  need(m == c.mover[1]);
  call(1, kPose), val(1, *d), val(1, *R);
}
MSABI void s_set_pos(const void* x, const Vec3* p) {
  need(x == c.actor_x);
  call(1, kSetPos), val(1, *p);
}
MSABI float s_tip(const void* self, uint32_t z) {
  need((self == c.tip_self || is_self(self)) && z == 0);
  call(1, kTip);
  return c.tip;
}
MSABI void s_feet_a(const void* m, const Vec3* v, uint8_t a, float f, uint8_t b, uint8_t d) {
  need(m == c.hmm);
  call(1, kFeetA), val(1, *v), val(1, a), val(1, f), val(1, b), val(1, d);
}
MSABI void s_feet_b(const void* m, const Vec3* v, uint8_t a, float f, uint8_t b) {
  need(m == c.hmm);
  call(1, kFeetB), val(1, *v), val(1, a), val(1, f), val(1, b);
}
MSABI void s_feet_c(const void* m, const Vec3* v, uint8_t a, float f, uint8_t b) {
  need(m == c.hmm);
  call(1, kFeetC), val(1, *v), val(1, a), val(1, f), val(1, b);
}
MSABI float s_tis(const void* self) {
  need(is_self(self));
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
MSABI void s_2d8_enter(void* p) {
  need(p == c.c2d8);
  call(1, kC2d8Enter);
}
MSABI void s_2d8_exit(void* p) {
  need(p == c.c2d8);
  call(1, kC2d8Exit);
}
MSABI void s_base_exit(const void* self, uint64_t next) {
  need(is_self(self));
  call(1, kBaseExit), val(1, next);
}
MSABI void s_cam_crawl(const uint8_t* p, uint32_t z) {
  need(p == c.cam[1] + 0x3a8 && z == 0);
  call(1, kCamCrawl);
}
MSABI bool s_7a0(const void* tm, uint8_t one, const Vec3* v) {
  need(tm == c.tm && one == 1);
  call(1, k7a0), val(1, *v);
  return c.r_7a0;
}
MSABI bool s_top(const void* tm, const Vec3* n, const Vec3* d, float speed, uint8_t low) {
  need(tm == c.tm);
  call(1, kTopMount), val(1, *n), val(1, *d), val(1, speed), val(1, low);
  return c.r_top;
}
MSABI bool s_toledge(const void* tm, const Vec3* n, const Vec3* d) {
  need(tm == c.tm);
  call(1, kToLedge), val(1, *n), val(1, *d);
  return c.r_ledge;
}
MSABI bool s_animwr(const void* tm, const Vec3* n, const Vec3* d, uint32_t h, float speed, float time) {
  need(tm == c.tm);
  call(1, kAnimToWallRun), val(1, *n), val(1, *d), val(1, h), val(1, speed), val(1, time);
  return c.r_animwr;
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
  need(is_self(self) && cls == c.base + 0xb25edc0);
  log_request(1, c.pend.point, c.pend.normal, c.pend.handle, c.pend.vel, get<float>(q + 0x54), get<float>(q + 0x58),
              get<uint32_t>(q + 0x5c), get<float>(q + 0x60), get<float>(q + 0x64), q + 0x68);
  return c.r_req;
}
MSABI void* s_memset(void* p, int v, size_t n) { return std::memset(p, v, n); }

// Actor and wall entity.
void random_world(Rng& r) {
  c.has_actor_m = r.chance(90);
  const Mat4 am = rot(r);
  for (auto& b : c.actor_x) b = uint8_t(r.next());
  std::memcpy(c.actor_x, &am, sizeof am);
  for (int j = 0; j < 3; ++j) {
    const float s = r.chance(5) ? ext(r) : r.chance(70) ? 1.0f : r.uni(0.5f, 2.0f);
    std::memcpy(c.actor_x + 0x70 + 4 * j, &s, 4);
  }
  put_ptr(c.actor, c.has_actor_m ? c.actor_x : nullptr);
  const uint16_t sel = r.chance(50) ? 0 : uint16_t(r.next());
  std::memcpy(c.actor + 0x88, &sel, 2);

  c.has_wall_ent = r.chance(90);
  const Mat4 wm = rot(r);
  std::memcpy(c.xform, &wm, sizeof wm);
  for (int j = 0; j < 3; ++j) c.xform[0x1c + j] = r.chance(5) ? ext(r) : r.uni(0.2f, 3.0f);
  put_ptr(c.went, r.chance(95) ? c.xform : nullptr);

  c.pos = ext3(r, {am.r[3].x + r.uni(-2, 2), am.r[3].y + r.uni(-3, 1), am.r[3].z + r.uni(-2, 2)});
  c.rd = {quat(r), ext3(r, {r.uni(-2, 2), r.uni(-1, 3), r.uni(-2, 2)})};
  c.root = {quat(r), ext3(r, {r.uni(-2, 2), r.uni(-1, 3), r.uni(-2, 2)})};
}

// Engine objects of the cache, the graph and the clip.
void random_engine(Rng& r) {
  c.has_input = r.chance(90), c.has_entry = r.chance(90), c.held = r.chance(50);
  put_ptr(c.a0 + 0x50, c.has_input ? c.input : nullptr);
  c.tis = r.chance(10) ? 1e-4f : r.chance(10) ? r.uni(0, 2e-4f) : maybe(r, r.uni(0, 1));
  c.stick = ext3(r, unit(r));
  c.stick_mag = maybe(r, r.uni(0, 1));
  c.has_probe = r.chance(80), c.has_2d8 = r.chance(60), c.has_ability = r.chance(80);
  c.has_a8 = r.chance(80), c.has_mover = r.chance(85), c.has_hmm = r.chance(85);
  put_ptr(c.cache + 0x290, c.has_probe ? &c.probe : nullptr);
  put_ptr(c.cache + 0x2d8, c.has_2d8 ? c.c2d8 : nullptr);
  put_ptr(c.cache + 0x60, c.has_ability ? c.ability : nullptr);
  put_ptr(c.cache + 0xa8, c.has_a8 ? c.a8 : nullptr);
  put_ptr(c.cache + 0xf0, c.has_hmm ? c.hmm : nullptr);
  for (auto& x : c.mover[1]) x = uint8_t(r.next());
  std::memcpy(c.mover[0], c.mover[1], sizeof c.mover[0]);
  put_ptr(c.cache + 0xf8, c.has_mover ? c.mover[1] : nullptr);
  for (auto& b : c.cam[1]) b = uint8_t(r.next());
  std::memcpy(c.cam[0], c.cam[1], sizeof c.cam[0]);
  put_ptr(c.cache + 0x108, c.cam[1]);
  c.next = r.next();

  for (auto& b : c.graph) b = uint8_t(r.next());
  const Vec3 gv = ext3(r, {r.uni(-3, 3), r.uni(-1, 6), r.uni(-3, 3)});
  const Quat gq = quat(r);
  std::memcpy(c.graph + 0x54c, &gv, 12);
  std::memcpy(c.graph + 0x5b4, &gq, 16);
  const float dur = r.chance(5) ? ext(r) : r.uni(0.3f, 2.0f), phase = r.chance(5) ? ext(r) : r.uni(0, 1);
  std::memcpy(c.clip + 0x400, &dur, 4);
  std::memcpy(c.clip + 0x3f0, &phase, 4);
  c.range[0] = r.chance(20) ? -1.0f : maybe(r, r.uni(0.1f, 1.0f));
  c.range[1] = r.chance(20) ? -1.0f : maybe(r, r.uni(0, 1.0f));
  c.has_cfg_comp = r.chance(90), c.has_cfg = r.chance(90);
  const float radius = maybe(r, r.uni(0.2f, 0.8f));
  std::memcpy(c.cfg + 0xb0, &radius, 4);

  WallRunProbe& W = c.probe;
  W.valid = uint8_t(r.chance(70) ? 1 + r.next() % 255 : 0);
  W.normal = ext3(r, Norm({r.uni(-1, 1), r.uni(-0.3f, 0.3f), r.uni(-1, 1)}));
  W.point = pos(r);
  W.clearance = maybe(r, r.uni(0, 0.6f));
  W.has_top = uint8_t(r.chance(50) ? 0 : r.next());
  W.top_gap = r.chance(10) ? 2.3f : maybe(r, r.uni(0, 5));
  W.f11fd = uint8_t(r.chance(50)), W.f11fe = uint8_t(r.chance(50));
  W.slot[1] = pos(r), W.slot[2] = pos(r);
}

void random_shared(Rng& r, ToWallRunShared& s) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof s]>(s)) b = uint8_t(r.next());
  put_ptr(reinterpret_cast<uint8_t*>(&s), c.proc_vt);
  s.actor = uint64_t(c.actor);
  s.cache = uint64_t(c.cache);
  s.batch_flags = r.chance(85) ? uint8_t((r.next() & ~3u) | 1) : uint8_t(r.next());
  s.wall_handle = c.wall_h;
  s.to_world = rot(r);
  s.to_local = r.chance(80) ? Inverse(s.to_world) : rot(r);
  s.feet = ext3(r, {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)});
  s.l_feet = r.chance(80) ? Vec3{0, 0, 0} : ext3(r, {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)});
  s.up = ext3(r, unit(r)), s.l_up = ext3(r, unit(r));
  s.point = pos(r), s.l_point = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
  s.normal = ext3(r, unit(r)), s.l_normal = ext3(r, unit(r));
  s.flat = ext3(r, unit(r)), s.l_flat = ext3(r, unit(r));
  s.rot = rot3(r), s.l_rot = rot3(r);
  s.lift = r.chance(30) ? 1e30f : maybe(r, r.uni(-2, 1));
  s.blend = r.chance(5) ? ext(r) : r.chance(5) ? r.uni(0, 2e-4f) : r.uni(0.1f, 1.0f);
  s.window = r.chance(20) ? 1e30f : maybe(r, r.uni(0, 1.0f));
  s.side = r.chance(30) ? 1.0f : maybe(r, r.uni(0, 2));
}

void random_driver(Rng& r, ToWallRunLocal& d) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof d]>(d)) b = uint8_t(r.next());
  put_ptr(reinterpret_cast<uint8_t*>(&d), c.drv_vt);
  d.actor = uint64_t(c.actor);
  d.tm = uint64_t(c.tm);
  d.cache = uint64_t(c.cache);
  d.batch_flags = r.chance(85) ? uint8_t((r.next() & ~3u) | 1) : uint8_t(r.next());
  d.wall_handle = c.wall_h;
  d.to_world = rot(r);
  d.to_local = r.chance(80) ? Inverse(d.to_world) : rot(r);
  d.base_stick_mag = maybe(r, r.uni(0, 1));
  d.up = ext3(r, unit(r)), d.l_up = ext3(r, unit(r));
  d.normal = ext3(r, unit(r)), d.l_normal = ext3(r, unit(r));
  d.point = pos(r), d.l_point = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
}

void random_request(Rng& r, ToWallRunRequest& q) {
  for (auto& x : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) x = uint8_t(r.next());
  q.point = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
  q.normal = ext3(r, unit(r));
  q.up = r.chance(30) ? Vec3{0, 1, 0} : ext3(r, unit(r));
  c.wall_h = resolve_of(q.wall_ref);
}

void clear_logs() {
  for (auto& l : c.log) l.clear();
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"wallcrawl_towallrun_oracle"};
  Rng r(1);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x34d2e50, (const void*)&s_resolve},     {0x28a8970, (const void*)&s_entity},
      {0x29bd860, (const void*)&s_comp},        {0x29bea20, (const void*)&s_comp},
      {0x119f190, (const void*)&s_wall_attach}, {0x119e1c0, (const void*)&s_flags_set},
      {0x119e210, (const void*)&s_flags_clear}, {0x119e140, (const void*)&s_detach},
      {0xf331d0, (const void*)&s_wall_info},    {0x28cb150, (const void*)&s_restart},
      {0x28c7080, (const void*)&s_anim_req},    {0x28cebc0, (const void*)&s_var},
      {0x10ba850, (const void*)&s_hmm_exit_a},  {0x350cf90, (const void*)&s_hmm_exit_b},
      {0x29ba760, (const void*)&s_position},    {0xf55f30, (const void*)&s_probe_set},
      {0x28d2480, (const void*)&s_handle_get},  {0x28b6720, (const void*)&s_registry},
      {0x3257000, (const void*)&s_range},       {0x3509be0, (const void*)&s_mover_up},
      {0x350c8e0, (const void*)&s_hmm_speed_a}, {0x350cab0, (const void*)&s_hmm_speed_b},
      {0x350c7e0, (const void*)&s_hmm_speed_c}, {0x28cc750, (const void*)&s_anim_time},
      {0x28cbcf0, (const void*)&s_root_delta},  {0x28cbdd0, (const void*)&s_root},
      {0x119e880, (const void*)&s_move},        {0x3514690, (const void*)&s_pose},
      {0x2cf6a30, (const void*)&s_set_pos},     {0x3673d20, (const void*)&s_tip},
      {0x350d190, (const void*)&s_feet_a},      {0x350d2f0, (const void*)&s_feet_b},
      {0x350d030, (const void*)&s_feet_c},      {0x107dd60, (const void*)&s_config},
      {0x3673d70, (const void*)&s_tis},         {0x29e1050, (const void*)&s_input_entry},
      {0x29df9b0, (const void*)&s_analog_above}, {0x144e060, (const void*)&s_stick},
      {0xf1ec40, (const void*)&s_2d8_enter},    {0xf20c50, (const void*)&s_2d8_exit},
      {0x119f330, (const void*)&s_base_exit},   {0xf7e220, (const void*)&s_cam_crawl},
      {0x14140a0, (const void*)&s_setpn},       {0x14206e0, (const void*)&s_setvel},
      {0x119fac0, (const void*)&s_request},
  };
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  o.exe.set_import("vcruntime140.dll!memset", (const void*)&s_memset);
  // Startup initialisers 0x294f60 / 0x294fa0 fill the Mat3 identities; the Mat4 identity 0xa019980 likewise.
  o.fn<MSABI void (*)()>(0x294f60)();
  o.fn<MSABI void (*)()>(0x294fa0)();
  const Mat4 ident = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  std::memcpy(&o.exe.ref<float>(0xa019980), &ident, sizeof ident);

  c.tm_vt[0x7a0 / 8] = (const void*)&s_7a0;
  c.tm_vt[0x5f0 / 8] = (const void*)&s_top;
  c.tm_vt[0x5f8 / 8] = (const void*)&s_toledge;
  c.tm_vt[0x630 / 8] = (const void*)&s_animwr;
  c.tm_vt[0xb0 / 8] = (const void*)&s_fall;
  put_ptr(c.tm, c.tm_vt);
  c.a8_vt[0x58 / 8] = (const void*)&s_a8;
  put_ptr(c.a8, c.a8_vt);
  c.ability_vt[0x50 / 8] = (const void*)&s_lock;
  c.ability_vt[0x58 / 8] = (const void*)&s_unlock;
  put_ptr(c.ability, c.ability_vt);
  c.proc_vt[0x90 / 8] = c.base + 0xc10650;
  c.proc_vt[0xa0 / 8] = c.base + 0x140bd80;
  c.drv_vt[0x98 / 8] = c.base + 0x140deb0;
  c.drv_vt[0xa0 / 8] = c.base + 0x1414470;
  c.drv_vt[0xb0 / 8] = c.base + 0x1414610;
  put_ptr(c.cache + 0x50, c.graph);
  put_ptr(c.cache + 0xa0, c.a0);

  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x140b630);
  auto o_exit = o.fn<MSABI void (*)(void*, uint64_t)>(0x140bbf0);
  auto o_batch_a = o.fn<MSABI void (*)(void* const*, int, float)>(0x140bde0);
  auto o_batch_b = o.fn<MSABI void (*)(void* const*, int, float)>(0x140be80);
  auto o_l_enter = o.fn<MSABI void (*)(void*, const void*)>(0x140dc10);
  auto o_ct = o.fn<MSABI bool (*)(void*)>(0x140dca0);
  auto o_l_exit = o.fn<MSABI void (*)(void*, uint64_t)>(0x1414280);
  auto o_l_batch_a = o.fn<MSABI void (*)(void* const*, int, float)>(0x140df10);
  auto o_l_batch_b = o.fn<MSABI void (*)(void* const*, int, float)>(0x140e000);

  Port port;
  std::map<uint32_t, int> clips;
  int n_turn = 0, n_move = 0, n_push = 0, n_lift = 0, n_window = 0, n_done = 0, n_exit = 0, n_reenter = 0;
  int n_fall = 0, n_follow = 0;
  for (int i = 0; i < n; ++i) {
    random_world(r);
    random_engine(r);

    // 0x140b630.
    {
      alignas(8) ToWallRunRequest q;
      random_request(r, q);
      c.has_hmm = c.has_ability = true;
      put_ptr(c.cache + 0xf0, c.hmm);
      for (auto& x : c.hobj[1]) x = uint8_t(r.next());
      std::memcpy(c.hobj[0], c.hobj[1], sizeof c.hobj[0]);
      put_ptr(c.cache + 0x60, c.ability);
      alignas(16) ToWallRunShared a;
      random_shared(r, a);
      ToWallRunShared b = a;
      clear_logs();
      c.self[0] = &a, c.self[1] = nullptr;
      o_enter(&a, &q);
      c.self[0] = &b;
      ToWallRunOnEnter(b, q, port);
      k.eq_bytes(bytes(b), bytes(a), "0x140b630 state", i);
      k.eq_bytes(c.log[0], c.log[1], "0x140b630 calls", i);
      k.eq_bytes(c.hobj[0], c.hobj[1], "0x140b630 HMM", i);
      ++clips[c.last_anim];
    }

    // 0x140bbf0.
    {
      random_engine(r);
      alignas(16) ToWallRunShared a;
      random_shared(r, a);
      ToWallRunShared b = a;
      clear_logs();
      c.self[0] = &a, c.self[1] = nullptr;
      o_exit(&a, c.next);
      c.self[0] = &b;
      ToWallRunOnExit(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x140bbf0 state", i);
      k.eq_bytes(c.log[0], c.log[1], "0x140bbf0 calls", i);
      k.eq_bytes(c.mover[0], c.mover[1], "0x140bbf0 mover", i);
    }

    // 0x140bde0 on one or two states.
    {
      random_engine(r);
      c.has_probe = c.has_mover = c.has_hmm = true;
      put_ptr(c.cache + 0x290, &c.probe);
      put_ptr(c.cache + 0xf8, c.mover[1]);
      put_ptr(c.cache + 0xf0, c.hmm);
      const int count = r.chance(80) ? 1 : 2;
      alignas(16) ToWallRunShared a[2], b[2];
      for (int j = 0; j < count; ++j) {
        random_shared(r, a[j]);
        // The actor near the wall point, along the flat normal.
        if (r.chance(60)) {
          const float d = r.uni(-0.6f, 0.6f);
          c.pos = {a[j].point.x + d * a[j].flat.x, a[j].point.y + r.uni(-1, 1), a[j].point.z + d * a[j].flat.z};
        }
        b[j] = a[j];
      }
      const bool unset = a[0].lift == 1e30f;
      c.anim_t = r.chance(10) ? a[0].blend : r.chance(5) ? ext(r) : r.uni(0, 1.5f);
      c.tip = r.chance(5) ? ext(r) : r.uni(0, 1.5f);
      void* arr[3] = {&a[0], count > 1 ? &a[1] : nullptr, nullptr};
      clear_logs();
      c.self[0] = &a[0], c.self[1] = count > 1 ? &a[1] : nullptr;
      o_batch_a(arr, count, r.uni(0, 0.05f));
      c.self[0] = &b[0], c.self[1] = count > 1 ? &b[1] : nullptr;
      for (int j = 0; j < count; ++j) ToWallRunFrame(b[j], port);
      for (int j = 0; j < count; ++j) k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x140bde0 state", i);
      k.eq_bytes(c.log[0], c.log[1], "0x140bde0 calls", i);
      k.eq_bytes(c.mover[0], c.mover[1], "0x140bde0 mover", i);
      if (count == 1) {
        n_move += has_call(kMove);
        n_turn += has_call(kPose);
        n_push += has_call(kSetPos);
        n_lift += unset && has_call(kPose);
      }
    }

    // 0x140be80 on one or two states.
    {
      const int count = r.chance(70) ? 1 : 2;
      alignas(16) ToWallRunShared a[2], b[2];
      for (int j = 0; j < count; ++j) {
        random_shared(r, a[j]);
        b[j] = a[j];
      }
      void* arr[3] = {&a[0], count > 1 ? &a[1] : nullptr, nullptr};
      clear_logs();
      c.self[0] = &a[0], c.self[1] = count > 1 ? &a[1] : nullptr;
      o_batch_b(arr, count, r.uni(0, 0.05f));
      c.self[0] = &b[0], c.self[1] = count > 1 ? &b[1] : nullptr;
      for (int j = 0; j < count; ++j) ToWallRunFrameB(b[j], port);
      for (int j = 0; j < count; ++j) k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x140be80 state", i);
      k.eq_bytes(c.log[0], c.log[1], "0x140be80 calls", i);
    }

    // 0x140dc10.
    {
      random_engine(r);
      c.has_ability = true;
      put_ptr(c.cache + 0x60, c.ability);
      alignas(8) ToWallRunRequest q;
      random_request(r, q);
      alignas(16) ToWallRunLocal a;
      random_driver(r, a);
      ToWallRunLocal b = a;
      clear_logs();
      c.self[0] = &a, c.self[1] = nullptr;
      o_l_enter(&a, &q);
      c.self[0] = &b;
      ToWallRunLocalOnEnter(b, q, port);
      k.eq_bytes(bytes(b), bytes(a), "0x140dc10 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x140dc10 calls", i);
      k.eq_bytes(c.cam[0], c.cam[1], "0x140dc10 camera", i);
    }

    // 0x140dca0.
    {
      random_engine(r);
      c.has_probe = true;
      put_ptr(c.cache + 0x290, &c.probe);
      random_shared(r, c.proc);
      alignas(16) ToWallRunLocal a;
      random_driver(r, a);
      c.tip = r.chance(10)   ? c.proc.blend
              : r.chance(10) ? c.proc.window
              : r.chance(5)  ? ext(r)
                             : r.uni(0, 1.5f);
      WallRunReentryTm tm;
      tm.dir = ext3(r, unit(r));
      tm.time = r.chance(40) ? r.uni(0, 1) : r.chance(50) ? 0.0f : maybe(r, -r.uni(0, 1));
      std::memcpy(c.tm + 0xb04, &tm.dir, 12);
      std::memcpy(c.tm + 0xb10, &tm.time, 4);
      c.r_7a0 = r.chance(15), c.r_top = r.chance(15), c.r_ledge = r.chance(15), c.r_animwr = r.chance(15);
      c.r_fall = r.chance(50), c.r_req = r.chance(50);
      ToWallRunLocal b = a;
      clear_logs();
      c.self[0] = &a, c.self[1] = nullptr;
      c.tip_self = &c.proc;
      const bool ra = o_ct(&a);
      c.self[0] = &b;
      const bool rb = ToWallRunLocalCheckTransitions(b, port);
      k.eq_u32(rb, ra, "0x140dca0 result", i);
      k.eq_bytes(bytes(b), bytes(a), "0x140dca0 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x140dca0 calls", i);
      const bool open = c.tip >= c.proc.window, done = c.tip > c.proc.blend;
      n_window += open;
      n_exit += open && (c.r_7a0 || c.r_top || c.r_ledge || c.r_animwr);
      n_done += done;
      n_reenter += has_call(kRequest);
      n_fall += has_call(kFall);
    }

    // 0x1414280.
    {
      random_engine(r);
      alignas(16) ToWallRunLocal a;
      random_driver(r, a);
      ToWallRunLocal b = a;
      clear_logs();
      c.self[0] = &a, c.self[1] = nullptr;
      o_l_exit(&a, c.next);
      c.self[0] = &b;
      ToWallRunLocalOnExit(port);
      k.eq_bytes(bytes(b), bytes(a), "0x1414280 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1414280 calls", i);
    }

    // 0x140df10 / 0x140e000 on one or two drivers.
    for (int batch = 0; batch < 2; ++batch) {
      random_engine(r);
      c.has_probe = true;
      put_ptr(c.cache + 0x290, &c.probe);
      const int count = r.chance(70) ? 1 : 2;
      alignas(16) ToWallRunLocal a[2], b[2];
      for (int j = 0; j < count; ++j) {
        random_driver(r, a[j]);
        b[j] = a[j];
      }
      void* arr[3] = {&a[0], count > 1 ? &a[1] : nullptr, nullptr};
      clear_logs();
      c.self[0] = &a[0], c.self[1] = count > 1 ? &a[1] : nullptr;
      (batch ? o_l_batch_b : o_l_batch_a)(arr, count, r.uni(0, 0.05f));
      c.self[0] = &b[0], c.self[1] = count > 1 ? &b[1] : nullptr;
      for (int j = 0; j < count; ++j) (batch ? ToWallRunLocalFrameB : ToWallRunLocalFrame)(b[j], port);
      for (int j = 0; j < count; ++j)
        k.eq_bytes(bytes(b[j]), bytes(a[j]), batch ? "0x140e000 driver" : "0x140df10 driver", i);
      k.eq_bytes(c.log[0], c.log[1], batch ? "0x140e000 calls" : "0x140df10 calls", i);
      n_follow += !batch && c.tis >= 1e-4f && c.probe.valid;
    }
  }
  std::printf("OnEnter clips: %zu distinct:", clips.size());
  for (auto [anim, count] : clips) std::printf(" %08x %d", anim, count);
  std::printf("\nbatch A: turn %d (lift set %d, pushed out %d), move %d\n", n_turn, n_lift, n_push, n_move);
  std::printf("CheckTransitions: window %d (exit %d), done %d, re-entry %d, fall %d; probe followed %d\n", n_window,
              n_exit, n_done, n_reenter, n_fall, n_follow);
  return k.report();
}
