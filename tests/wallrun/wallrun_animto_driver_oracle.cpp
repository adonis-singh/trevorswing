// Oracle test of HeroStateWallRunAnimToWallRunLocal (port/wallrun/animto.cpp): the original functions from
// Spider-Man2.exe with their engine calls patched to stubs, and the port, on random states. Compares the whole
// driver (0x330 bytes), the camera manager's bytes and the call logs.
//   0x1412fc0 OnEnter (base 0x1414180, 0x3678b70, vf19 0x142d490 with 0x14142d0, vf20 0x1414470, vf28 0x142e070,
//     0xf74590 / 0xf745a0 real; input, stick, ability lock, 0x34d2e50, 0x28a8970, EntityHandle_Resolve 0x34d2d20,
//     the component, 0xf55f30, 0xf1ec40, 0x1061090 and 0x29b9ef0 stubbed)
//   0x1413030 CheckTransitions (0x14133a0, vf26 0x142d460 with the processor's vf21 0x142ad30, vf22 0x1414610 and
//     its ctors, 0x142b900 real; 0x28cb900, 0x119f3f0, 0x29bd7b0, 0x29ba760, the request calls and tm +0x2c0
//     stubbed)
//   0x142d3b0 OnExit (base 0x1414280, 0xf74590, 0xf73960 real; 0x119f330, the ability calls, 0xf20c50 stubbed)
//   0x14132c0 batch B
//   vf27 0x142d640 camera (0x142ad30, 0x142b850 and the curve queries 0x310ec80 / 0x3108c00 / 0x310f440 real on
//     random curves; 0x2cf5d60, 0x2ce58f0, 0x2cf5f70, 0x29e86d0, 0x28cc1a0, 0x29ba760, 0x1061090 and 0x105f0e0
//     stubbed)
// Needs the game files. Usage: wallrun_animto_driver_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>

#include "../zip/perch_curve.h"
#include "msm2/wallrun_animto.h"
#include "msm2/wallrun_base.h"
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
const Mat4 kIdent = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
const char kCurveName[] = "void __cdecl Hero::HeroStateWallRunScaledAnimToPointLocal::UpdateCameraMotion(float)";

enum Call : uint32_t {
  kTis, kStick, kLock, kUnlock, kResolve, kEntity, kProbeSet, kC2d8Enter, kC2d8Exit, kBaseExit, kRequest, kRef,
  kComp, kCamApply, kCamPitch, kRegister, kNearEnd, kRemote, kProcById, kPos, kJump, kCurveFind, kCurveNew,
  kCurveGet, kCurveBuild, kLayer
};

struct Ctx {
  std::vector<uint8_t> log[2];
  const void* self = nullptr;
  const uint8_t* base = nullptr;
  alignas(16) uint8_t cache[0x300] = {}, actor[0x90] = {}, tm[0xb20] = {}, graph[0x10] = {}, pcomp[0x20] = {};
  alignas(16) uint8_t cam[2][0xf00] = {}, ability[0x10] = {}, a0[0x60] = {}, input[0x10] = {}, entry[0x10] = {},
                      c2d8[0x10] = {}, went[0x10] = {}, tent[0x10] = {}, layer[0x410] = {};
  alignas(16) float xform[0x20] = {}, txform[0x20] = {};
  alignas(16) WallRunProbe probe{};
  alignas(16) WallRunAnimTo proc{};
  perchtest::Rng pg;
  perchtest::TestCurve curve;
  const void* tm_vt[0x60] = {};
  const void* drv_vt[0x20] = {};
  const void* proc_vt[0x20] = {};
  const void* ability_vt[0x20] = {};
  uint32_t wall_h = 0, handle = 0, proc_id = 0, new_h = 0;
  uint64_t target_ref = 0, next = 0;
  bool has_went = false, has_xform = false, has_tent = false, has_txform = false;
  bool has_input = false, has_entry = false, held = false, has_probe = false, has_2d8 = false, has_ability = false;
  bool has_cam = true, live = false, has_curve = false, has_layer = false;
  bool r_near = false, r_req = false, r_jump = false;
  Vec3 stick{}, pos{};
  float tis = 0, stick_mag = 0;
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
}
uint8_t* cam_of(int who) { return c.has_cam ? c.cam[who] : nullptr; }

