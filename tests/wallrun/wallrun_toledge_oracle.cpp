// Oracle test of HeroStateWallRunToLedge (port/wallrun/toledge.cpp): the original functions from Spider-Man2.exe
// with their engine calls patched to stubs, and the port, on random states. Compares results, the whole
// processor / driver, the call logs and the camera manager and mover bytes the originals write.
//   0x1431c60 ledge frame (curve queries 0x310f440 / 0x310f410 and BasisFromDirectionPos real on random curves;
//     0x28a8970 entity and the component lookups stubbed)
//   0x1431b00 pose (Mat4_Mul and RotateVector real; 0x28cbd60 stubbed)
//   0x1431470 processor OnEnter (base 0x1413870, State::OnEnter, vf20 0x1413920, Mat4_Inverse, InverseRigid real;
//     0x34d2e50, 0x119f190, 0x119e1c0, the anim graph and clip calls, 0xf331d0, 0x29ba760 stubbed)
//   0x1431710 processor OnExit (base 0x14138d0 and its empty vf18 real; [cache+0xa8] vf+0x58, 0x119e140,
//     0x119e210 stubbed)
//   0x14325b0 driver OnEnter (base 0x1414180, 0x3678b70, vf20 0x1414470, vf19 0x14142d0, 0x14155f0 real; input,
//     stick, ability lock, 0x34d2e50, 0xf55f30, 0xf1ec40, camera vf+0x120, 0x1414020, the HeroMoverManager feet
//     calls, 0x29b9ef0 stubbed)
//   0x1432800 CheckTransitions (0x1431c60 real; 0x119f3f0, 0x28cc750, 0x29ba760, tm +0x618 / +0x600 / +0xb0,
//     the AnimEntry request calls 0x140ee00 / 0x14140a0 / 0x119fac0 stubbed)
//   0x1432a30 driver OnExit (base 0x1414280 and 0x14156a0 real; 0x119f330, the ability unlock, 0xf20c50 and the
//     manager's vf+0x70 stubbed)
//   0x1432ec0 event (0x1432ed0, 0x1431b00, 0x1431c60 real; 0x28cc330, 0x28cc750, 0x1061090 stubbed)
//   0x1432ac0 update on 1 or 2 drivers (0x1433220, 0x1431c60, 0xfa29b0 real; 0x3256ed0, the collision result
//     getters, the ray query object calls, Coll_IssueRay and the ledge query 0xf9ede0 stubbed)
// Needs the game files. Usage: wallrun_toledge_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>

#include "../zip/perch_curve.h"
#include "msm2/wallrun.h"
#include "msm2/wallrun_toledge.h"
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
Quat quat(Rng& r) {
  const Vec3 a = unit(r);
  const float h = r.uni(-1.6f, 1.6f), s = std::sin(h);
  Quat q{a.x * s, a.y * s, a.z * s, std::cos(h)};
  if (r.chance(3)) q.x = ext(r);
  return q;
}

enum Call : uint32_t {
  kRemote, kRemoteComp, kPosition, kEntity, kPathComp, kGraphRoot, kResolve, kAttach, kFlagsSet, kFlagsClear,
  kDetach, kA8, kAnimReq, kWallInfo, kRange, kBone, kRoot, kSetRate, kTis, kStick, kLock, kUnlock, kProbeSet,
  kC2d8Enter, kC2d8Exit, kBaseExit, kCamPt, kClear, kFeetA, kFeetB, kFeetC, kEvents, kAnimTime, kAnimLen, kVault,
  kEntry, kJumpOver, kFall, kCamHint, kMgrExit, kActorEvent, kCollResult, kCollHit, kCollPos, kCollNormal,
  kCollEntity, kRay, kQuery, kProbeLedge, kFromEntity, kRequest
};

struct RayResult {
  uint8_t flags;
  Vec3 pos, normal;
  uint32_t entity;
};

