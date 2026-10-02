// Oracle test of TryTopMount and HeroStateWallRunTopMount with its driver (port/wallrun/topmount.cpp): the original
// functions from Spider-Man2.exe with their engine calls patched to stubs, and the port, on random states. Compares
// the whole processor (0x1b8 bytes) and driver (0x150), the request, the results, the mover / camera / TM fields
// written and the call logs.
//   0x11295d0 TryTopMount (0xf508d0, 0x29e1050, 0x29df9b0, 0x1056720, the TM slots +0x600 / +0x300, 0x28a8970,
//     EntityHandle_FromEntity, the request [tm+0x50] vf+0x50, 0x1056b90 stubbed; 0x1434e90, 0x1218770,
//     TransitionData_InitBase, 0x1218970 real)
//   0x1434970 OnEnter (0x12182b0, [cache+0xa8], 0x119e120, 0x28ce180, 0x28b6720, 0x3257000, 0x2af4760, 0x28da300,
//     0x28cc150, 0x28cb150, 0x28ce990, AnimGraph_Request stubbed; BasisFromDirPos, InverseRigid real)
//   0x1434c40 OnExit (0x12183f0, [cache+0xa8] stubbed)
//   0x1435140 and the motion 0x14352b0 through the batch 0x1434cc0 (0x29ba030, the sweep calls, 0x28cc750,
//     0x425ee0, 0x28cbd60, Driver_ActorPosition, MoverStandard_Move stubbed; Mul, Rotate, BasisFromDirPos real),
//     the basis batch 0x1434d30
//   driver 0x1435dd0 OnEnter, 0x1435ea0 CheckTransitions (the TM slots +0x2a8 / +0x70 / +0x68), 0x1436000 OnExit
//     (0x1218fe0, 0x1219040 stubbed)
// Needs the game files. Usage: wallrun_topmount_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>

#include "msm2/wallrun_topmount.h"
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
Mat4 rnd_mat(Rng& r) {
  Mat4 m;
  for (auto& row : m.r) row = {maybe(r, r.uni(-1, 1)), maybe(r, r.uni(-1, 1)), maybe(r, r.uni(-1, 1)), r.uni(-50, 50)};
  return m;
}
// A rigid transform: a basis from a random direction, a random position.
Mat4 rnd_rigid(Rng& r) {
  if (r.chance(5)) return rnd_mat(r);
  return BasisFromDirPos({r.uni(-50, 50), r.uni(0, 40), r.uni(-50, 50)}, ext3(r, unit(r)), {0, 1, 0});
}
Quat rnd_quat(Rng& r) {
  const Vec3 a = unit(r);
  const float h = r.uni(-1.5f, 1.5f), s = std::sin(h);
  Quat q{a.x * s, a.y * s, a.z * s, std::cos(h)};
  if (r.chance(3)) q.w = ext(r);
  return q;
}

enum Call : uint32_t {
  kProbe, kInputFind, kAnalog, kPressed, kOverLedge, kResolve, kHandle, kRequest, kMount, kConsume,
  kLPEnter, kLPExit, kA8Enter, kA8Exit, kProcFlags, kClipFind, kClipDone, kRange, kAnimCtx, kBone, kGraphReset,
  kGraphTag, kAnimReq, kAdvance, kReady, kResult, kHitPos, kQuery, kQuery0, kQueryActor, kSweep, kQueryEnd,
  kLayer, kActorPos, kRootStep, kRoot, kMove, kLPLocalEnter, kLPLocalExit, kGroundJump, kRun, kIdle
};