void log_request(int who, const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& vel, float speed,
                 float min_speed, uint32_t anim, float f1f8, float timer, const uint8_t* b6x) {
  call(who, kRequest), val(who, point), val(who, normal), val(who, handle), val(who, vel), val(who, speed);
  val(who, min_speed), val(who, anim), val(who, f1f8), val(who, timer);
  put_bytes(who, b6x, 0x9);
}
bool xform_of(bool has, const float* x, Mat4* m, Vec3* s) {
  if (!has) return false;
  std::memcpy(m, x, sizeof *m);
  std::memcpy(s, x + 0x1c, sizeof *s);
  return true;
}

// The camera internals the port reaches through the exe.
MSABI void (*e_cam_flag)(void*, uint8_t);
MSABI void (*e_cam_dist)(void*, float);
MSABI void (*e_cam_reset)(void*);

struct Port final : WallRunAnimToLocalCalls {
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
  uint32_t ResolveHandle(uint64_t ref) override {
    call(0, kResolve), val(0, ref);
    return c.handle;
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* s) override {
    call(0, kEntity), val(0, handle);
    return xform_of(handle == c.wall_h && c.has_went && c.has_xform, c.xform, m, s);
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
  bool RefTransform(uint64_t ref, Mat4* m, Vec3* s) override {
    call(0, kRef), val(0, ref);
    return xform_of(ref == c.target_ref && c.has_tent && c.has_txform, c.txform, m, s);
  }
  uint32_t ProcessorId() override {
    call(0, kComp);
    return c.proc_id;
  }
  void CameraEnter() override {
    c.cam[0][0xd0] |= 0xa0;
    e_cam_flag(c.cam[0] + 0xc98, 0);
    e_cam_dist(c.cam[0] + 0xc98, 40.0f);
  }
  Vec3 CameraPosition() override { return get<Vec3>(c.cam[0] + 0x1f0); }
  Vec3 CameraPivot() override { return get<Vec3>(c.cam[0] + 0x130); }
  void CameraFollow(const Vec3& p) override {
    const uint32_t three = 3, two = 2;
    std::memcpy(c.cam[0] + 0x80, &three, 4);
    std::memcpy(c.cam[0] + 0x84, &two, 4);
    call(0, kCamApply), val(0, 0u), val(0, p), val(0, 0x18u);
  }
  void CameraHold() override {
    const uint32_t one = 1, two = 2;
    std::memcpy(c.cam[0] + 0x80, &one, 4);
    std::memcpy(c.cam[0] + 0x84, &two, 4);
  }
  void RegisterEvent() override {
    call(0, kRegister), val(0, uint64_t(c.base + 0x142e150)), val(0, 0ull), val(0, 0u);
    val(0, ts::Oracle::get().exe.ref<uint64_t>(0xba5b4d0)), val(0, 0ull), val(0, 0x10101u);
  }
  void CameraBack(const Vec3& back) override {
    const uint16_t one = 1;
    std::memcpy(c.cam[0] + 0x13c, &back, 12);
    std::memcpy(c.cam[0] + 0x148, &one, 2);
  }
  void CameraExit() override {
    if (!c.has_cam) return;
    c.cam[0][0xd0] &= 0x5f;
    e_cam_flag(c.cam[0] + 0xc98, 1);
    e_cam_reset(c.cam[0] + 0xc98);
    std::memset(c.cam[0] + 0x13c, 0, 12);
  }
  bool AnimNearEnd(float t) override {
    call(0, kNearEnd), val(0, t), val(0, 0u);
    return c.r_near;
  }
  const WallRunAnimTo& Remote() override {
    call(0, kRemote);
    return c.proc;
  }
  const WallRunAnimTo& ProcessorById(uint32_t id) override {
    call(0, kProcById), val(0, id);
    return c.proc;
  }
  Vec3 Position() override {
    call(0, kPos);
    return c.pos;
  }
  bool TryJump(const Vec3& vel_dir, const Vec3& normal, bool a, bool b) override {
    call(0, kJump), val(0, vel_dir), val(0, normal), val(0, uint8_t(a)), val(0, uint8_t(b));
    return c.r_jump;
  }
  bool CameraCurveLive(uint32_t h) override {
    call(0, kCurveFind), val(0, h), val(0, h & 0xffffffu);
    return c.live;
  }
  uint32_t CameraCurveNew(const Vec3* pts, uint32_t n) override {
    call(0, kCurveNew);
    call(0, kCurveGet), val(0, c.new_h);
    call(0, kCurveBuild), val(0, uint8_t(c.has_curve)), val(0, n), put_bytes(0, pts, 12 * n), val(0, 0u);
    return c.new_h;
  }
  const ledge::CurveXform* CameraCurve(uint32_t h) override {
    call(0, kCurveGet), val(0, h);
    return c.has_curve ? &c.curve.o.x : nullptr;
  }
  bool ClipLayer(uint32_t anim, float* length, float* phase) override {
    call(0, kLayer), val(0, anim);
    if (!c.has_layer) return false;
    *length = get<float>(c.layer + 0x400);
    *phase = get<float>(c.layer + 0x3f4);
    return true;
  }
  void CameraMove(const Vec3& pos) override {
    call(0, kCamApply), val(0, 0u), val(0, pos), val(0, 0u);
    call(0, kCamPitch), val(0, -1.0f), val(0, 0u);
  }
};

// Base stubs.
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
MSABI uint32_t* s_resolve(const uint64_t* ref, uint32_t* out) {
  call(1, kResolve), val(1, *ref);
  *out = c.handle;
  return out;
}
MSABI void* s_entity(const uint32_t* h) {
  call(1, kEntity), val(1, *h);
  return *h == c.wall_h && c.has_went ? c.went : nullptr;
}
MSABI void* s_ref(const uint64_t* ref) {
  call(1, kRef), val(1, *ref);
  return *ref == c.target_ref && c.has_tent ? c.tent : nullptr;
}
const uint8_t* comp_at(const uint8_t* a) { return a + (get<uint16_t>(a + 0x88) ? 0x80 : 0x58); }
MSABI const void* s_comp(const uint8_t* at, const uint8_t* cls) {
  need(at == comp_at(c.actor) && cls == c.base + 0xb25f0c0);
  call(1, kComp);
  return c.pcomp;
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

// Driver stubs.
MSABI void s_cam_apply(void* cam, uint32_t z, const Vec3* p, uint32_t mode) {
  need(cam == c.cam[1]);
  call(1, kCamApply), val(1, z), val(1, *p), val(1, mode);
}
MSABI void s_cam_pitch(void* cam, float f, uint32_t z) {
  need(cam == c.cam[1]);
  call(1, kCamPitch), val(1, f), val(1, z);
}
// The descriptor's +0x14 is a stack dword the exe never writes.
MSABI void s_register(const void* self, const uint8_t* desc) {
  need(self == c.self);
  call(1, kRegister), put_bytes(1, desc, 0x10), put_bytes(1, desc + 0x10, 4), put_bytes(1, desc + 0x18, 0x14);
}
MSABI bool s_near_end(const void* graph, float t, uint32_t z) {
  need(graph == c.graph);
  call(1, kNearEnd), val(1, t), val(1, z);
  return c.r_near;
}
MSABI const void* s_remote(const void* self) {
  need(self == c.self);
  call(1, kRemote);
  return &c.proc;
}
MSABI const void* s_proc_by_id(const uint32_t* id) {
  call(1, kProcById), val(1, *id);
  return &c.proc;
}
MSABI const Vec3* s_pos(const void* self) {
  need(self == c.self);
  call(1, kPos);
  return &c.pos;
}
MSABI bool s_jump(const void* tm, const Vec3* v, const Vec3* n, uint8_t a, uint8_t b) {
  need(tm == c.tm);
  call(1, kJump), val(1, *v), val(1, *n), val(1, a), val(1, b);
  return c.r_jump;
}
MSABI const void* s_curve_find(const uint32_t* h, uint32_t id) {
  call(1, kCurveFind), val(1, *h), val(1, id);
  return c.live ? c.graph : nullptr;
}
MSABI uint32_t* s_curve_new(const void* mgr, uint32_t* out, uint32_t z) {
  need(mgr == c.base + 0xc0bd340 && z == 0);
  call(1, kCurveNew);
  *out = c.new_h;
  return out;
}
MSABI const void* s_curve_get(const uint32_t* h) {
  call(1, kCurveGet), val(1, *h);
  return c.has_curve ? &c.curve.o.x : nullptr;
}
MSABI void s_curve_build(const void* obj, const Vec3* pts, uint32_t n, uint32_t z, const char* name) {
  need(std::strcmp(name, kCurveName) == 0 && obj == (c.has_curve ? &c.curve.o.x : nullptr));
  call(1, kCurveBuild), val(1, uint8_t(obj != nullptr)), val(1, n), put_bytes(1, pts, 12 * n), val(1, z);
}
MSABI const void* s_layer(const void* graph, uint32_t anim) {
  need(graph == c.graph);
  call(1, kLayer), val(1, anim);
  return c.has_layer ? c.layer : nullptr;
}

// Engine objects of the base OnEnter / OnExit and the camera manager.
void random_engine(Rng& r) {
  c.has_input = r.chance(90), c.has_entry = r.chance(90), c.held = r.chance(50);
  put_ptr(c.a0 + 0x50, c.has_input ? c.input : nullptr);
  c.stick = ext3(r, unit(r));
  c.stick_mag = maybe(r, r.uni(0, 1));
  c.has_probe = r.chance(80), c.has_2d8 = r.chance(60), c.has_ability = r.chance(80);
  put_ptr(c.cache + 0x290, c.has_probe ? &c.probe : nullptr);
  put_ptr(c.cache + 0x2d8, c.has_2d8 ? c.c2d8 : nullptr);
  put_ptr(c.cache + 0x60, c.has_ability ? c.ability : nullptr);
  for (auto& b : c.cam[1]) b = uint8_t(r.next());
  for (int j = 0; j < 3; ++j) {
    const float p = maybe(r, r.uni(-200, 200)), q = maybe(r, r.uni(-200, 200));
    std::memcpy(c.cam[1] + 0x1f0 + 4 * j, &p, 4);
    std::memcpy(c.cam[1] + 0x130 + 4 * j, &q, 4);
  }
  std::memcpy(c.cam[0], c.cam[1], sizeof c.cam[0]);
}
void restore_engine() {
  put_ptr(c.cache + 0x290, &c.probe);
  put_ptr(c.cache + 0x60, c.ability);
  c.has_cam = true;
  put_ptr(c.cache + 0x108, c.cam[1]);
}

// The wall and target entities, the actor, the processor component.
void random_world(Rng& r) {
  c.has_went = r.chance(85), c.has_xform = r.chance(90);
  const Mat4 m = rot(r);
  std::memcpy(c.xform, &m, sizeof m);
  for (int j = 0; j < 3; ++j) c.xform[0x1c + j] = r.chance(5) ? ext(r) : r.uni(0.2f, 3.0f);
  put_ptr(c.went, c.has_xform ? c.xform : nullptr);
  c.handle = r.chance(80) ? c.wall_h : uint32_t(r.next());
  c.has_tent = r.chance(85), c.has_txform = r.chance(90);
  const Mat4 t = rot(r);
  std::memcpy(c.txform, &t, sizeof t);
  for (int j = 0; j < 3; ++j) c.txform[0x1c + j] = r.chance(5) ? ext(r) : r.uni(0.2f, 3.0f);
  put_ptr(c.tent, c.has_txform ? c.txform : nullptr);
  c.target_ref = r.next();
  const uint16_t sel = r.chance(50) ? 0 : uint16_t(r.next());
  std::memcpy(c.actor + 0x88, &sel, 2);
  c.proc_id = uint32_t(r.next());
  std::memcpy(c.pcomp + 0x1c, &c.proc_id, 4);
  c.tis = r.chance(5) ? nan(r) : r.uni(0, 0.5f);
}

// The processor's basis inputs, end and done.
void random_proc(Rng& r) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof c.proc]>(c.proc)) b = uint8_t(r.next());
  put_ptr(reinterpret_cast<uint8_t*>(&c.proc), c.proc_vt);
  WallRunAnimTo& p = c.proc;
  p.target = ext3(r, {r.uni(-50, 50), r.uni(-5, 50), r.uni(-50, 50)});
  p.dir = ext3(r, unit(r));
  if (r.chance(5)) p.dir = {0, r.chance(50) ? 1.0f : -1.0f, 0};
  p.end = r.chance(10) ? near(r, 0.0001f) : r.chance(5) ? -r.uni(0, 1e-4f) : maybe(r, r.uni(0, 2));
  p.done = uint8_t(r.chance(50) ? 0 : r.chance(80) ? 1 : r.next());
}