struct Ctx {
  std::vector<uint8_t> log[2];
  const uint8_t* base = nullptr;
  const void* self = nullptr;
  alignas(16) uint8_t cache[0x300] = {}, actor[0x90] = {}, actor_x[0x80] = {}, graph[0xb0] = {}, clip[0x10] = {},
                      tm[0x10] = {}, mover[2][0x160] = {}, mgr[0x10] = {}, campt[0x40] = {}, a8[0x10] = {},
                      went[0x90] = {}, lent[0x90] = {}, path[0x10] = {}, skel[0x10] = {}, ability[0x10] = {},
                      a0[0x60] = {}, input[0x10] = {}, entry[0x10] = {}, c2d8[0x10] = {}, probe[0x10] = {},
                      cam[2][0x200] = {}, ev[0x140] = {};
  alignas(16) float xform[0x20] = {};
  const void* tm_vt[0xd0] = {};
  const void* cam_vt[0x30] = {};
  const void* mgr_vt[0x20] = {};
  const void* a8_vt[0x20] = {};
  const void* ability_vt[0x20] = {};
  const void* drv_vt[0x20] = {};
  const void* proc_vt[0x20] = {};
  perchtest::Rng pg;
  perchtest::TestCurve curve;
  alignas(16) WallRunToLedgeRemote proc{};
  uint32_t wall_h = 0, ledge_h = 0;
  bool has_wall_ent = false, has_wall_xf = false, has_ledge_ent = false, has_path = false, has_actor_m = false;
  bool has_clip = false, has_a8 = false, has_mgr = false, has_cam = false, has_mover = false;
  launch::RootDelta root{}, groot{};
  Mat4 bone{};
  Vec3 pos{}, campt_v{};
  float clear = 0, range = 0, anim_t = 0, anim_len = 0;
  bool vault = false, entry_ok = false, jump_ok = false, fall = false;
  // Base OnEnter / OnExit.
  Vec3 stick{};
  float tis = 0, stick_mag = 0;
  uint64_t next = 0;
  bool has_input = false, has_entry = false, held = false, has_probe = false, has_2d8 = false, has_ability = false;
  struct {
    Vec3 point, normal;
    uint32_t handle;
  } pend{};
  // The update.
  float ev_t = 0;
  uint32_t ray_h[5] = {};
  bool res_ok[5] = {};
  RayResult res[5] = {};
  uint32_t rays[2] = {};
  const void* drv[2][2] = {};
  alignas(16) uint8_t world[0x10] = {}, hunter[0x10] = {}, hit_ent[0x10] = {};
  uint8_t* ray_q = nullptr;
  int ray_q_state = 0;
  bool has_hunter = false, q_ok = false;
  wallprobe::LedgeHit q_out{};
  // TransitionWallRunToLedge.
  alignas(16) uint8_t htm[0x660] = {}, ssm[0x10] = {};
  const void* ssm_vt[0x20] = {};
  wallprobe::ContourResult rec{};
  bool req_ok = false;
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

uint32_t resolve_of(uint64_t ref) { return uint32_t(ref ^ (ref >> 29)) | 1; }
uint8_t* entity_of(uint32_t h) {
  if (h == c.ledge_h) return c.has_ledge_ent ? c.lent : nullptr;
  return c.has_wall_ent ? c.went : nullptr;
}
uint32_t entity_tag(const void* e) { return e == c.lent ? 1 : e == c.went ? 2 : 0; }
uint32_t field(const void* p) { return uint32_t(static_cast<const uint8_t*>(p) - static_cast<const uint8_t*>(c.self)); }
uint32_t actor_xf_tag() { return c.has_actor_m && c.actor_x[0x5f] == 0 ? 1 : 0; }

// Driver j's field as j * 0x1000 + offset.
uint32_t drv_field(int who, const void* p) {
  for (int j = 0; j < 2; ++j) {
    const auto off = static_cast<const uint8_t*>(p) - static_cast<const uint8_t*>(c.drv[who][j]);
    if (c.drv[who][j] && off >= 0 && off < 0x240) return uint32_t(j * 0x1000 + off);
  }
  std::abort();
}
const RayResult* result_of(uint32_t h) {
  for (int k = 0; k < 5; ++k)
    if (c.ray_h[k] == h) return c.res_ok[k] ? &c.res[k] : nullptr;
  return nullptr;
}
uint32_t res_tag(const void* res) { return uint32_t(static_cast<const RayResult*>(res) - c.res); }
void log_query(int who, const void* q) {
  uint8_t b[sizeof(wallprobe::LedgeQuery)];
  std::memcpy(b, q, sizeof b);
  std::memset(b + 0x65, 0, 3);
  put_bytes(who, b, sizeof b);
}

uint64_t ref_of(const void* e) { return e ? 0x1000000000000ull | uint64_t(entity_tag(e)) * 0x10101 : 0; }
// The request without the bytes the constructors leave unwritten.
void log_request(int who, const void* q) {
  uint8_t b[sizeof(WallRunToLedgeRequest)];
  std::memcpy(b, q, sizeof b);
  std::memset(b + 0x1d, 0, 4);
  b[0x23] = 0;
  std::memset(b + 0x55, 0, 3);
  put_bytes(who, b, sizeof b);
}

struct EntryPort final : WallRunToLedgeEntryCalls {
  const wallprobe::ContourResult& ProbeLedge() override {
    call(0, kProbeLedge);
    return c.rec;
  }
  uint64_t LedgeRef(uint32_t id) override {
    call(0, kEntity), val(0, id);
    const uint8_t* e = entity_of(id);
    call(0, kFromEntity), val(0, entity_tag(e)), val(0, uint8_t(e != nullptr));
    return ref_of(e);
  }
  bool Request(const WallRunToLedgeRequest& q) override {
    call(0, kRequest), log_request(0, &q);
    return c.req_ok;
  }
};

// The frame calls shared by the processor and the driver ports.
template <class B>
struct FramePort : B {
  uint64_t LedgeEntity(uint32_t handle) override {
    call(0, kEntity), val(0, handle);
    return uint64_t(entity_of(handle));
  }
  bool LedgePathComponent(uint64_t e) override {
    call(0, kPathComp), val(0, entity_tag(reinterpret_cast<void*>(e)));
    return reinterpret_cast<uint8_t*>(e) == c.lent && c.has_path;
  }
  const ledge::CurveXform* EntityXform(uint64_t e) override {
    return get<const ledge::CurveXform*>(reinterpret_cast<const uint8_t*>(e));
  }
  const Mat4* ActorMatrix() override { return c.has_actor_m ? reinterpret_cast<const Mat4*>(c.actor_x) : nullptr; }
  launch::RootDelta GraphRoot(float t0, float t1) override {
    call(0, kGraphRoot), val(0, t0), val(0, t1);
    return c.groot;
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* s) override {
    call(0, kEntity), val(0, handle);
    const uint8_t* e = entity_of(handle);
    if (!e) return false;
    const uint8_t* x = get<const uint8_t*>(e);
    if (!x) return false;
    std::memcpy(m, x, sizeof *m);
    std::memcpy(s, x + 0x70, sizeof *s);
    return true;
  }
  uint32_t ResolveHandle(uint64_t ref) override {
    call(0, kResolve), val(0, ref);
    return resolve_of(ref);
  }
};

struct ProcPort final : FramePort<WallRunToLedgeRemoteCalls> {
  void MoverWallAttach(uint32_t handle) override { call(0, kAttach), val(0, handle); }
  void MoverFlagsSet() override { call(0, kFlagsSet); }
  void MoverFlagsClear() override { call(0, kFlagsClear); }
  void MoverWallDetach() override { call(0, kDetach), val(0, uint8_t(1)); }
  void ExitA8() override {
    if (c.has_a8) call(0, kA8), val(0, 4u);
  }
  void AnimRequest(uint32_t anim) override { call(0, kAnimReq), val(0, anim), val(0, 0u), val(0, -1.0f), val(0, uint64_t(0)); }
  void WallInfo(const Vec3& normal, const Vec3& vel_dir) override { call(0, kWallInfo), val(0, normal), val(0, vel_dir); }
  void MoverAnimFlag(bool on) override {
    if (!c.has_mover) return;
    uint32_t f = get<uint32_t>(c.mover[0] + 0x154);
    f = on ? f | 1 : f & ~1u;
    std::memcpy(c.mover[0] + 0x154, &f, 4);
  }
  uint64_t CurrentClip() override { return c.has_clip ? uint64_t(c.clip) : 0; }
  float ClipRange(uint64_t clip, uint32_t hash) override {
    need(clip == (c.has_clip ? uint64_t(c.clip) : 0));
    call(0, kRange), val(0, hash);
    return c.range;
  }
  Mat4 SampleBone(uint64_t clip, float t) override {
    call(0, kBone), val(0, uint8_t(clip != 0)), val(0, actor_xf_tag()), val(0, t), val(0, 0xbc899af4u);
    return c.bone;
  }
  launch::RootDelta Root(uint64_t clip, float t0, float t1) override {
    call(0, kRoot), val(0, uint8_t(clip != 0)), val(0, t0), val(0, t1);
    return c.root;
  }
  Vec3 ActorPosition() override {
    call(0, kPosition);
    return c.pos;
  }
  void SetAnimRate(float rate) override { call(0, kSetRate), val(0, rate); }
};

struct Port final : FramePort<WallRunToLedgeLocalCalls> {
  WallRunToLedgeRemote& Remote() override {
    call(0, kRemote);
    return c.proc;
  }
  WallRunToLedgeRemote& RemoteComponent() override {
    call(0, kRemoteComp);
    return c.proc;
  }
  Vec3 Position() override {
    call(0, kPosition);
    return c.pos;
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
    call(0, kEvents), val(0, uint64_t(0x1432ec0)), val(0, get<uint64_t>(c.base + 0xba5b4d0)), val(0, 0x10101u);
  }
  bool ClipPlaying() override { return (c.graph[0xa0] & 1) && !(c.graph[0xa8] & 1); }
  float AnimTime() override {
    call(0, kAnimTime);
    return c.anim_t;
  }
  float AnimLength() override {
    call(0, kAnimLen);
    return c.anim_len;
  }
  bool TryAnimToVaultable(const Vec3& point, const Vec3& dir, const uint32_t& handle, const Vec3& up) override {
    call(0, kVault), val(0, point), val(0, dir), val(0, field(&handle)), val(0, handle), val(0, up);
    return c.vault;
  }
  bool RequestAnimEntry(const Vec3& point, const Vec3& normal, uint32_t handle) override {
    call(0, kEntry), val(0, point), val(0, normal), val(0, handle), val(0, 0x2b2ad57u);
    return c.entry_ok;
  }
  bool TryJumpOverLedge(float speed, uint32_t handle, float t, uint8_t flag, uint32_t anim) override {
    call(0, kJumpOver), val(0, speed), val(0, handle), val(0, t), val(0, flag), val(0, anim);
    return c.jump_ok;
  }
  bool Fall() override {
    call(0, kFall), val(0, Vec3{0, 0, 0}), val(0, uint8_t(1)), val(0, 0u);
    return c.fall;
  }
  void CameraHint(const Vec3& target, const Vec3& back) override {
    call(0, kCamHint), val(0, target);
    std::memcpy(c.cam[0] + 0x13c, &back, 12);
    const uint16_t z = 0;
    std::memcpy(c.cam[0] + 0x148, &z, 2);
  }
  void CameraHintClear() override {
    if (c.has_cam) std::memset(c.cam[0] + 0x13c, 0, 12);
  }
  void ManagerExit(float t) override {
    if (c.has_mgr) call(0, kMgrExit), val(0, t);
  }
  float ActorEvent(uint32_t hash) override {
    call(0, kActorEvent), val(0, hash);
    return c.ev_t;
  }
  const void* CollResult(const uint32_t* handle) override {
    call(0, kCollResult), val(0, drv_field(0, handle)), val(0, *handle);
    return result_of(*handle);
  }
  bool CollHit(const void* res) override {
    call(0, kCollHit), val(0, res_tag(res));
    return static_cast<const RayResult*>(res)->flags & 0x80;
  }
  Vec3 CollPosition(const void* res) override {
    call(0, kCollPos), val(0, res_tag(res));
    return static_cast<const RayResult*>(res)->pos;
  }
  Vec3 CollNormal(const void* res) override {
    call(0, kCollNormal), val(0, res_tag(res));
    return static_cast<const RayResult*>(res)->normal;
  }
  uint32_t CollEntity(const void* res) override {
    call(0, kCollEntity), val(0, res_tag(res));
    return static_cast<const RayResult*>(res)->entity;
  }
  uint32_t IssueRay(const Vec3& from, const Vec3& to) override {
    call(0, kRay), val(0, from), val(0, to);
    return 0x5000 + c.rays[0]++;
  }
  bool HasHunter() override { return c.has_hunter; }
  bool LedgeQuery(const wallprobe::LedgeQuery& q, wallprobe::LedgeHit* out) override {
    call(0, kQuery), log_query(0, &q);
    if (c.q_ok) *out = c.q_out;
    return c.q_ok;
  }
  uint32_t EntityHandle(uint64_t entity) override {
    const auto* e = reinterpret_cast<const uint8_t*>(entity);
    return uint32_t(get<uint16_t>(e + 8) & 0x7ff) << 20 | (get<uint32_t>(e + 0xc) & 0xfffff);
  }
};

// Originals' stubs.
MSABI const void* s_remote(const void* self) {
  need(self == c.self);
  call(1, kRemote);
  return &c.proc;
}
MSABI void* s_entity(const uint32_t* h) {
  call(1, kEntity), val(1, *h);
  return entity_of(*h);
}
MSABI const void* s_comp(const uint8_t* at, const uint8_t* cls) {
  auto off = [](const uint8_t* e) { return e + (get<uint16_t>(e + 0x88) ? 0x80 : 0x58); };
  if (cls == c.base + 0xb1f8b70) {
    const uint8_t* e = at == off(c.lent) ? c.lent : at == off(c.went) ? c.went : nullptr;
    need(e != nullptr);
    call(1, kPathComp), val(1, entity_tag(e));
    return e == c.lent && c.has_path ? c.path : nullptr;
  }
  need(cls == c.base + 0xb25f6c0 && at == off(c.actor));
  call(1, kRemoteComp);
  return &c.proc;
}
MSABI uint8_t* s_graph_root(const void* g, uint8_t* out, float t0, float t1) {
  need(g == c.graph);
  call(1, kGraphRoot), val(1, t0), val(1, t1);
  std::memcpy(out + 4, &c.groot, sizeof c.groot);
  return out;
}
MSABI uint32_t* s_resolve(const uint64_t* ref, uint32_t* out) {
  call(1, kResolve), val(1, *ref);
  *out = resolve_of(*ref);
  return out;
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
MSABI void s_anim_req(const void* g, void*, uint32_t anim, uint32_t z, float f, uint64_t z2) {
  need(g == c.graph);
  call(1, kAnimReq), val(1, anim), val(1, z), val(1, f), val(1, z2);
}
MSABI void s_wall_info(const void* actor, const Vec3* n, const Vec3* v, const void* z) {
  need(actor == c.actor && z == nullptr);
  call(1, kWallInfo), val(1, *n), val(1, *v);
}
MSABI uint32_t* s_handle_get(const uint8_t* p, uint32_t* h, uint32_t z) {
  need(p == c.graph + 0x70 && z == 0);
  *h = 0x1234;
  return h;
}
MSABI const void* s_registry(const uint8_t* reg, uint32_t h) {
  need(reg == c.base + 0xba9da60 && h == 0x1234);
  return c.has_clip ? c.clip : nullptr;
}
MSABI float s_range(const void* actor, const void* clip, uint32_t hash) {
  need(actor == c.actor && clip == (c.has_clip ? c.clip : nullptr));
  call(1, kRange), val(1, hash);
  return c.range;
}
MSABI const void* s_skel() { return c.skel; }
MSABI Mat4* s_bone(const void* clip, Mat4* out, const void* xf, float t, uint32_t hash, const void* skel) {
  need(skel == c.skel && (xf == nullptr || xf == c.actor_x));
  call(1, kBone), val(1, uint8_t(clip != nullptr)), val(1, uint32_t(xf != nullptr)), val(1, t), val(1, hash);
  *out = c.bone;
  return out;
}
MSABI uint8_t* s_root(const void* g, const void* clip, uint8_t* out, float t0, float t1) {
  need(g == c.graph);
  call(1, kRoot), val(1, uint8_t(clip != nullptr)), val(1, t0), val(1, t1);
  std::memcpy(out + 4, &c.root, sizeof c.root);
  return out;
}
MSABI const Vec3* s_position(const void* self) {
  need(self == c.self || self == &c.proc);
  call(1, kPosition);
  return &c.pos;
}
MSABI void s_set_rate(const void* g, float rate, uint32_t z) {
  need(g == c.graph && z == 0);
  call(1, kSetRate), val(1, rate);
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
  need(W == c.probe);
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
MSABI float s_anim_time(const void* g, uint32_t z) {
  need(g == c.graph && z == 0);
  call(1, kAnimTime);
  return c.anim_t;
}
MSABI float s_anim_len(const void* g, uint32_t z) {
  need(g == c.graph && z == 0);
  call(1, kAnimLen);
  return c.anim_len;
}
MSABI bool s_vault(const void* tm, const Vec3* p, const Vec3* d, const uint32_t* h, const Vec3* up) {
  need(tm == c.tm);
  call(1, kVault), val(1, *p), val(1, *d), val(1, field(h)), val(1, *h), val(1, *up);
  return c.vault;
}
MSABI void* s_ae_ctor(void* q) { return q; }
MSABI void* s_setpn(void* q, const Vec3* p, const Vec3* n, uint32_t h) {
  c.pend.point = *p, c.pend.normal = *n, c.pend.handle = h;
  return q;
}
MSABI bool s_request(const void* self, const uint8_t* cls, const uint8_t* q) {
  need(self == c.self && cls == c.base + 0xb25d0a0);
  call(1, kEntry), val(1, c.pend.point), val(1, c.pend.normal), val(1, c.pend.handle), val(1, get<uint32_t>(q + 0x44));
  return c.entry_ok;
}
MSABI bool s_jump_over(const void* tm, float speed, uint32_t handle, float t, uint8_t flag, uint32_t anim) {
  need(tm == c.tm);
  call(1, kJumpOver), val(1, speed), val(1, handle), val(1, t), val(1, flag), val(1, anim);
  return c.jump_ok;
}
MSABI bool s_fall(const void* tm, const Vec3* v, uint8_t a, uint32_t b) {
  need(tm == c.tm);
  call(1, kFall), val(1, *v), val(1, a), val(1, b);
  return c.fall;
}
MSABI void s_cam_hint(const void* cam, uint32_t z, const Vec3* target, uint64_t z2) {
  need(cam == c.cam[1] && z == 0 && z2 == 0);
  call(1, kCamHint), val(1, *target);
}
MSABI void s_mgr_exit(const void* m, float t) {
  need(m == c.mgr);
  call(1, kMgrExit), val(1, t);
}
MSABI float s_actor_event(const void* actor, uint32_t hash, uint32_t z) {
  need(actor == c.actor && z == 0);
  call(1, kActorEvent), val(1, hash);
  return c.ev_t;
}
MSABI const void* s_coll_result(const uint32_t* h) {
  call(1, kCollResult), val(1, drv_field(1, h)), val(1, *h);
  return result_of(*h);
}
MSABI uint8_t s_coll_flags(const RayResult* res, uint32_t z) {
  need(z == 0);
  call(1, kCollHit), val(1, res_tag(res));
  return res->flags;
}
MSABI const Vec3* s_coll_pos(const RayResult* res, uint32_t z) {
  need(z == 0);
  call(1, kCollPos), val(1, res_tag(res));
  return &res->pos;
}
MSABI const Vec3* s_coll_normal(const RayResult* res, uint32_t z) {
  need(z == 0);
  call(1, kCollNormal), val(1, res_tag(res));
  return &res->normal;
}
MSABI const uint32_t* s_coll_entity(const RayResult* res, uint32_t* out, uint32_t z) {
  need(z == 0);
  call(1, kCollEntity), val(1, res_tag(res));
  *out = res->entity;
  return out;
}
MSABI void* s_rq_ctor(uint8_t* q, uint32_t kind) {
  need(kind == 3 && c.ray_q_state == 0);
  std::memset(q, 0xff, 0x20);
  c.ray_q = q, c.ray_q_state = 1;
  return q;
}
MSABI void s_rq_cd0(uint8_t* q, uint32_t z) {
  need(q == c.ray_q && c.ray_q_state == 1 && z == 0);
  c.ray_q_state = 2;
}
MSABI void s_rq_actor(uint8_t* q, const void* actor) {
  need(q == c.ray_q && c.ray_q_state == 2 && actor == c.actor);
  c.ray_q_state = 3;
}
MSABI void s_rq_dtor(uint8_t* q) {
  need(q == c.ray_q && c.ray_q_state == 3);
  c.ray_q_state = 0;
}
MSABI uint32_t* s_ray(const void* world, uint32_t* out, const uint8_t* q, const Vec3* from, const Vec3* to,
                      uint8_t a, uint8_t b, const char* name) {
  need(world == c.world && q == c.ray_q && c.ray_q_state == 3 && !(q[0x14] & 1) && a == 0 && b == 2);
  need(std::strcmp(name, "void __cdecl Hero::HeroStateWallRunToLedgeLocal::UpdateCollision(void)") == 0);
  call(1, kRay), val(1, *from), val(1, *to);
  *out = 0x5000 + c.rays[1]++;
  return out;
}
MSABI bool s_query(const void* hunter, int list, const void* q, wallprobe::LedgeHit* out, const void* skip,
                   uint32_t nskip) {
  need(hunter == c.hunter && list == 6 && skip == nullptr && nskip == 0);
  call(1, kQuery), log_query(1, q);
  if (c.q_ok) *out = c.q_out;
  return c.q_ok;
}
MSABI const wallprobe::ContourResult* s_probe_ledge(const void* W) {
  need(W == c.probe);
  call(1, kProbeLedge);
  return &c.rec;
}
MSABI uint64_t* s_from_entity(uint64_t* out, const void* e) {
  call(1, kFromEntity), val(1, entity_tag(e)), val(1, uint8_t(e != nullptr));
  *out = ref_of(e);
  return out;
}
MSABI bool s_ssm_request(const void* ssm, const uint8_t* cls, const void* q) {
  need(ssm == c.ssm && cls == c.base + 0xb25f6c0);
  call(1, kRequest), log_request(1, q);
  return c.req_ok;
}
MSABI void* s_memset(void* p, int v, size_t n) { return std::memset(p, v, n); }

// Actor, wall entity and ledge entity with a random curve.
void random_world(Rng& r) {
  c.has_actor_m = r.chance(90);
  const Mat4 am = rot(r);
  for (auto& b : c.actor_x) b = uint8_t(r.next());
  std::memcpy(c.actor_x, &am, sizeof am);
  c.actor_x[0x5f] = r.chance(70) ? 0 : uint8_t(r.next());
  put_ptr(c.actor, c.has_actor_m ? c.actor_x : nullptr);
  const uint16_t sel = r.chance(50) ? 0 : uint16_t(r.next());
  std::memcpy(c.actor + 0x88, &sel, 2);

  c.wall_h = uint32_t(r.next()) | 1;
  c.ledge_h = uint32_t(r.next()) | 1;
  if (c.ledge_h == c.wall_h) c.ledge_h ^= 2;
  c.has_wall_ent = r.chance(85);
  c.has_wall_xf = r.chance(90);
  const Mat4 wm = rot(r);
  std::memcpy(c.xform, &wm, sizeof wm);
  for (int j = 0; j < 3; ++j) c.xform[0x1c + j] = r.chance(5) ? ext(r) : r.uni(0.2f, 3.0f);
  put_ptr(c.went, c.has_wall_xf ? c.xform : nullptr);
  const uint16_t wsel = r.chance(50) ? 0 : uint16_t(r.next());
  std::memcpy(c.went + 0x88, &wsel, 2);

  c.has_ledge_ent = r.chance(85);
  c.has_path = r.chance(85);
  c.curve.make(c.pg, {am.r[3].x, am.r[3].y, am.r[3].z});
  if (r.chance(5))
    for (int j = 0; j < 3; ++j) (&c.curve.o.x.m.r[r.next() % 4].x)[r.next() % 3] = nan(r);
  const uint32_t kind = r.chance(85) ? 4 : uint32_t(r.next() & 0xff);
  c.curve.o.x.f5c = (kind << 24) | uint32_t(r.next() & 0xffffff);
  put_ptr(c.lent, r.chance(92) ? &c.curve.o.x : nullptr);
  const uint16_t lsel = r.chance(50) ? 0 : uint16_t(r.next());
  std::memcpy(c.lent + 0x88, &lsel, 2);

  c.groot = {quat(r), ext3(r, {r.uni(-2, 2), r.uni(-1, 3), r.uni(-2, 2)})};
  c.root = {quat(r), ext3(r, {r.uni(-2, 2), r.uni(-1, 3), r.uni(-2, 2)})};
  c.bone = rot(r);
  if (r.chance(3)) c.bone.r[3].y = ext(r);
  c.pos = ext3(r, {am.r[3].x + r.uni(-2, 2), am.r[3].y + r.uni(-3, 1), am.r[3].z + r.uni(-2, 2)});
}

float random_t(Rng& r) {
  if (r.chance(5)) return ext(r);
  if (r.chance(10)) return r.uni(-0.2f, 1.2f);
  return r.uni(0, 1);
}

void random_proc(Rng& r, WallRunToLedgeRemote& p) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof p]>(p)) b = uint8_t(r.next());
  put_ptr(reinterpret_cast<uint8_t*>(&p), c.proc_vt);
  p.actor = uint64_t(c.actor);
  p.cache = uint64_t(c.cache);
  p.wall_handle = c.wall_h;
  p.to_world = rot(r);
  p.to_local = Inverse(p.to_world);
  p.ledge_handle = c.ledge_h;
  p.ledge_t = random_t(r);
  p.ledge_flag = r.chance(50) ? 0 : uint8_t(r.next());
  p.land = r.chance(5) ? ext(r) : r.uni(0, 0.6f);
  p.align = rot(r);
}