struct Ctx {
  std::vector<uint8_t> log[2];
  const uint8_t* base = nullptr;
  alignas(16) uint8_t cache[0x300] = {}, actor[0x10] = {}, tm[0xa90] = {}, graph[0xb0] = {}, a8[0x10] = {};
  alignas(16) uint8_t in48[0x60] = {}, input[0x10] = {}, tm50[0xe40] = {}, buttons[0x10] = {}, tracker[0x130] = {};
  alignas(16) uint8_t probe[0x10] = {}, mover[0x780] = {}, camera[0xe0] = {}, clip[0x410] = {}, colsys[0x10] = {};
  alignas(16) uint8_t actor_obj[0x60] = {}, anim_ctx[0x10] = {}, entity[0x10] = {}, entry[0x10] = {};
  alignas(16) wallprobe::ContourResult contour{};
  alignas(16) state::LedgeRef ledge{};
  const void* tm_vt[0xc8] = {};
  const void* tm50_vt[0x20] = {};
  const void* a8_vt[0x20] = {};
  const void* self = nullptr;
  bool has_a8 = true, has_camera = true, has_clip = true, has_actor_m = true, has_input = true, has_entry = true;
  bool r_analog = false, r_pressed = false, r_overledge = false, r_request = false, r_mount = false;
  bool r_ground_jump = false, r_run = false, r_idle = false, ready = false, has_result = false;
  uint32_t sweep_next = 0;
  uint64_t result = 0;
  float lt = 0, range[3] = {};
  Mat4 bone{};
  Vec3 hit{}, actor_pos{}, root_step{};
  launch::RootDelta root[3] = {};
  int n_root = 0;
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
uint32_t probe_id(uint32_t anim) { return anim * 0x9e3779b9u; }
int range_of(uint32_t hash) { return hash == 0x2bb08463u ? 0 : hash == 0xafea2ddeu ? 1 : 2; }
uint64_t handle_of(uint32_t id) { return uint64_t(id) * 0x9e3779b97f4a7c15ull; }
// The request as the original writes it: all but the base's +0x1d..+0x20.
void log_data(int who, const uint8_t* d) { put_bytes(who, d, 0x1d), put_bytes(who, d + 0x21, 0x3c - 0x21); }
const void* actor_arg() { return c.has_actor_m && !c.actor_obj[0x5f] ? c.actor_obj : nullptr; }

struct TryPort final : WallRunTopMountTryCalls {
  const wallprobe::ContourResult& ProbeLedge() override {
    call(0, kProbe);
    return c.contour;
  }
  float TrackerF128() override { return get<float>(c.tracker + 0x128); }
  uint8_t Tm7ff() override { return c.tm[0x7ff]; }
  bool RollAnalog() override {
    if (!c.has_input) return false;
    call(0, kInputFind), val(0, 0x5f911068u);
    if (!c.has_entry) return false;
    call(0, kAnalog), val(0, 0u);
    return c.r_analog;
  }
  bool RollPressed() override {
    call(0, kPressed), val(0, 0x5f911068u), val(0, 0.3f), val(0, 0u), val(0, uint8_t(0));
    return c.r_pressed;
  }
  bool JumpOverLedge(float speed, uint32_t id, float t, uint8_t flag, uint32_t anim) override {
    call(0, kOverLedge), val(0, speed), val(0, id), val(0, t), val(0, flag), val(0, anim);
    return c.r_overledge;
  }
  void LedgeHandle(WallRunTopMountData& d, const wallprobe::ContourResult& k) override {
    call(0, kResolve), val(0, k.id);
    call(0, kHandle);
    const uint64_t h = handle_of(k.id);
    std::memcpy(d.handle, &h, 8);
  }
  bool RequestTopMount(const WallRunTopMountData& d) override {
    call(0, kRequest), log_data(0, reinterpret_cast<const uint8_t*>(&d));
    return c.r_request;
  }
  double Now() override { return get<double>(c.base + 0xc10e6e0); }
  void SetTmA80(double v) override { std::memcpy(c.tm + 0xa80, &v, 8); }
  bool Mount(const WallRunMountData& d) override {
    call(0, kMount), val(0, d.id), val(0, d.side), val(0, d.point), val(0, d.t), val(0, d.flag);
    val(0, uint16_t(1)), val(0, uint8_t(0)), val(0, 0u), val(0, 0u), val(0, 0u), val(0, uint8_t(0));
    return c.r_mount;
  }
  bool TmE38() override { return c.tm50[0xe38]; }
  void ConsumeGrab() override { call(0, kConsume), val(0, 0xd69724b0u), val(0, 0.0f), val(0, 0u), val(0, uint8_t(0)); }
};

void log_clip_find(int who, uint32_t anim) { call(who, kClipFind), val(who, anim), val(who, uint8_t(1)); }

struct Port final : WallRunTopMountCalls {
  void LedgePathOnEnter(WallRunTopMount& p, const WallRunTopMountData& d) override {
    call(0, kLPEnter), log_data(0, reinterpret_cast<const uint8_t*>(&d));
    p.ledge = &c.ledge;
  }
  void LedgePathOnExit() override { call(0, kLPExit); }
  void A8Enter() override { call(0, kA8Enter), val(0, 4u); }
  void A8Exit() override {
    if (c.has_a8) call(0, kA8Exit), val(0, 4u);
  }
  void ProcFlags() override { call(0, kProcFlags), val(0, 1u); }
  const void* ClipFind(uint32_t anim) override {
    log_clip_find(0, anim);
    return c.has_clip && anim == 0x37f21edfu ? c.clip : nullptr;
  }
  void ClipDone() override { call(0, kClipDone), val(0, probe_id(0x37f21edfu)); }
  float ClipLength(const void* clip) override { return get<float>(static_cast<const uint8_t*>(clip) + 0x400); }
  float ConfigRange(const void* clip, uint32_t hash) override {
    call(0, kRange), val(0, uint64_t(static_cast<const uint8_t*>(clip) - c.clip)), val(0, hash);
    return c.range[range_of(hash)];
  }
  Mat4 SampleBone(const void* clip, float t) override {
    call(0, kAnimCtx);
    call(0, kBone), val(0, uint64_t(static_cast<const uint8_t*>(clip) - c.clip)), val(0, uint64_t(actor_arg()));
    val(0, t), val(0, 0xbc899af4u), val(0, uint64_t(c.anim_ctx));
    return c.bone;
  }
  void GraphReset() override { call(0, kGraphReset), val(0, 0u); }
  void GraphTag() override { call(0, kGraphTag), val(0, 0xe2e03384u), val(0, 0x25270fc4u); }
  void AnimRequest(uint32_t anim) override { call(0, kAnimReq), val(0, anim), val(0, 0u), val(0, -1.0f), val(0, 0ull); }
  void Advance(float dt) override { call(0, kAdvance), val(0, 0ull), val(0, dt); }
  bool SweepReady(uint32_t handle) override {
    call(0, kReady), val(0, handle);
    return c.ready;
  }
  uint64_t SweepResult(uint32_t* handle) override {
    call(0, kResult), val(0, *handle);
    *handle = 0xffff;
    return c.has_result ? c.result : 0;
  }
  Vec3 SweepHitPosition(uint64_t result) override {
    call(0, kHitPos), val(0, result), val(0, 0u);
    return c.hit;
  }
  uint32_t Sweep(const Vec3& from, const Vec3& to) override {
    call(0, kQuery), val(0, 6u);
    call(0, kQuery0), val(0, 0u);
    call(0, kQueryActor);
    call(0, kSweep), val(0, uint8_t(0xfe)), val(0, from), val(0, to), val(0, FloatFromBits(0x3e4ccccd));
    val(0, uint8_t(2));
    call(0, kQueryEnd);
    return c.sweep_next;
  }
  float LayerTime() override {
    call(0, kLayer), val(0, 0u);
    return c.lt;
  }
  const Mat4* ActorMatrix() override { return c.has_actor_m ? reinterpret_cast<const Mat4*>(c.actor_obj) : nullptr; }
  Vec3 ActorPosition() override {
    call(0, kActorPos);
    return c.actor_pos;
  }
  Vec3 RootStep() override {
    call(0, kRootStep);
    return c.root_step;
  }
  launch::RootDelta Root(float t0, float t1) override {
    call(0, kRoot), val(0, t0), val(0, t1);
    return c.root[c.n_root++ % 3];
  }
  void MoverRelease() override {
    c.mover[0x77c] &= 0x5f;
    c.mover[0x154] &= 0xfe;
  }
  void Move(const Vec3& step, const Vec3& facing) override {
    call(0, kMove), val(0, step), val(0, facing), val(0, 0u), val(0, uint8_t(0));
  }
};

struct LocalPort final : WallRunTopMountLocalCalls {
  void LedgePathOnEnter(const WallRunTopMountData& d) override {
    call(0, kLPLocalEnter), log_data(0, reinterpret_cast<const uint8_t*>(&d));
  }
  void LedgePathOnExit() override { call(0, kLPLocalExit); }
  void CameraEnter() override {
    c.camera[0xd0] |= 0xa0;
    std::memcpy(c.camera + 0x80, "\1\0\0\0\2\0\0\0", 8);
  }
  void CameraExit() override {
    if (c.has_camera) c.camera[0xd0] &= 0x5f;
  }
  const void* ClipFind(uint32_t anim) override {
    log_clip_find(0, anim);
    return c.has_clip && anim == 0x37f21edfu ? c.clip : nullptr;
  }
  void ClipDone() override { call(0, kClipDone), val(0, probe_id(0x37f21edfu)); }
  float ConfigRange(const void* clip, uint32_t hash) override {
    call(0, kRange), val(0, uint64_t(static_cast<const uint8_t*>(clip) - c.clip)), val(0, hash);
    return c.range[range_of(hash)];
  }
  float LayerTime() override {
    call(0, kLayer), val(0, 0u);
    return c.lt;
  }
  bool LayerPlaying() override { return (c.graph[0xa0] & 1) && !(c.graph[0xa8] & 1); }
  bool GroundJump() override {
    call(0, kGroundJump), val(0, 0u), val(0, 0u), val(0, 0u), val(0, 0ull), val(0, FloatFromBits(0x3e4ccccd));
    return c.r_ground_jump;
  }
  bool Run() override {
    call(0, kRun), val(0, 1u), val(0, 0u), val(0, 0u), val(0, uint8_t(0)), val(0, 0xccf0abb4u), val(0, 0xbc424c14u);
    val(0, 0x6c5e4010u), val(0, 0.0f), val(0, uint8_t(0)), val(0, 0u), val(0, 0.0f);
    return c.r_run;
  }
  bool Idle() override {
    call(0, kIdle), val(0, uint8_t(1)), val(0, 0u), val(0, 0u), val(0, uint8_t(1)), val(0, 0xffffffffu), val(0, 0ull);
    val(0, 1.0f), val(0, uint32_t(0)), val(0, 0.0f), val(0, uint8_t(0));
    return c.r_idle;
  }
};

// TryTopMount stubs.
MSABI const wallprobe::ContourResult* s_probe(const void* w) {
  need(w == c.probe);
  call(1, kProbe);
  return &c.contour;
}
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
MSABI bool s_overledge(const void* tm, float speed, uint32_t id, float t, uint64_t flag, uint64_t anim) {
  need(tm == c.tm);
  call(1, kOverLedge), val(1, speed), val(1, id), val(1, t), val(1, uint8_t(flag)), val(1, uint32_t(anim));
  return c.r_overledge;
}
MSABI const void* s_resolve(const uint32_t* h) {
  need(h == &c.contour.id);
  call(1, kResolve), val(1, *h);
  return c.entity + (*h & 7);
}
MSABI uint64_t* s_handle(uint64_t* out, const uint8_t* e) {
  call(1, kHandle);
  need(e >= c.entity && e < c.entity + 8 && uint32_t(e - c.entity) == (c.contour.id & 7));
  *out = handle_of(c.contour.id);
  return out;
}
MSABI bool s_request(const void* o, const uint8_t* cls, const uint8_t* d) {
  need(o == c.tm50 && cls == c.base + 0xb25fac0);
  call(1, kRequest), log_data(1, d);
  return c.r_request;
}
MSABI bool s_mount(const void* tm, const uint8_t* d, uint32_t a, uint32_t b, uint64_t e) {
  need(tm == c.tm);
  call(1, kMount), val(1, get<uint32_t>(d)), put_bytes(1, d + 4, 0x18), val(1, get<float>(d + 0x28)), val(1, d[0x3c]);
  val(1, get<uint16_t>(d + 0x44)), val(1, d[0x46]), val(1, get<uint32_t>(d + 0x48)), val(1, a), val(1, b);
  val(1, uint8_t(e));
  return c.r_mount;
}
MSABI void s_consume(const void* bc, uint32_t action, float f, uint32_t a, uint64_t b) {
  need(bc == c.buttons);
  call(1, kConsume), val(1, action), val(1, f), val(1, a), val(1, uint8_t(b));
}
// Processor stubs.
MSABI void s_lp_enter(WallRunTopMount* p, const uint8_t* d) {
  need(p == c.self);
  call(1, kLPEnter), log_data(1, d);
  p->ledge = &c.ledge;
}
MSABI void s_lp_exit(const void* p) {
  need(p == c.self);
  call(1, kLPExit);
}
MSABI void s_a8_enter(const void* o, uint32_t v) {
  need(o == c.a8);
  call(1, kA8Enter), val(1, v);
}
MSABI void s_a8_exit(const void* o, uint32_t v) {
  need(o == c.a8);
  call(1, kA8Exit), val(1, v);
}
MSABI void s_proc_flags(const void* p, uint32_t v) {
  need(p == c.self);
  call(1, kProcFlags), val(1, v);
}
MSABI uint32_t* s_clip_probe(const void* g, uint32_t* out, uint32_t anim, uint8_t one) {
  need(g == c.graph);
  log_clip_find(1, anim);
  need(one == 1);
  *out = probe_id(anim);
  return out;
}
MSABI const void* s_clip_lookup(const uint8_t* reg, uint32_t id) {
  need(reg == c.base + 0xba9da60);
  return c.has_clip && id == probe_id(0x37f21edfu) ? c.clip : nullptr;
}
MSABI void s_clip_done(const void* g, uint32_t id) {
  need(g == c.graph);
  call(1, kClipDone), val(1, id);
}
MSABI float s_range(const void* actor, const uint8_t* clip, uint32_t hash) {
  need(actor == c.actor);
  call(1, kRange), val(1, uint64_t(clip - c.clip)), val(1, hash);
  return c.range[range_of(hash)];
}
MSABI const void* s_anim_ctx() {
  call(1, kAnimCtx);
  return c.anim_ctx;
}
MSABI Mat4* s_bone(const uint8_t* clip, Mat4* out, const void* actor, float t, uint32_t bone, const void* ctx) {
  call(1, kBone), val(1, uint64_t(clip - c.clip)), val(1, uint64_t(actor)), val(1, t), val(1, bone), val(1, uint64_t(ctx));
  *out = c.bone;
  return out;
}
MSABI void s_graph_reset(const void* g, uint32_t z) {
  need(g == c.graph);
  call(1, kGraphReset), val(1, z);
}
MSABI void s_graph_tag(const void* g, uint32_t a, uint32_t b) {
  need(g == c.graph);
  call(1, kGraphTag), val(1, a), val(1, b);
}
MSABI uint32_t* s_anim_req(const void* g, uint32_t* h, uint32_t anim, uint32_t z, float f, uint64_t z2) {
  need(g == c.graph);
  call(1, kAnimReq), val(1, anim), val(1, z), val(1, f), val(1, z2);
  *h = 0;
  return h;
}
MSABI void s_advance(const void* p, const uint8_t* cls, uint64_t z, float dt) {
  need(p == c.self && cls == c.base + 0xb25fac0);
  call(1, kAdvance), val(1, z), val(1, dt);
}
MSABI bool s_ready(const uint32_t* h) {
  need(h == &static_cast<const WallRunTopMount*>(c.self)->sweep);
  call(1, kReady), val(1, *h);
  return c.ready;
}
MSABI uint64_t s_result(uint32_t* h) {
  need(h == &static_cast<const WallRunTopMount*>(c.self)->sweep);
  call(1, kResult), val(1, *h);
  *h = 0xffff;
  return c.has_result ? c.result : 0;
}
MSABI const Vec3* s_hit_pos(uint64_t res, uint32_t z) {
  call(1, kHitPos), val(1, res), val(1, z);
  return &c.hit;
}
MSABI void s_query(uint8_t* q, uint32_t type) {
  call(1, kQuery), val(1, type);
  std::memset(q, 0xff, 0x20);
}
MSABI void s_query0(const void*, uint32_t z) { call(1, kQuery0), val(1, z); }
MSABI void s_query_actor(const void*, const void* actor) {
  need(actor == c.actor);
  call(1, kQueryActor);
}
MSABI uint32_t* s_sweep(const void* sys, uint32_t* out, const uint8_t* q, const Vec3* from, const Vec3* to, float rad,
                        uint64_t kind, const uint8_t* name) {
  need(sys == c.colsys && name == c.base + 0x546df10);
  call(1, kSweep), val(1, q[0x14]), val(1, *from), val(1, *to), val(1, rad), val(1, uint8_t(kind));
  *out = c.sweep_next;
  return out;
}
MSABI void s_query_end(const void*) { call(1, kQueryEnd); }
MSABI float s_layer(const void* g, uint32_t z) {
  need(g == c.graph);
  call(1, kLayer), val(1, z);
  return c.lt;
}
MSABI const Vec3* s_actor_pos(const void* p) {
  need(p == c.self);
  call(1, kActorPos);
  return &c.actor_pos;
}
MSABI uint8_t* s_root_step(const void* g, uint8_t* out) {
  need(g == c.graph);
  call(1, kRootStep);
  std::memcpy(out + 0x14, &c.root_step, sizeof c.root_step);
  return out;
}
MSABI uint8_t* s_root(const void* g, uint8_t* out, float t0, float t1) {
  need(g == c.graph);
  call(1, kRoot), val(1, t0), val(1, t1);
  std::memcpy(out + 4, &c.root[c.n_root++ % 3], sizeof(launch::RootDelta));
  return out;
}
MSABI void s_move(const void* mover, const Vec3* step, const Vec3* facing, uint32_t a, uint64_t b) {
  need(mover == c.mover);
  call(1, kMove), val(1, *step), val(1, *facing), val(1, a), val(1, uint8_t(b));
}
// Driver stubs.
MSABI void s_lpl_enter(const void* d, const uint8_t* q) {
  need(d == c.self);
  call(1, kLPLocalEnter), log_data(1, q);
}
MSABI void s_lpl_exit(const void* d) {
  need(d == c.self);
  call(1, kLPLocalExit);
}
MSABI bool s_ground_jump(const void* tm, uint32_t a, uint32_t b, uint32_t d, uint64_t e, float f) {
  need(tm == c.tm);
  call(1, kGroundJump), val(1, a), val(1, b), val(1, d), val(1, e), val(1, f);
  return c.r_ground_jump;
}
MSABI bool s_run(const void* tm, uint32_t a, uint32_t b, uint32_t d, uint64_t e, uint64_t f, uint64_t g, uint64_t h,
                 float i, uint64_t j, uint64_t k, float l) {
  need(tm == c.tm);
  call(1, kRun), val(1, a), val(1, b), val(1, d), val(1, uint8_t(e)), val(1, uint32_t(f)), val(1, uint32_t(g));
  val(1, uint32_t(h)), val(1, i), val(1, uint8_t(j)), val(1, uint32_t(k)), val(1, l);
  return c.r_run;
}
MSABI bool s_idle(const void* tm, uint64_t a, uint32_t b, uint32_t d, uint64_t e, uint64_t f, uint64_t g, float h,
                  uint64_t i, uint64_t j, uint64_t k, uint64_t l, float m, uint64_t n) {
  need(tm == c.tm);
  call(1, kIdle), val(1, uint8_t(a)), val(1, b), val(1, d), val(1, uint8_t(e)), val(1, uint32_t(f)), val(1, g);
  val(1, h), val(1, uint32_t(uint8_t(i) | uint8_t(j) << 8 | uint8_t(k) << 16 | uint8_t(l) << 24)), val(1, m);
  val(1, uint8_t(n));
  return c.r_idle;
}

static const uint8_t kFlags[] = {0, 1, 2, 3, 0x81, 0xfd};

void random_ledge(Rng& r) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof c.ledge]>(c.ledge)) b = uint8_t(r.next());
  c.ledge.point = ext3(r, {r.uni(-50, 50), r.uni(0, 40), r.uni(-50, 50)});
  c.ledge.normal = ext3(r, unit(r));
  if (r.chance(50)) c.ledge.normal = Norm({c.ledge.normal.x, 0.0f, c.ledge.normal.z});
}