void random_driver(Rng& r, WallRunAnimToLocal& d) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof d]>(d)) b = uint8_t(r.next());
  put_ptr(reinterpret_cast<uint8_t*>(&d), c.drv_vt);
  d.actor = uint64_t(c.actor);
  d.tm = uint64_t(c.tm);
  d.cache = uint64_t(c.cache);
  d.wall_handle = r.chance(85) ? c.wall_h : uint32_t(r.next());
  d.to_world = r.chance(15) ? kIdent : rot(r);
  d.to_local = r.chance(80) ? Inverse(d.to_world) : rot(r);
  d.proc_id = r.chance(90) ? c.proc_id : uint32_t(r.next());
  d.target_ref = r.chance(85) ? c.target_ref : r.next();
  d.target_m = r.chance(10) ? kIdent : rot(r);
  d.target_inv = r.chance(80) ? Inverse(d.target_m) : rot(r);
  d.l_target = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
  d.l_dir = ext3(r, unit(r));
  d.l_normal = ext3(r, unit(r));
  d.normal = ext3(r, unit(r));
  d.l_cam = ext3(r, unit(r) * r.uni(0, 5));
  d.cam = ext3(r, {r.uni(-50, 50), r.uni(-5, 50), r.uni(-50, 50)});
  d.keep_height = uint8_t(r.chance(60) ? 0 : r.next());
  d.anim = uint32_t(r.next());
  d.anim2 = r.chance(30) ? d.anim : r.chance(30) ? 0 : uint32_t(r.next());
  d.l_ray_n = ext3(r, unit(r));
  d.l_ray_vel = ext3(r, unit(r));
  d.speed = r.chance(20) ? 0.0f : r.chance(10) ? -0.0f : maybe(r, r.uni(-1, 10));
  d.time_scale = r.chance(g_storm ? 40 : 0) ? nan(r) : r.chance(50) ? 1.0f : r.uni(0, 2);
  static const uint8_t kFlags[] = {0, 1, 2, 3, 0x81, 0xfd};
  d.batch_flags = r.chance(80) ? 1 : kFlags[r.next() % 6];
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_animto_driver_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x3673d70, (const void*)&s_tis},          {0x29e1050, (const void*)&s_input_entry},
      {0x29df9b0, (const void*)&s_analog_above}, {0x144e060, (const void*)&s_stick},
      {0x34d2e50, (const void*)&s_resolve},      {0x28a8970, (const void*)&s_entity},
      {0x34d2d20, (const void*)&s_ref},          {0x29bd860, (const void*)&s_comp},
      {0x29bea20, (const void*)&s_comp},         {0xf55f30, (const void*)&s_probe_set},
      {0xf1ec40, (const void*)&s_2d8_enter},     {0xf20c50, (const void*)&s_2d8_exit},
      {0x119f330, (const void*)&s_base_exit},    {0x14140a0, (const void*)&s_setpn},
      {0x14206e0, (const void*)&s_setvel},       {0x119fac0, (const void*)&s_request},
      {0x1061090, (const void*)&s_cam_apply},    {0x105f0e0, (const void*)&s_cam_pitch},
      {0x29b9ef0, (const void*)&s_register},     {0x28cb900, (const void*)&s_near_end},
      {0x119f3f0, (const void*)&s_remote},       {0x29bd7b0, (const void*)&s_proc_by_id},
      {0x29ba760, (const void*)&s_pos},          {0x2cf5d60, (const void*)&s_curve_find},
      {0x2ce58f0, (const void*)&s_curve_new},    {0x2cf5f70, (const void*)&s_curve_get},
      {0x29e86d0, (const void*)&s_curve_build},  {0x28cc1a0, (const void*)&s_layer},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  // The identity 0x14a019980 is filled at game start.
  std::memcpy(&o.exe.ref<float>(0xa019980), &kIdent, sizeof kIdent);
  e_cam_flag = o.fn<MSABI void (*)(void*, uint8_t)>(0xf74590);
  e_cam_dist = o.fn<MSABI void (*)(void*, float)>(0xf745a0);
  e_cam_reset = o.fn<MSABI void (*)(void*)>(0xf73960);

  c.tm_vt[0x2c0 / 8] = (const void*)&s_jump;
  put_ptr(c.tm, c.tm_vt);
  c.drv_vt[0x98 / 8] = c.base + 0x142d490;
  c.drv_vt[0xa0 / 8] = c.base + 0x1414470;
  c.drv_vt[0xb0 / 8] = c.base + 0x1414610;
  c.drv_vt[0xd0 / 8] = c.base + 0x142d460;
  c.drv_vt[0xd8 / 8] = c.base + 0x142d640;
  c.drv_vt[0xe0 / 8] = c.base + 0x142e070;
  c.proc_vt[0xa8 / 8] = c.base + 0x142ad30;
  c.ability_vt[0x50 / 8] = (const void*)&s_lock;
  c.ability_vt[0x58 / 8] = (const void*)&s_unlock;
  put_ptr(c.ability, c.ability_vt);
  put_ptr(c.cache + 0x50, c.graph);
  put_ptr(c.cache + 0x60, c.ability);
  put_ptr(c.cache + 0xa0, c.a0);
  put_ptr(c.cache + 0x108, c.cam[1]);
  put_ptr(c.cache + 0x290, &c.probe);
  c.wall_h = 0x1234567;

  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x1412fc0);
  auto o_ct = o.fn<MSABI bool (*)(void*)>(0x1413030);
  auto o_exit = o.fn<MSABI void (*)(void*, uint64_t)>(0x142d3b0);
  auto o_batch = o.fn<MSABI void (*)(void* const*, int, float)>(0x14132c0);
  auto o_camera = o.fn<MSABI void (*)(void*, float)>(0x142d640);

  int n_follow = 0, n_ct = 0, n_req = 0, n_jump = 0, n_four = 0, n_three = 0, n_tiny = 0, n_there = 0;
  int n_on_curve = 0, n_lerp = 0;
  auto has_call = [](Call kc) {
    for (size_t j = 0; j + 4 <= c.log[1].size(); ++j)
      if (get<uint32_t>(&c.log[1][j]) == kc) return true;
    return false;
  };
  // The point count of the curve build, 0 without.
  auto built = [] {
    for (size_t j = 0; j + 9 <= c.log[1].size(); ++j)
      if (get<uint32_t>(&c.log[1][j]) == kCurveBuild) return get<uint32_t>(&c.log[1][j + 5]);
    return 0u;
  };
  static Port port;
  for (int i = 0; i < n; ++i) {
    g_storm = r.chance(10);
    alignas(16) WallRunAnimToLocal d;
    random_world(r);
    random_proc(r);
    random_driver(r, d);

    // 0x1412fc0.
    {
      random_engine(r);
      c.has_ability = true;
      put_ptr(c.cache + 0x60, c.ability);
      alignas(8) WallRunAnimToRequest q;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) b = uint8_t(r.next());
      q.point = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
      q.normal = ext3(r, unit(r));
      q.target_ref = r.chance(85) ? c.target_ref : r.next();
      q.l_target = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
      q.l_dir = ext3(r, unit(r));
      q.camera = uint8_t(r.chance(30) ? 0 : r.chance(80) ? 1 : r.next());
      q.l_ray_n = ext3(r, unit(r));
      q.l_ray_vel = ext3(r, unit(r));
      q.speed = maybe(r, r.uni(-1, 10));
      WallRunAnimToLocal a = d, b = d;
      clear_logs();
      c.self = &a;
      o_enter(&a, &q);
      c.self = &b;
      AnimToDriverOnEnter(b, q, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1412fc0 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1412fc0 calls", i);
      k.eq_bytes(c.cam[0], c.cam[1], "0x1412fc0 camera", i);
      n_follow += a.camera;
      restore_engine();
    }

    // 0x1413030.
    {
      WallRunProbe& W = c.probe;
      W.valid = uint8_t(r.chance(80) ? 1 + r.next() % 255 : 0);
      W.wall_handle = uint32_t(r.next());
      W.normal = ext3(r, Norm({r.uni(-1, 1), r.uni(-0.3f, 0.3f), r.uni(-1, 1)}));
      W.point = ext3(r, {r.uni(-50, 50), r.uni(-5, 50), r.uni(-50, 50)});
      W.has_top = uint8_t(r.chance(50) ? 0 : r.next());
      W.top_gap = r.chance(10) ? 2.3f : maybe(r, r.uni(0, 5));
      WallRunReentryTm tm;
      tm.dir = ext3(r, unit(r));
      tm.time = r.chance(40) ? r.uni(0, 1) : r.chance(50) ? 0.0f : maybe(r, -r.uni(0, 1));
      std::memcpy(c.tm + 0xb04, &tm.dir, 12);
      std::memcpy(c.tm + 0xb10, &tm.time, 4);
      c.r_near = r.chance(40), c.r_req = r.chance(60), c.r_jump = r.chance(50);
      c.pos = ext3(r, {c.proc.target.x + r.uni(-2, 2), c.proc.target.y + r.uni(-2, 2), c.proc.target.z + r.uni(-2, 2)});
      WallRunAnimToLocal a = d, b = d;
      clear_logs();
      c.self = &a;
      const bool ra = o_ct(&a);
      c.self = &b;
      const bool rb = AnimToDriverCheckTransitions(b, W, tm, port);
      k.eq_u32(rb, ra, "0x1413030 result", i);
      k.eq_bytes(bytes(b), bytes(a), "0x1413030 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1413030 calls", i);
      n_ct += ra;
      n_req += has_call(kRequest);
      n_jump += has_call(kJump);
    }

    // 0x142d3b0.
    {
      random_engine(r);
      c.has_cam = r.chance(85);
      put_ptr(c.cache + 0x108, cam_of(1));
      c.next = r.next();
      WallRunAnimToLocal a = d;
      clear_logs();
      c.self = &a;
      o_exit(&a, c.next);
      AnimToDriverOnExit(port);
      k.eq_bytes(bytes(a), bytes(d), "0x142d3b0 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x142d3b0 calls", i);
      k.eq_bytes(c.cam[0], c.cam[1], "0x142d3b0 camera", i);
      restore_engine();
    }

    // 0x14132c0 over three drivers, one per call.
    {
      WallRunAnimToLocal a[3], b[3];
      void* ap[3];
      for (int j = 0; j < 3; ++j) {
        random_driver(r, a[j]);
        b[j] = a[j];
        ap[j] = &a[j];
      }
      const float dt = r.chance(g_storm ? 40 : 5) ? nan(r) : r.uni(0, 0.1f);
      clear_logs();
      for (int j = 0; j < 3; ++j) {
        c.self = &a[j];
        o_batch(&ap[j], 1, dt);
        c.self = &b[j];
        AnimToDriverUpdate(b[j], port);
      }
      for (int j = 0; j < 3; ++j) k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x14132c0 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x14132c0 calls", i);
    }

    // vf27 0x142d640; sometimes with cam straight out from the basis along an axis normal (no sideways offset).
    {
      c.curve.make(c.pg, c.proc.target);
      if (r.chance(5))
        for (int j = 0; j < 3; ++j) (&c.curve.o.x.m.r[r.next() % 4].x)[r.next() % 3] = nan(r);
      c.live = r.chance(40), c.has_curve = r.chance(85), c.has_layer = r.chance(90);
      c.new_h = uint32_t(r.next());
      d.curve = r.chance(30) ? 0 : uint32_t(r.next());
      const float len = r.chance(5) ? 0.0f : maybe(r, r.uni(0, 3));
      const float phase = r.chance(5) ? 0.0f : r.chance(5) ? 1.0f : maybe(r, r.uni(0, 1));
      std::memcpy(c.layer + 0x400, &len, 4);
      std::memcpy(c.layer + 0x3f4, &phase, 4);
      c.pos = ext3(r, {r.uni(-50, 50), r.uni(-5, 50), r.uni(-50, 50)});
      if (g_storm) {
        for (auto& row : d.target_inv.r)
          for (int j = 0; j < 3; ++j)
            if (r.chance(30)) (&row.x)[j] = nan(r);
        for (int j = 0; j < 3; ++j)
          if (r.chance(30)) (&d.target_m.r[3].x)[j] = nan(r);
      }
      // Kinds: out along the axis; B at 0 on the axis and cam at about -0.2 (the 0.2 limit); a sideways offset
      // near sqrt(1e-15) (the tiny limit).
      const bool straight = r.chance(10);
      if (straight) {
        const int ax = int(r.next() % 3), side = (ax + 1 + int(r.next() % 2)) % 3, kind = int(r.next() % 3);
        if (kind == 1) (&c.proc.target.x)[ax] = 0.0f;
        if (kind == 2) (&c.proc.target.x)[side] = r.uni(-6e-8f, 6e-8f);
        const Mat4 B = AnimToBasis(c.proc);
        d.normal = {0, 0, 0};
        (&d.normal.x)[ax] = kind || r.chance(50) ? 1.0f : -1.0f;
        d.cam = {B.r[3].x, B.r[3].y, B.r[3].z};
        if (kind == 1)
          (&d.cam.x)[ax] = r.chance(50) ? -0.2f : std::nextafter(-0.2f, r.chance(50) ? 0.0f : -1.0f);
        else
          (&d.cam.x)[ax] -= r.uni(0.5f, 4);
        if (kind == 2) (&d.cam.x)[side] = 0.0f;
      }
      for (auto& b : c.cam[1]) b = uint8_t(r.next());
      std::memcpy(c.cam[0], c.cam[1], sizeof c.cam[0]);
      WallRunAnimToLocal a = d, b = d;
      clear_logs();
      c.self = &a;
      o_camera(&a, maybe(r, r.uni(0, 1)));
      c.self = &b;
      AnimToDriverCamera(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x142d640 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x142d640 calls", i);
      k.eq_bytes(c.cam[0], c.cam[1], "0x142d640 camera", i);
      const uint32_t pts = built();
      n_four += pts == 4;
      n_three += pts == 3;
      n_tiny += straight && pts == 4;
      n_there += has_call(kPos);
      n_on_curve += has_call(kCamPitch) && !has_call(kPos) && c.has_curve;
      n_lerp += has_call(kCamPitch) && !has_call(kPos) && !c.has_curve;
    }
  }
  std::fprintf(stderr,
               "%d cases: %d camera follows, %d transitions (%d wall runs, %d jumps), curves %d four-point (%d "
               "straight out on an axis), %d three-point; camera at the actor %d, on the curve %d, lerp %d\n",
               n, n_follow, n_ct, n_req, n_jump, n_four, n_tiny, n_three, n_there, n_on_curve, n_lerp);
  return k.report();
}