void random_driver(Rng& r, WallRunToLedgeLocal& d) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof d]>(d)) b = uint8_t(r.next());
  put_ptr(reinterpret_cast<uint8_t*>(&d), c.drv_vt);
  d.actor = uint64_t(c.actor);
  d.tm = uint64_t(c.tm);
  d.cache = uint64_t(c.cache);
  d.wall_handle = c.wall_h;
  d.to_world = rot(r);
  d.to_local = r.chance(80) ? Inverse(d.to_world) : rot(r);
  d.entry = r.chance(70) ? 0 : uint8_t(r.next());
  d.entry_point = ext3(r, {r.uni(-50, 50), r.uni(-5, 50), r.uni(-50, 50)});
  d.entry_normal = ext3(r, unit(r));
  d.ledge_handle = uint32_t(r.next());
  d.cam_point = ext3(r, {r.uni(-50, 50), r.uni(-5, 50), r.uni(-50, 50)});
  d.l_cam_point = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
  d.ledge_t = random_t(r);
  d.window_end = r.chance(20) ? 1e30f : r.chance(5) ? ext(r) : r.uni(0, 1.5f);
  d.alt_found = r.chance(60) ? 0 : uint8_t(r.next());
}

void random_engine(Rng& r) {
  c.has_input = r.chance(90), c.has_entry = r.chance(90), c.held = r.chance(50);
  put_ptr(c.a0 + 0x50, c.has_input ? c.input : nullptr);
  c.tis = r.uni(0, 1);
  c.stick = ext3(r, unit(r));
  c.stick_mag = maybe(r, r.uni(0, 1));
  c.has_probe = r.chance(80), c.has_2d8 = r.chance(60), c.has_ability = r.chance(80);
  put_ptr(c.cache + 0x290, c.has_probe ? c.probe : nullptr);
  put_ptr(c.cache + 0x2d8, c.has_2d8 ? c.c2d8 : nullptr);
  put_ptr(c.cache + 0x60, c.has_ability ? c.ability : nullptr);
  for (auto& b : c.cam[1]) b = uint8_t(r.next());
  put_ptr(c.cam[1], c.cam_vt);
  std::memcpy(c.cam[0], c.cam[1], sizeof c.cam[0]);
  c.has_cam = true;
  put_ptr(c.cache + 0x108, c.cam[1]);
  c.has_mgr = r.chance(85);
  put_ptr(c.cache + 0xf0, c.has_mgr ? c.mgr : nullptr);
  c.campt_v = ext3(r, {r.uni(-50, 50), r.uni(-5, 50), r.uni(-50, 50)});
  c.clear = r.chance(5) ? ext(r) : r.uni(0, 0.5f);
  c.next = r.next();
}