void random_proc(Rng& r, WallRunTopMount& p) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof p]>(p)) b = uint8_t(r.next());
  p.actor = uint64_t(c.actor);
  p.cache = uint64_t(c.cache);
  p.time_scale = r.chance(10) ? nan(r) : r.chance(50) ? 1.0f : maybe(r, r.uni(0, 2));
  p.batch_flags = r.chance(80) ? 1 : kFlags[r.next() % 6];
  p.ledge = &c.ledge;
  p.sweep = r.chance(30) ? 0xffff : uint32_t(r.next());
  p.basis = rnd_rigid(r);
  p.ground = ext3(r, {r.uni(-1, 1), r.uni(-1, 2), r.uni(-1, 1)});
  p.ground_done = r.chance(50) ? 0 : 1;
  p.ground_hit = r.chance(60) ? 1 : 0;
  p.bone_inv = rnd_rigid(r);
  p.t_start = r.chance(60) ? FloatFromBits(0x3e19999a) : maybe(r, r.uni(0, 0.4f));
  p.t_end = r.chance(60) ? FloatFromBits(0x3eb33333) : maybe(r, r.uni(0, 1.2f));
  if (r.chance(3)) p.t_end = p.t_start;
}

void random_engine(Rng& r, const WallRunTopMount& p) {
  c.has_a8 = r.chance(80);
  c.has_camera = r.chance(80);
  c.has_clip = r.chance(85);
  c.has_actor_m = r.chance(90);
  c.has_input = r.chance(80);
  c.has_entry = r.chance(70);
  put_ptr(c.cache + 0xa8, c.has_a8 ? c.a8 : nullptr);
  put_ptr(c.cache + 0x108, c.has_camera ? c.camera : nullptr);
  put_ptr(c.in48 + 0x50, c.has_input ? c.input : nullptr);
  const Mat4 am = rnd_rigid(r);
  std::memcpy(c.actor_obj, &am, sizeof am);
  c.actor_obj[0x5f] = r.chance(80) ? 0 : uint8_t(r.next() | 1);
  put_ptr(c.actor, c.has_actor_m ? c.actor_obj : nullptr);
  c.bone = rnd_rigid(r);
  switch (r.next() % 5) {
    case 0: c.lt = near(r, p.t_start); break;
    case 1: c.lt = near(r, p.t_end); break;
    case 2: c.lt = r.chance(30) ? ext(r) : -r.uni(0, 0.1f); break;
    default: c.lt = maybe(r, r.uni(0, 1.2f));
  }
  for (auto& v : c.range) v = r.chance(20) ? -r.uni(0, 1) : maybe(r, r.uni(0, 1.0f));
  const float len = maybe(r, r.uni(0.3f, 1.5f));
  std::memcpy(c.clip + 0x400, &len, 4);
  c.ready = r.chance(50);
  c.has_result = r.chance(70);
  c.result = r.next() | 1;
  c.sweep_next = uint32_t(r.next());
  c.hit = ext3(r, {r.uni(-50, 50), r.uni(0, 40), r.uni(-50, 50)});
  c.actor_pos = r.chance(50) ? Vec3{am.r[3].x, am.r[3].y, am.r[3].z} : ext3(r, {r.uni(-50, 50), r.uni(0, 40), r.uni(-50, 50)});
  c.root_step = ext3(r, {r.uni(-0.3f, 0.3f), r.uni(-0.3f, 0.3f), r.uni(-0.3f, 0.3f)});
  if (r.chance(5)) c.root_step = {0.0f, c.root_step.y, 0.0f};
  if (r.chance(5)) c.root_step.y = r.uni(-1e-3f, 1e-3f);
  for (auto& d : c.root) {
    d.q = rnd_quat(r);
    d.t = ext3(r, {r.uni(-2, 2), r.uni(-1, 3), r.uni(-2, 2)});
    if (r.chance(5)) d.t = {0.0f, d.t.y, 0.0f};
    if (r.chance(5)) d.t.y = r.uni(-1e-3f, 1e-3f);
    if (r.chance(5)) d.t.x = r.uni(-1e-3f, 1e-3f), d.t.z = r.uni(-1e-3f, 1e-3f);
  }
  c.graph[0xa0] = uint8_t(r.next());
  c.graph[0xa8] = uint8_t(r.next());
}