void clear_logs() {
  for (auto& l : c.log) l.clear();
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_toledge_oracle"};
  Rng r(1);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x119f3f0, (const void*)&s_remote},
      {0x28a8970, (const void*)&s_entity},
      {0x29bd860, (const void*)&s_comp},
      {0x29bea20, (const void*)&s_comp},
      {0x28cbd60, (const void*)&s_graph_root},
      {0x34d2e50, (const void*)&s_resolve},
      {0x119f190, (const void*)&s_wall_attach},
      {0x119e1c0, (const void*)&s_flags_set},
      {0x119e210, (const void*)&s_flags_clear},
      {0x119e140, (const void*)&s_detach},
      {0x28c7080, (const void*)&s_anim_req},
      {0xf331d0, (const void*)&s_wall_info},
      {0x28d2480, (const void*)&s_handle_get},
      {0x28b6720, (const void*)&s_registry},
      {0x3257000, (const void*)&s_range},
      {0x2af4760, (const void*)&s_skel},
      {0x28da300, (const void*)&s_bone},
      {0x28cbdd0, (const void*)&s_root},
      {0x29ba760, (const void*)&s_position},
      {0x28ce590, (const void*)&s_set_rate},
      {0x3673d70, (const void*)&s_tis},
      {0x29e1050, (const void*)&s_input_entry},
      {0x29df9b0, (const void*)&s_analog_above},
      {0x144e060, (const void*)&s_stick},
      {0xf55f30, (const void*)&s_probe_set},
      {0xf1ec40, (const void*)&s_2d8_enter},
      {0xf20c50, (const void*)&s_2d8_exit},
      {0x119f330, (const void*)&s_base_exit},
      {0x1414020, (const void*)&s_clear},
      {0x350d190, (const void*)&s_feet_a},
      {0x350d2f0, (const void*)&s_feet_b},
      {0x350d030, (const void*)&s_feet_c},
      {0x29b9ef0, (const void*)&s_events},
      {0x28cc750, (const void*)&s_anim_time},
      {0x28cc330, (const void*)&s_anim_len},
      {0x140ee00, (const void*)&s_ae_ctor},
      {0x14140a0, (const void*)&s_setpn},
      {0x119fac0, (const void*)&s_request},
      {0x1061090, (const void*)&s_cam_hint},
      {0x3256ed0, (const void*)&s_actor_event},
      {0x2beea10, (const void*)&s_coll_result},
      {0x2bf1880, (const void*)&s_coll_flags},
      {0x2bf1a40, (const void*)&s_coll_pos},
      {0x2bf1960, (const void*)&s_coll_normal},
      {0x2bf17e0, (const void*)&s_coll_entity},
      {0x2bcdee0, (const void*)&s_rq_ctor},
      {0x2bd6cd0, (const void*)&s_rq_cd0},
      {0x2bd6bc0, (const void*)&s_rq_actor},
      {0x2bd6b90, (const void*)&s_rq_dtor},
      {0x2c006d0, (const void*)&s_ray},
      {0xf9ede0, (const void*)&s_query},
      {0xf509a0, (const void*)&s_probe_ledge},
      {0x34d2ea0, (const void*)&s_from_entity},
  };
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);
  c.tm_vt[0x618 / 8] = (const void*)&s_vault;
  c.tm_vt[0x600 / 8] = (const void*)&s_jump_over;
  c.tm_vt[0xb0 / 8] = (const void*)&s_fall;
  c.cam_vt[0x120 / 8] = (const void*)&s_cam_pt;
  c.mgr_vt[0x70 / 8] = (const void*)&s_mgr_exit;
  c.a8_vt[0x58 / 8] = (const void*)&s_a8;
  c.ability_vt[0x50 / 8] = (const void*)&s_lock;
  c.ability_vt[0x58 / 8] = (const void*)&s_unlock;
  c.drv_vt[0x98 / 8] = c.base + 0x14142d0;
  c.drv_vt[0xa0 / 8] = c.base + 0x1414470;
  c.proc_vt[0x90 / 8] = c.base + 0xc10650;
  c.proc_vt[0xa0 / 8] = c.base + 0x1413920;
  put_ptr(c.tm, c.tm_vt);
  put_ptr(c.mgr, c.mgr_vt);
  c.ssm_vt[0x50 / 8] = (const void*)&s_ssm_request;
  put_ptr(c.ssm, c.ssm_vt);
  put_ptr(c.htm + 0x50, c.ssm);
  put_ptr(c.htm + 0x658, c.cache);
  put_ptr(c.a8, c.a8_vt);
  put_ptr(c.ability, c.ability_vt);
  put_ptr(c.cache + 0x50, c.graph);
  put_ptr(c.cache + 0xa0, c.a0);
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  o.exe.set_import("vcruntime140.dll!memset", (const void*)&s_memset);
  const Mat4 ident = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  std::memcpy(&o.exe.ref<float>(0xa019980), &ident, sizeof ident);
  o.exe.ref<uint64_t>(0x9f57530) = uint64_t(c.world);

  auto o_frame = o.fn<MSABI Mat4* (*)(const void*, Mat4*)>(0x1431c60);
  auto o_pose = o.fn<MSABI Mat4* (*)(const void*, Mat4*, float)>(0x1431b00);
  auto o_p_enter = o.fn<MSABI void (*)(void*, const void*)>(0x1431470);
  auto o_p_exit = o.fn<MSABI void (*)(void*, uint64_t)>(0x1431710);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x14325b0);
  auto o_ct = o.fn<MSABI bool (*)(void*)>(0x1432800);
  auto o_exit = o.fn<MSABI void (*)(void*, uint64_t)>(0x1432a30);
  auto o_event = o.fn<MSABI void (*)(void*, const void*)>(0x1432ec0);
  auto o_update = o.fn<MSABI void (*)(void* const*, int)>(0x1432ac0);
  auto o_transition = o.fn<MSABI bool (*)(void*, const Vec3*, const Vec3*)>(0x1129840);
  int n_tl_try = 0, n_tl_req = 0;
  EntryPort eport;
  int n_spread = 0, n_near = 0, n_far = 0, n_skip = 0, n_event = 0, n_query = 0, n_alt_hit = 0;

  int n_curve = 0, n_flag = 0, n_xf = 0, n_rate_lo = 0, n_rate_hi = 0, n_wait = 0, n_vault = 0, n_entry = 0;
  int n_rate_mid = 0, n_alt = 0, n_jump = 0, n_fall = 0, n_lerp = 0, n_pose_t = 0;
  ProcPort pport;
  Port port;
  for (int i = 0; i < n; ++i) {
    random_world(r);
    const bool curve_used = c.has_ledge_ent && c.has_path && get<const void*>(c.lent) &&
                            (c.curve.o.x.f5c >> 24) == 4;

    // 0x1431c60.
    {
      alignas(16) WallRunToLedgeRemote p;
      random_proc(r, p);
      Mat4 oa;
      std::memset(&oa, 0x5a, sizeof oa);
      clear_logs();
      o_frame(&p, &oa);
      const Mat4 ob = ToLedgeFrame(p, pport);
      k.eq_bytes(bytes(ob), bytes(oa), "0x1431c60 out", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1431c60 calls", i);
      n_curve += curve_used;
      n_flag += curve_used && p.ledge_flag;
      n_xf += c.has_ledge_ent && !curve_used;
    }

    // 0x1431b00.
    {
      alignas(16) WallRunToLedgeRemote p;
      random_proc(r, p);
      const float t = r.chance(5) ? ext(r) : r.uni(0, 1.5f);
      Mat4 oa;
      std::memset(&oa, 0x5a, sizeof oa);
      clear_logs();
      o_pose(&p, &oa, t);
      const Mat4 ob = ToLedgePose(p, t, pport);
      k.eq_bytes(bytes(ob), bytes(oa), "0x1431b00 out", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1431b00 calls", i);
    }

    // 0x1431470.
    {
      alignas(16) WallRunToLedgeRemote a;
      random_proc(r, a);
      WallRunToLedgeRemote b = a;
      alignas(8) WallRunToLedgeRequest q;
      for (auto& x : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) x = uint8_t(r.next());
      q.normal = ext3(r, unit(r));
      q.ledge_t = random_t(r);
      q.ledge_flag = r.chance(50) ? 0 : uint8_t(r.next());
      // The ledge reference resolves to the ledge entity, the wall reference to the wall entity.
      for (int tries = 0; resolve_of(q.ledge_ref) == c.wall_h && tries < 4; ++tries) q.ledge_ref = r.next();
      c.ledge_h = resolve_of(q.ledge_ref);
      c.wall_h = resolve_of(q.wall_ref);
      if (c.wall_h == c.ledge_h) c.has_wall_ent = false;
      c.has_clip = r.chance(90);
      c.range = r.chance(20) ? -1.0f : maybe(r, r.uni(0, 0.6f));
      if (r.chance(70)) {
        // A root rise that puts the rate around [0.8, 1.5]: rise / (aligned bone y - actor y).
        WallRunToLedgeRemote t = a;
        t.ledge_handle = c.ledge_h, t.ledge_t = q.ledge_t, t.ledge_flag = q.ledge_flag;
        std::vector<uint8_t> keep[2] = {c.log[0], c.log[1]};
        const Mat4 M = Mul(InverseRigid(c.bone), ToLedgeFrame(t, pport));
        c.log[0] = keep[0], c.log[1] = keep[1];
        c.root.t.y = r.uni(0.6f, 1.7f) * (M.r[3].y - c.pos.y);
      }
      c.has_mover = true;
      for (auto& x : c.mover[1]) x = uint8_t(r.next());
      std::memcpy(c.mover[0], c.mover[1], sizeof c.mover[0]);
      put_ptr(c.cache + 0xf8, c.mover[1]);
      clear_logs();
      c.self = &a;
      o_p_enter(&a, &q);
      c.self = &b;
      ToLedgeProcEnter(b, q, pport);
      k.eq_bytes(bytes(b), bytes(a), "0x1431470 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1431470 calls", i);
      k.eq_bytes(c.mover[0], c.mover[1], "0x1431470 mover", i);
      // The rate argument is the last 4 bytes of the log.
      if (c.log[1].size() >= 4) {
        const float rate = get<float>(&c.log[1][c.log[1].size() - 4]);
        n_rate_lo += rate == 0.8f;
        n_rate_hi += rate == 1.5f;
        n_rate_mid += rate > 0.8f && rate < 1.5f;
      }
    }

    // 0x1431710.
    {
      alignas(16) WallRunToLedgeRemote a;
      random_proc(r, a);
      WallRunToLedgeRemote b = a;
      c.has_a8 = r.chance(80);
      put_ptr(c.cache + 0xa8, c.has_a8 ? c.a8 : nullptr);
      c.has_mover = r.chance(85);
      for (auto& x : c.mover[1]) x = uint8_t(r.next());
      std::memcpy(c.mover[0], c.mover[1], sizeof c.mover[0]);
      put_ptr(c.cache + 0xf8, c.has_mover ? c.mover[1] : nullptr);
      clear_logs();
      c.self = &a;
      o_p_exit(&a, r.next());
      c.self = &b;
      ToLedgeProcExit(pport);
      k.eq_bytes(bytes(b), bytes(a), "0x1431710 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1431710 calls", i);
      k.eq_bytes(c.mover[0], c.mover[1], "0x1431710 mover", i);
    }

    // 0x14325b0.
    {
      random_engine(r);
      c.has_ability = true;
      put_ptr(c.cache + 0x60, c.ability);
      c.has_mgr = true;
      put_ptr(c.cache + 0xf0, c.mgr);
      alignas(16) WallRunToLedgeLocal a;
      random_driver(r, a);
      a.base_stick_mag = maybe(r, r.uni(0, 1));
      alignas(8) WallRunToLedgeRequest q;
      for (auto& x : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) x = uint8_t(r.next());
      q.point = ext3(r, {r.uni(-20, 20), r.uni(-20, 20), r.uni(-20, 20)});
      q.normal = ext3(r, unit(r));
      q.ledge_t = random_t(r);
      c.wall_h = resolve_of(q.wall_ref);
      c.ledge_h = resolve_of(q.ledge_ref) ^ 2;
      WallRunToLedgeLocal b = a;
      clear_logs();
      c.self = &a;
      o_enter(&a, &q);
      c.self = &b;
      ToLedgeOnEnter(b, q, port);
      k.eq_bytes(bytes(b), bytes(a), "0x14325b0 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x14325b0 calls", i);
      k.eq_bytes(c.cam[0], c.cam[1], "0x14325b0 camera", i);
    }

    // 0x1432800.
    {
      alignas(16) WallRunToLedgeLocal a;
      random_driver(r, a);
      random_proc(r, c.proc);
      c.graph[0xa0] = uint8_t(r.next());
      c.graph[0xa8] = uint8_t(r.next());
      c.anim_t = r.chance(10) ? a.window_end : r.chance(5) ? ext(r) : r.uni(0, 1.5f);
      c.vault = r.chance(20), c.entry_ok = r.chance(50), c.jump_ok = r.chance(50), c.fall = r.chance(50);
      WallRunToLedgeLocal b = a;
      clear_logs();
      c.self = &a;
      const bool ra = o_ct(&a);
      c.self = &b;
      const bool rb = ToLedgeCheckTransitions(b, port);
      k.eq_u32(rb, ra, "0x1432800 result", i);
      k.eq_bytes(bytes(b), bytes(a), "0x1432800 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1432800 calls", i);
      const bool wait = (c.graph[0xa0] & 1) && !(c.graph[0xa8] & 1) && !(c.anim_t >= a.window_end);
      n_wait += wait;
      if (!wait) {
        n_vault += c.vault;
        n_entry += !c.vault && a.entry;
        n_alt += !c.vault && !a.entry && a.alt_found;
        n_jump += !c.vault && !a.entry && !a.alt_found;
        n_fall += !c.vault && !(a.entry ? c.entry_ok : c.jump_ok);
      }
    }

    // 0x1432a30.
    {
      random_engine(r);
      c.has_cam = r.chance(85);
      put_ptr(c.cache + 0x108, c.has_cam ? c.cam[1] : nullptr);
      alignas(16) WallRunToLedgeLocal a;
      random_driver(r, a);
      WallRunToLedgeLocal b = a;
      clear_logs();
      c.self = &a;
      o_exit(&a, c.next);
      c.self = &b;
      ToLedgeOnExit(port);
      k.eq_bytes(bytes(b), bytes(a), "0x1432a30 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1432a30 calls", i);
      k.eq_bytes(c.cam[0], c.cam[1], "0x1432a30 camera", i);
    }

    // 0x1432ec0.
    {
      random_engine(r);
      alignas(16) WallRunToLedgeLocal a;
      random_driver(r, a);
      random_proc(r, c.proc);
      c.anim_len = r.chance(5) ? ext(r) : r.uni(0.3f, 2.0f);
      c.anim_t = r.chance(5) ? ext(r) : r.uni(0, 2.0f);
      float value = r.chance(5) ? ext(r) : r.uni(0, 0.2f);
      // The end time exactly, or within 0.02 of it with a small step (the 0.001 threshold).
      const float end = float(sf(a.window_end < c.anim_len ? a.window_end : c.anim_len) + sf(0.07f));
      if (r.chance(10)) c.anim_t = end;
      if (r.chance(10)) c.anim_t = end - r.uni(0, 0.02f), value = r.uni(0, 0.01f);
      std::memcpy(c.ev + 0x138, &value, 4);
      WallRunToLedgeLocal b = a;
      clear_logs();
      c.self = &a;
      o_event(&a, c.ev);
      c.self = &b;
      ToLedgeEvent(b, value, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1432ec0 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1432ec0 calls", i);
      k.eq_bytes(c.cam[0], c.cam[1], "0x1432ec0 camera", i);
      const float e = std::fmin(a.window_end, c.anim_len) + 0.07f;
      n_pose_t += e > c.anim_t;
      n_lerp += e - c.anim_t > 0.001f && value / (e - c.anim_t) < 1.0f;
    }

    // 0x1432ac0 with 0x1433220, on one or two drivers.
    {
      random_proc(r, c.proc);
      if (r.chance(30)) c.curve.o.x.m.r[2].w = r.uni(-1, 1);
      std::vector<uint8_t> keep[2] = {c.log[0], c.log[1]};
      const Mat4 L = ToLedgeFrame(c.proc, pport);
      c.log[0] = keep[0], c.log[1] = keep[1];
      const int count = r.chance(70) ? 1 : 2;
      const bool all = r.chance(50), far_hits = all && r.chance(3);
      alignas(16) WallRunToLedgeLocal a[2], b[2];
      for (int j = 0; j < count; ++j) {
        random_driver(r, a[j]);
        a[j].batch_flags = r.chance(85) ? uint8_t((r.next() & ~3u) | 1) : uint8_t(r.next());
        for (uint32_t k = 0; k < 5; ++k)
          a[j].fx[k] = all ? 0x7000 + k : r.chance(90) ? 0x7000 + uint32_t(r.next() % 6) : uint32_t(r.next());
        b[j] = a[j];
      }
      // Hits at a common distance along the ledge forward, with some spread.
      const float base = r.uni(-0.3f, 1.0f), spread = r.chance(50) ? r.uni(0, 0.5f) : r.uni(0, 1.5f);
      for (int k = 0; k < 5; ++k) {
        c.ray_h[k] = 0x7000 + uint32_t(k);
        c.res_ok[k] = all || r.chance(85);
        c.res[k].flags = all || r.chance(75) ? uint8_t(r.next() | 0x80) : uint8_t(r.next() & 0x7f);
        // Distances beyond the 1e30 of no hit.
        const float dist = far_hits ? 1e31f : base + r.uni(0, spread), side = r.uni(-0.5f, 0.5f), up = r.uni(-1, 4);
        c.res[k].pos = ext3(r, {L.r[3].x + dist * L.r[2].x + side * L.r[0].x + up * L.r[1].x,
                                L.r[3].y + dist * L.r[2].y + side * L.r[0].y + up * L.r[1].y,
                                L.r[3].z + dist * L.r[2].z + side * L.r[0].z + up * L.r[1].z});
        c.res[k].normal = ext3(r, unit(r));
        c.res[k].entity = uint32_t(r.next());
      }
      c.ev_t = r.chance(20) ? -r.uni(0, 1) : maybe(r, r.uni(0, 1.5f));
      c.has_hunter = r.chance(80);
      put_ptr(c.cache + 0x270, c.has_hunter ? c.hunter : nullptr);
      c.q_ok = r.chance(50);
      for (auto& x : reinterpret_cast<uint8_t(&)[sizeof c.q_out]>(c.q_out)) x = uint8_t(r.next());
      for (auto& x : c.hit_ent) x = uint8_t(r.next());
      c.q_out.entity = uint64_t(c.hit_ent);
      c.q_out.t = random_t(r);
      c.rays[0] = c.rays[1] = 0;
      void* arr[3] = {&a[0], count > 1 ? &a[1] : nullptr, nullptr};
      c.drv[1][0] = &a[0], c.drv[1][1] = count > 1 ? &a[1] : nullptr;
      c.drv[0][0] = &b[0], c.drv[0][1] = count > 1 ? &b[1] : nullptr;
      clear_logs();
      o_update(arr, count);
      need(c.ray_q_state == 0);
      for (int j = 0; j < count; ++j) ToLedgeUpdate(b[j], port);
      for (int j = 0; j < count; ++j) k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x1432ac0 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1432ac0 calls", i);
      for (int j = 0; j < count; ++j) {
        const WallRunToLedgeLocal& d = b[j];
        if ((d.batch_flags & 2) || !(d.batch_flags & 1)) {
          ++n_skip;
          continue;
        }
        n_event += c.log[1].size() && (d.window_end == 100.0f || d.window_end == c.ev_t);
        n_spread += d.entry == 0;
        n_near += d.entry == 1;
        n_far += d.entry == 2;
        n_query += c.has_hunter && d.alt_found && c.q_ok;
      }
      n_alt_hit += c.q_ok && c.has_hunter;
    }

    // 0x1129840 with the request constructor 0x1431860 real.
    {
      put_ptr(c.cache + 0x290, c.probe);
      for (auto& x : reinterpret_cast<uint8_t(&)[sizeof c.rec]>(c.rec)) x = uint8_t(r.next());
      c.rec.ok = r.chance(70) ? uint8_t(r.next() | 1) : 0;
      c.rec.id = r.chance(50) ? c.ledge_h : r.chance(50) ? c.wall_h : uint32_t(r.next());
      c.rec.x4 = __builtin_bit_cast(uint32_t, random_t(r));
      const Vec3 normal = ext3(r, unit(r));
      Vec3 vel = ext3(r, unit(r));
      if (r.chance(50)) vel.y = r.chance(10) ? 0.7f : r.uni(0.5f, 1.0f);
      c.req_ok = r.chance(50);
      const uint32_t type = uint32_t(r.next());
      o.exe.ref<uint32_t>(0xb25f73c) = type;
      clear_logs();
      const bool ra = o_transition(c.htm, &normal, &vel);
      const bool rb = TransitionWallRunToLedge(normal, vel, type, eport);
      k.eq_u32(rb, ra, "0x1129840 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1129840 calls", i);
      n_tl_try += c.rec.ok != 0;
      n_tl_req += c.log[1].size() > 8;
    }
  }
  std::printf("TransitionWallRunToLedge: ledge ok %d, requests %d\n", n_tl_try, n_tl_req);
  std::printf("update: skipped %d, event %d, entry 0 %d, 1 %d, 2 %d, alt ledge %d (queries hit %d)\n", n_skip,
              n_event, n_spread, n_near, n_far, n_query, n_alt_hit);
  std::printf("frames: curve %d (reversed %d), entity transform %d; rate 0.8 %d, 1.5 %d, between %d\n", n_curve, n_flag,
              n_xf, n_rate_lo, n_rate_hi, n_rate_mid);
  std::printf("CheckTransitions: wait %d, vaultable %d, anim entry %d, alt ledge %d, ledge %d, fall %d\n", n_wait,
              n_vault, n_entry, n_alt, n_jump, n_fall);
  std::printf("event: pose target %d, partial step %d\n", n_pose_t, n_lerp);
  return k.report();
}