void random_contour(Rng& r) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof c.contour]>(c.contour)) b = uint8_t(r.next());
  c.contour.ok = r.chance(85) ? uint8_t(r.next() | 1) : 0;
  c.contour.x8 = r.chance(50) ? 0 : uint8_t(r.next());
  const float t = maybe(r, r.uni(0, 1));
  std::memcpy(&c.contour.x4, &t, 4);
  c.contour.pos = ext3(r, {r.uni(-50, 50), r.uni(0, 40), r.uni(-50, 50)});
  c.contour.dir = ext3(r, unit(r));
  c.contour.height = r.chance(30) ? near(r, FloatFromBits(0x3f19999a)) : maybe(r, r.uni(0, 3));
  const float f128 = r.chance(30) ? near(r, FloatFromBits(0x3e19999a)) : maybe(r, r.uni(0, 1));
  std::memcpy(c.tracker + 0x128, &f128, 4);
  c.tm[0x7ff] = r.chance(70) ? 0 : uint8_t(r.next());
  c.tm50[0xe38] = r.chance(70) ? 0 : uint8_t(r.next());
  c.r_analog = r.chance(20), c.r_pressed = r.chance(20), c.r_overledge = r.chance(50);
  c.r_request = r.chance(60), c.r_mount = r.chance(50);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_topmount_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0xf508d0, (const void*)&s_probe},          {0x29e1050, (const void*)&s_input_find},
      {0x29df9b0, (const void*)&s_analog},        {0x1056720, (const void*)&s_pressed},
      {0x28a8970, (const void*)&s_resolve},       {0x34d2ea0, (const void*)&s_handle},
      {0x1056b90, (const void*)&s_consume},       {0x12182b0, (const void*)&s_lp_enter},
      {0x12183f0, (const void*)&s_lp_exit},       {0x119e120, (const void*)&s_proc_flags},
      {0x28ce180, (const void*)&s_clip_probe},    {0x28b6720, (const void*)&s_clip_lookup},
      {0x28cc150, (const void*)&s_clip_done},     {0x3257000, (const void*)&s_range},
      {0x2af4760, (const void*)&s_anim_ctx},      {0x28da300, (const void*)&s_bone},
      {0x28cb150, (const void*)&s_graph_reset},   {0x28ce990, (const void*)&s_graph_tag},
      {0x28c7080, (const void*)&s_anim_req},      {0x29ba030, (const void*)&s_advance},
      {0x2beead0, (const void*)&s_ready},         {0x2beea10, (const void*)&s_result},
      {0x2bf1a40, (const void*)&s_hit_pos},       {0x2bcdee0, (const void*)&s_query},
      {0x2bd6cd0, (const void*)&s_query0},        {0x2bd6bc0, (const void*)&s_query_actor},
      {0x2c00900, (const void*)&s_sweep},         {0x2bd6b90, (const void*)&s_query_end},
      {0x28cc750, (const void*)&s_layer},         {0x29ba760, (const void*)&s_actor_pos},
      {0x425ee0, (const void*)&s_root_step},      {0x28cbd60, (const void*)&s_root},
      {0x35145b0, (const void*)&s_move},          {0x1218fe0, (const void*)&s_lpl_enter},
      {0x1219040, (const void*)&s_lpl_exit},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  const Mat4 ident = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  // The identity 0x14a019980 is filled at game start.
  std::memcpy(&o.exe.ref<float>(0xa019980), &ident, sizeof ident);
  const uint32_t req_type = 0x70b0b0e7;
  o.exe.ref<uint32_t>(0xb25fb3c) = req_type;
  o.exe.ref<uint64_t>(0x9f57530) = uint64_t(c.colsys);

  c.tm_vt[0x600 / 8] = (const void*)&s_overledge;
  c.tm_vt[0x300 / 8] = (const void*)&s_mount;
  c.tm_vt[0x2a8 / 8] = (const void*)&s_ground_jump;
  c.tm_vt[0x70 / 8] = (const void*)&s_run;
  c.tm_vt[0x68 / 8] = (const void*)&s_idle;
  put_ptr(c.tm, c.tm_vt);
  put_ptr(c.tm + 0x48, c.in48);
  put_ptr(c.tm + 0x50, c.tm50);
  put_ptr(c.tm + 0x60, c.buttons);
  put_ptr(c.tm + 0x658, c.cache);
  c.tm50_vt[0x50 / 8] = (const void*)&s_request;
  put_ptr(c.tm50, c.tm50_vt);
  c.a8_vt[0x50 / 8] = (const void*)&s_a8_enter;
  c.a8_vt[0x58 / 8] = (const void*)&s_a8_exit;
  put_ptr(c.a8, c.a8_vt);
  put_ptr(c.cache + 0x50, c.graph);
  put_ptr(c.cache + 0xf8, c.mover);
  put_ptr(c.cache + 0x250, c.tracker);
  put_ptr(c.cache + 0x290, c.probe);

  auto o_try = o.fn<MSABI bool (*)(void*, const Vec3*, const Vec3*, float, bool)>(0x11295d0);
  auto o_ctor = o.fn<MSABI void* (*)(void*)>(0x1434e90);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x1434970);
  auto o_exit = o.fn<MSABI void (*)(void*)>(0x1434c40);
  auto o_root_at = o.fn<MSABI Mat4* (*)(void*, Mat4*, float)>(0x1435140);
  auto o_batch = o.fn<MSABI void (*)(void* const*, int, float)>(0x1434cc0);
  auto o_basis = o.fn<MSABI void (*)(void* const*, int)>(0x1434d30);
  auto o_lenter = o.fn<MSABI void (*)(void*, const void*)>(0x1435dd0);
  auto o_ct = o.fn<MSABI bool (*)(void*)>(0x1435ea0);
  auto o_lexit = o.fn<MSABI void (*)(void*)>(0x1436000);

  TryPort tport;
  Port port;
  LocalPort lport;
  int n_over = 0, n_top = 0, n_mount = 0, n_clip = 0, n_sweep = 0, n_hit = 0, n_before = 0, n_during = 0;
  int n_after = 0, n_exit = 0;
  auto has_call = [](Call kc) {
    for (size_t j = 0; j + 4 <= c.log[1].size(); j += 1)
      if (get<uint32_t>(&c.log[1][j]) == kc) return true;
    return false;
  };

  for (int i = 0; i < n; ++i) {
    alignas(16) WallRunTopMount p;
    random_ledge(r);
    random_proc(r, p);
    random_engine(r, p);

    // The request ctor alone: all but the base's +0x1d..+0x20 and the flag +0x3b (0x1218970 writes it).
    {
      alignas(8) uint8_t a[0x3c];
      for (auto& b : a) b = uint8_t(r.next());
      o_ctor(a);
      const WallRunTopMountData b = NewTopMountData(req_type);
      const auto* bb = reinterpret_cast<const uint8_t*>(&b);
      k.eq_bytes(std::span(bb, 0x1d), std::span(a, 0x1d), "0x1434e90 request", i);
      k.eq_bytes(std::span(bb + 0x21, 0x3b - 0x21), std::span(a + 0x21, 0x3b - 0x21), "0x1434e90 request", i);
    }

    // 0x11295d0.
    {
      random_contour(r);
      const Vec3 vel_dir = ext3(r, unit(r));
      const float speed = r.chance(30) ? near(r, 12.0f / std::fabs(vel_dir.y)) : maybe(r, r.uni(0, 30));
      const bool low = r.chance(20);
      const double now = r.uni(0, 1000);
      std::memcpy(&o.exe.ref<uint8_t>(0xc10e6e0), &now, 8);
      const uint64_t a80 = r.next();
      std::memcpy(c.tm + 0xa80, &a80, 8);
      clear_logs();
      const Vec3 normal = unit(r);
      const bool ra = o_try(c.tm, &normal, &vel_dir, speed, low);
      const uint64_t a80_a = get<uint64_t>(c.tm + 0xa80);
      std::memcpy(c.tm + 0xa80, &a80, 8);
      const bool rb = TryTopMount(vel_dir, speed, low, req_type, tport);
      k.eq_u32(rb, ra, "0x11295d0 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x11295d0 calls", i);
      k.eq_bytes(bytes(get<uint64_t>(c.tm + 0xa80)), bytes(a80_a), "0x11295d0 tm +0xa80", i);
      n_over += has_call(kOverLedge), n_top += has_call(kRequest), n_mount += has_call(kMount);
    }

    // 0x1434970 on a request from random bytes (the a8 object is not null-checked there).
    {
      alignas(8) WallRunTopMountData q;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) b = uint8_t(r.next());
      alignas(16) WallRunTopMount a = p, b = p;
      put_ptr(c.cache + 0xa8, c.a8);
      clear_logs();
      c.self = &a;
      o_enter(&a, &q);
      c.self = &b;
      TopMountOnEnter(b, q, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1434970 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1434970 calls", i);
      put_ptr(c.cache + 0xa8, c.has_a8 ? c.a8 : nullptr);
      n_clip += has_call(kBone);
      if (r.chance(50)) p = a;
    }

    // 0x1435140 alone.
    {
      const float t = r.chance(50) ? c.lt : maybe(r, r.uni(0, 1.2f));
      alignas(16) Mat4 out_a;
      clear_logs();
      c.self = &p;
      o_root_at(&p, &out_a, t);
      c.n_root = 0;
      const Mat4 out_b = TopMountRootAt(p, t, port);
      k.eq_bytes(bytes(out_b), bytes(out_a), "0x1435140 basis", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1435140 calls", i);
    }

    // The basis batch, then the motion batch, over three copies with their own flags and time scales.
    {
      alignas(16) WallRunTopMount a[3], b[3];
      void* ap[3] = {};
      const float dt = r.chance(5) ? nan(r) : r.chance(3) ? ext(r) : r.uni(0, 0.05f);
      for (int j = 0; j < 3; ++j) {
        a[j] = p;
        if (j) {
          a[j].time_scale = r.chance(50) ? 1.0f : r.uni(0, 2);
          a[j].batch_flags = r.chance(70) ? 1 : kFlags[r.next() % 6];
        }
        b[j] = a[j];
        ap[j] = &a[j];
      }
      if (r.chance(30)) random_ledge(r);
      o_basis(ap, 3);
      for (int j = 0; j < 3; ++j) TopMountBasisUpdate(b[j]);
      for (int j = 0; j < 3; ++j) k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x1434d30 processor", i);
      if (r.chance(5)) {
        const Mat4 m = Mul(a[0].bone_inv, a[0].basis);
        std::memcpy(c.actor_obj + 0x30, &m.r[3].x, 4), std::memcpy(c.actor_obj + 0x38, &m.r[3].z, 4);
      }
      const uint32_t m154 = uint32_t(r.next()), m77c = uint32_t(r.next());
      uint8_t mover_a[2][4];
      for (int j = 0; j < 3; ++j) {
        std::memcpy(c.mover + 0x154, &m154, 4), std::memcpy(c.mover + 0x77c, &m77c, 4);
        clear_logs();
        c.self = &a[j];
        o_batch(&ap[j], 1, dt);
        std::memcpy(mover_a[0], c.mover + 0x154, 4), std::memcpy(mover_a[1], c.mover + 0x77c, 4);
        std::memcpy(c.mover + 0x154, &m154, 4), std::memcpy(c.mover + 0x77c, &m77c, 4);
        c.n_root = 0;
        c.self = &b[j];
        TopMountUpdate(b[j], dt, port);
        k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x1434cc0 processor", i);
        k.eq_bytes(c.log[0], c.log[1], "0x1434cc0 calls", i);
        k.eq_bytes(std::span(c.mover + 0x154, 4), std::span(mover_a[0], 4), "0x14352b0 mover +0x154", i);
        k.eq_bytes(std::span(c.mover + 0x77c, 4), std::span(mover_a[1], 4), "0x14352b0 mover +0x77c", i);
        if (j || !has_call(kMove)) continue;
        n_sweep += has_call(kSweep), n_hit += has_call(kHitPos);
        const bool before = !(c.lt >= p.t_start), after = !before && c.lt > p.t_end;
        n_before += before, n_after += after, n_during += !before && !after;
      }
      p = a[0];
    }

    // The driver: OnEnter, CheckTransitions, OnExit.
    {
      alignas(16) WallRunTopMountLocal d;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof d]>(d)) b = uint8_t(r.next());
      d.actor = uint64_t(c.actor);
      d.tm = uint64_t(c.tm);
      d.cache = uint64_t(c.cache);
      alignas(8) WallRunTopMountData q;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) b = uint8_t(r.next());
      uint8_t cam[0xe0];
      for (auto& b : cam) b = uint8_t(r.next());
      put_ptr(c.cache + 0x108, c.camera);
      std::memcpy(c.camera, cam, sizeof cam);
      alignas(16) WallRunTopMountLocal a = d, b = d;
      clear_logs();
      c.self = &a;
      o_lenter(&a, &q);
      uint8_t cam_a[0xe0];
      std::memcpy(cam_a, c.camera, sizeof cam_a);
      std::memcpy(c.camera, cam, sizeof cam);
      c.self = &b;
      TopMountLocalOnEnter(b, q, lport);
      k.eq_bytes(bytes(b), bytes(a), "0x1435dd0 driver", i);
      k.eq_bytes(std::span(c.camera, 0xe0), std::span(cam_a, 0xe0), "0x1435dd0 camera", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1435dd0 calls", i);
      if (r.chance(50)) d = a;
      if (r.chance(30)) d.anim_end = near(r, c.lt);

      c.r_ground_jump = r.chance(30), c.r_run = r.chance(50), c.r_idle = r.chance(50);
      clear_logs();
      c.self = &d;
      const bool ra = o_ct(&d);
      const bool rb = TopMountCheckTransitions(d, lport);
      k.eq_u32(rb, ra, "0x1435ea0 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1435ea0 calls", i);
      n_exit += ra;

      a = d, b = d;
      put_ptr(c.cache + 0x108, c.has_camera ? c.camera : nullptr);
      std::memcpy(c.camera, cam, sizeof cam);
      clear_logs();
      c.self = &a;
      o_lexit(&a);
      std::memcpy(cam_a, c.camera, sizeof cam_a);
      std::memcpy(c.camera, cam, sizeof cam);
      c.self = &b;
      TopMountLocalOnExit(b, lport);
      k.eq_bytes(bytes(b), bytes(a), "0x1436000 driver", i);
      k.eq_bytes(std::span(c.camera, 0xe0), std::span(cam_a, 0xe0), "0x1436000 camera", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1436000 calls", i);
    }

    // 0x1434c40.
    {
      alignas(16) WallRunTopMount a = p, b = p;
      clear_logs();
      c.self = &a;
      o_exit(&a);
      c.self = &b;
      TopMountOnExit(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1434c40 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1434c40 calls", i);
    }
  }
  std::fprintf(stderr,
               "%d cases: %d jumps over the ledge, %d top mounts, %d mounts, %d bone samples, %d sweeps, %d hits, "
               "motions %d before / %d during / %d after the clip window, %d driver exits\n",
               n, n_over, n_top, n_mount, n_clip, n_sweep, n_hit, n_before, n_during, n_after, n_exit);
  return k.report();
}
