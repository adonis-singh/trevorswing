// Oracle test of HeroStateWallRunAnimToWallRun and TransitionAnimToWallRun (port/wallrun/animto.cpp): the original
// functions from Spider-Man2.exe with their engine calls patched to stubs, and the port, on random states. The
// processor runs on its real vtable 0x546bd68. Compares the whole processor (0x340 bytes), the results, the call
// logs and the mover bytes the originals write.
//   0x14127b0 frames (0x142ad80, the base vf20 0x1413920, Mat4_Inverse real; 0x28a8970 and 0x34d2d20 stubbed),
//     0x142bc30 to world (0xf331d0 stubbed), 0x142b910 to local, vf21 0x142ad30 basis
//   0x142b2f0 rate and 0x142b630 clip setup (0x28ce180, 0x28b6720, 0x3257000, 0x28cbdd0, 0x28cc150, 0x3256ed0,
//     0x28cc330, 0x28d2480, 0x2af4760, 0x28da300, 0x10ebfb0 stubbed), vf23 0x1412910 (0x1413d20 real; 0x28cb150,
//     0x28cebc0 stubbed)
//   0x14125e0 OnEnter (0x142aa10, 0x1413870, State::OnEnter, 0x1413b90 real; 0x34d2e50, 0x119f190, 0x119e1c0,
//     0x29ba760, AnimGraph_Request, 0x28ce590, 0x29b9ef0 stubbed)
//   0x142c910 motion with 0x142bfe0 / 0x142c2a0 (Mat4_Mul, BasisFromDirectionPos, RotateVector real; 0x28cc750,
//     0x28cc700, 0x28cbd60, 0x28c8f30, MoverStandard_Move stubbed), 0x142c730 step (0x29bd7b0, 0xaac7a0, 0xab51d0,
//     0xab25e0, Anim_JointMatrix stubbed), 0x1412c50 rays (the collision results, the query object and
//     Coll_IssueRay stubbed), the batches 0x14129e0 / 0x1412a70, OnExit 0x1412750 (0x3674a80, [cache+0xa8],
//     0x119e140, 0x119e210 stubbed), the event callback 0x142b8a0
//   TransitionAnimToWallRun 0x112b2b0 (the request ctor 0x1412ae0 and setters 0x14140a0 / 0x142c670 / 0x142c6a0 /
//     0x1412bc0 real; 0xf50970, 0x28a8970, 0x34d2ea0, 0x35361d0, 0x3535ac0, 0x3535fd0, 0x3535910 and the request
//     slot stubbed)
// Needs the game files. Usage: wallrun_animto_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <tuple>
#include <vector>

#include "msm2/wallrun_animto.h"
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

// NaNs with random payloads and signs, so operand order shows in which one survives. In a storm (one case in
// ten) NaNs are common in every input, matrices included, so two NaNs meet in one operation.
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
    for (float* f : {&v.x, &v.y, &v.z})
      if (r.chance(30)) *f = nan(r);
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
      for (float* f : {&row.x, &row.y, &row.z})
        if (r.chance(10)) *f = nan(r);
  return m;
}
Quat quat(Rng& r) {
  if (r.chance(15)) return {0, 0, 0, 1};
  const Vec3 a = unit(r);
  const float h = r.uni(-1.6f, 1.6f), s = std::sin(h);
  Quat q{a.x * s, a.y * s, a.z * s, std::cos(h)};
  if (r.chance(3)) q.x = ext(r);
  return q;
}
const Mat4 kIdent = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

enum Call : uint32_t {
  kResolve, kEntity, kRefEntity, kAttach, kFlagsSet, kFlagsClear, kDetach, kBaseExit, kA8, kPos, kWallInfo,
  kAnimReq, kRate, kLayer, kGraphVar, kAnimTime, kAnimSpeed, kAnimLen, kRoot, kFacing, kClipFind, kClipRelease,
  kRange, kClipTr, kActorEvent, kBone, kEvents, kLinePrepare, kLineById, kLineStart, kLineTarget, kLineRelease, kJoint,
  kRaysDone, kCollResult, kCollPos, kRay, kMove, kHunt, kRef, kPoint, kDir, kPointRef, kDirRef, kRequest
};

struct RayResult {
  Vec3 pos;
};

struct Ctx {
  std::vector<uint8_t> log[2];
  const uint8_t* base = nullptr;
  const void* self = nullptr;
  alignas(16) uint8_t cache[0x300] = {}, actor[0x90] = {}, actor_x[0x80] = {}, graph[0x560] = {}, clip[0x410] = {},
                      went[0x10] = {}, tent[0x10] = {}, mover[2][0x160] = {}, a8[0x10] = {}, lines[0x20] = {},
                      skel[0x10] = {}, world[0x10] = {}, filter[0x10] = {}, tm[0x720] = {}, ssm[0x10] = {},
                      ev[0x140] = {};
  alignas(16) uint8_t probe[sizeof(WallRunProbe)] = {};
  alignas(16) float wxf[0x20] = {}, txf[0x20] = {};
  alignas(16) Mat4 joint[2]{}, bone{};
  alignas(16) wallprobe::JumpHunt hunt{};
  const void* a8_vt[0x20] = {};
  const void* ssm_vt[0x20] = {};
  const void* ev_vt[0x4] = {};
  uint32_t wall_h = 0, tgt_h = 0, clip_id = 0, play_id = 0, last_id = 0, ik_next = 0, ev_hash = 0;
  uint64_t wall_ref = 0, tgt_ref = 0;
  bool has_actor_m = false, has_went = false, has_wxf = false, has_tent = false, has_txf = false, has_clip = false;
  bool has_a8 = false, has_lines = false, has_line_id = false, has_mover = false, face_ok = false, rays_ready = false;
  bool r_request = false;
  Vec3 pos{}, face_out{}, clip_tr{};
  WallRunAnimToRoot roots[3]{};
  int n_root[2] = {};
  float anim_t = 0, anim_speed = 0, anim_len = 0, range = 0, ev_start = 0, ev_end = 0;
  uint32_t ray_h[3] = {};
  bool res_ok[3] = {};
  RayResult res[3] = {};
  uint32_t rays[2] = {};
  uint8_t* ray_q = nullptr;
  int ray_q_state = 0;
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
  c.n_root[0] = c.n_root[1] = 0;
  c.rays[0] = c.rays[1] = 0;
}

uint32_t resolve_of(uint64_t ref) { return uint32_t(ref >> 7); }
uint8_t* entity_of(uint32_t h) {
  if (h == c.wall_h) return c.has_went ? c.went : nullptr;
  if (h == c.tgt_h) return c.has_tent ? c.tent : nullptr;
  return nullptr;
}
uint8_t* ref_entity(uint64_t ref) {
  if (ref == c.tgt_ref) return c.has_tent ? c.tent : nullptr;
  if (ref == c.wall_ref) return c.has_went ? c.went : nullptr;
  return nullptr;
}
uint32_t entity_tag(const void* e) { return e == c.went ? 1 : e == c.tent ? 2 : 0; }
uint64_t ref_of(const void* e) { return e == c.went ? c.wall_ref : e == c.tent ? c.tgt_ref : 0; }
bool xform_of(const uint8_t* e, Mat4* m, Vec3* s) {
  if (!e) return false;
  const uint8_t* x = get<const uint8_t*>(e);
  if (!x) return false;
  std::memcpy(m, x, sizeof *m);
  std::memcpy(s, x + 0x70, sizeof *s);
  return true;
}
const void* clip_by_id(uint32_t id) { return c.has_clip && id == c.clip_id ? c.clip : nullptr; }
uint32_t probe_id(uint32_t anim) { return anim * 0x9e3779b9u; }
uint32_t clip_tag(const void* clip) { return clip == c.clip ? 1 : 0; }
uint32_t line_tag(const void* lines) { return lines == c.lines ? 1 : 0; }
uint32_t actor_xf_tag() { return c.has_actor_m && c.actor_x[0x5f] == 0 ? 1 : 0; }
uint32_t field(const void* p) { return uint32_t(static_cast<const uint8_t*>(p) - static_cast<const uint8_t*>(c.self)); }
const RayResult* result_of(uint32_t h) {
  for (int k = 0; k < 3; ++k)
    if (c.ray_h[k] == h) return c.res_ok[k] ? &c.res[k] : nullptr;
  return nullptr;
}
const Mat4& joint_of(uint32_t joint) {
  need(joint == 0xa8a6e397 || joint == 0xbb15a07f);
  return c.joint[joint == 0xbb15a07f];
}
void mover_flag(uint8_t* m, bool on) {
  uint32_t f = get<uint32_t>(m + 0x154);
  f = on ? f | 1 : f & ~1u;
  std::memcpy(m + 0x154, &f, 4);
}
// Some function of the vector and the entity or reference, the same on both sides.
Vec3 to_entity(const Vec3& v, const uint8_t* e, float k) {
  const float s = float(entity_tag(e)) + k;
  return {v.y * s, v.z - s, v.x + 2.0f * s};
}
Vec3 to_ref(const Vec3& v, uint64_t ref, float k) {
  const float s = float(ref & 0xff) + k;
  return {v.z * s, v.x - s, v.y + s};
}
// The request without the bytes the constructors leave unwritten.
void log_request(int who, const void* q) {
  uint8_t b[sizeof(WallRunAnimToRequest)];
  std::memcpy(b, q, sizeof b);
  std::memset(b + 0x1d, 0, 4);
  b[0x23] = 0;
  b[0x7b] = 0;
  call(who, kRequest), put_bytes(who, b, sizeof b);
}

struct Port final : WallRunAnimToCalls {
  uint32_t ResolveHandle(uint64_t ref) override {
    call(0, kResolve), val(0, ref);
    return resolve_of(ref);
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* s) override {
    call(0, kEntity), val(0, handle);
    return xform_of(entity_of(handle), m, s);
  }
  bool RefTransform(uint64_t ref, Mat4* m, Vec3* s) override {
    call(0, kRefEntity), val(0, ref);
    return xform_of(ref_entity(ref), m, s);
  }
  void MoverWallAttach(uint32_t handle) override { call(0, kAttach), val(0, handle); }
  void MoverFlagsSet() override { call(0, kFlagsSet); }
  void BaseExit() override { call(0, kBaseExit); }
  void ExitA8() override {
    if (c.has_a8) call(0, kA8), val(0, 4u);
  }
  void MoverWallDetach() override { call(0, kDetach), val(0, uint8_t(1)); }
  void MoverFlagsClear() override { call(0, kFlagsClear); }
  void MoverAnimDriven(bool on) override {
    if (c.has_mover) mover_flag(c.mover[0], on);
  }
  Vec3 ActorPosition() override {
    call(0, kPos);
    return c.pos;
  }
  const Mat4* ActorMatrix() override { return c.has_actor_m ? reinterpret_cast<const Mat4*>(c.actor_x) : nullptr; }
  void WallInfo(const Vec3& n, const Vec3& v) override { call(0, kWallInfo), val(0, n), val(0, v); }
  void AnimRequest(uint32_t anim) override { call(0, kAnimReq), val(0, anim), val(0, 0u), val(0, -1.0f), val(0, 0ull); }
  void AnimRate(float rate) override { call(0, kRate), val(0, rate), val(0, 0u); }
  void GraphVar(uint32_t hash, float v) override { call(0, kLayer), val(0, 0u), call(0, kGraphVar), val(0, hash), val(0, v); }
  float AnimTime() override {
    call(0, kAnimTime);
    return c.anim_t;
  }
  float AnimSpeed() override {
    call(0, kAnimSpeed);
    return c.anim_speed;
  }
  float AnimLength() override {
    call(0, kAnimLen);
    return c.anim_len;
  }
  WallRunAnimToRoot RootMotion(float from, float to) override {
    call(0, kRoot), val(0, from), val(0, to);
    return c.roots[c.n_root[0]++ % 3];
  }
  Vec3 FrameDelta() override { return get<Vec3>(c.graph + 0x54c); }
  bool Facing(Vec3* facing, const Vec3& dir) override {
    call(0, kFacing), val(0, *facing), val(0, dir), val(0, 100000.0f), val(0, 0.0f), val(0, 1e30f);
    val(0, uint16_t(0x100)), val(0, uint8_t(1));
    *facing = c.face_out;
    return c.face_ok;
  }
  const void* ClipFind(uint32_t anim) override {
    call(0, kClipFind), val(0, anim);
    c.last_id = probe_id(anim);
    return clip_by_id(c.last_id);
  }
  float ClipLength(const void* clip) override { return get<float>(static_cast<const uint8_t*>(clip) + 0x400); }
  float ConfigRange(const void* clip, uint32_t hash) override {
    call(0, kRange), val(0, clip_tag(clip)), val(0, hash);
    return c.range;
  }
  Vec3 ClipTranslation(const void* clip, float t) override {
    call(0, kClipTr), val(0, clip_tag(clip)), val(0, 0.0f), val(0, t);
    return c.clip_tr;
  }
  void ClipRelease() override { call(0, kClipRelease), val(0, c.last_id); }
  const void* PlayingClip() override { return clip_by_id(c.play_id); }
  float ActorEvent(uint32_t hash) override {
    call(0, kActorEvent), val(0, hash);
    return hash == 0x2bb08463 ? c.ev_start : c.ev_end;
  }
  Mat4 BoneMatrix(const void* clip, float t) override {
    call(0, kBone), val(0, clip_tag(clip)), val(0, actor_xf_tag()), val(0, t), val(0, 0xbc899af4u);
    return c.bone;
  }
  void RegisterEvents() override {
    for (uint32_t type : {0xba461d0u, 0xba461e8u}) {
      call(0, kEvents), val(0, uint64_t(0x142b8a0)), val(0, get<uint64_t>(c.base + type)), val(0, 0x10101u);
    }
  }
  const void* LineCache() override { return c.has_lines ? c.lines : nullptr; }
  uint32_t LineComponentId(const void* lines) override { return get<uint32_t>(static_cast<const uint8_t*>(lines) + 0x1c); }
  void LinePrepare(const void* lines) override { call(0, kLinePrepare), val(0, line_tag(lines)); }
  const void* LineById(uint32_t id) override {
    call(0, kLineById), val(0, id);
    return c.has_line_id ? c.lines : nullptr;
  }
  void LineStart(const void* lines, uint32_t* h, bool hand) override {
    call(0, kLineStart), val(0, line_tag(lines)), val(0, field(h)), val(0, *h), val(0, 3u), val(0, uint32_t(hand));
    val(0, 0ull), val(0, 0u), val(0, 0u);
    *h = c.ik_next + hand;
  }
  void LineTarget(const void* lines, uint32_t h, const Vec3& p) override {
    call(0, kLineTarget), val(0, line_tag(lines)), val(0, h), val(0, p);
  }
  void LineRelease(const void* lines, uint32_t* h) override {
    call(0, kLineRelease), val(0, line_tag(lines)), val(0, field(h)), val(0, *h), val(0, 0u), val(0, 0u);
    *h = ~*h;
  }
  float JointHeight(uint32_t joint) override {
    call(0, kJoint), val(0, joint);
    return Mul(joint_of(joint), *reinterpret_cast<const Mat4*>(c.actor_x)).r[3].y;
  }
  bool RaysDone(const uint32_t* h) override {
    call(0, kRaysDone), val(0, field(h)), val(0, h[0]), val(0, h[1]), val(0, h[2]);
    return c.rays_ready;
  }
  const void* RayResult(uint32_t* h) override {
    call(0, kCollResult), val(0, field(h)), val(0, *h);
    const void* r = result_of(*h);
    *h = 0xffff;
    return r;
  }
  Vec3 RayHit(const void* res) override {
    call(0, kCollPos), val(0, uint32_t(static_cast<const ::RayResult*>(res) - c.res));
    return static_cast<const ::RayResult*>(res)->pos;
  }
  void IssueRays(const Vec3& from, const Vec3 (&to)[3], uint32_t (&h)[3]) override {
    for (int k = 0; k < 3; ++k) {
      call(0, kRay), val(0, from), val(0, to[k]);
      h[k] = 0x5000 + c.rays[0]++;
    }
  }
  const WallRunProbe& Probe() override { return *reinterpret_cast<const WallRunProbe*>(c.probe); }
  void Move(const Vec3& disp, const Vec3& facing, bool flag) override {
    call(0, kMove), val(0, disp), val(0, facing), val(0, uint8_t(flag)), val(0, uint8_t(0));
  }
};

struct TransitionPort final : WallRunAnimToTransitionCalls {
  const wallprobe::JumpHunt& Hunt() override {
    call(0, kHunt);
    return c.hunt;
  }
  const uint8_t* entity(uint32_t key) {
    call(0, kEntity), val(0, key);
    return entity_of(key);
  }
  uint64_t EntityRef(uint32_t key) override {
    const uint8_t* e = entity(key);
    call(0, kRef), val(0, entity_tag(e));
    return ref_of(e);
  }
  Vec3 PointToEntity(const Vec3& p, uint32_t key) override {
    const uint8_t* e = entity(key);
    call(0, kPoint), val(0, p);
    return to_entity(p, e, 3.25f);
  }
  Vec3 DirToEntity(const Vec3& v, uint32_t key) override {
    const uint8_t* e = entity(key);
    call(0, kDir), val(0, v);
    return to_entity(v, e, 1.5f);
  }
  Vec3 PointToRef(const Vec3& p, uint64_t ref) override {
    call(0, kPointRef), val(0, ref), val(0, p);
    return to_ref(p, ref, 2.5f);
  }
  Vec3 DirToRef(const Vec3& v, uint64_t ref) override {
    call(0, kDirRef), val(0, ref), val(0, v);
    return to_ref(v, ref, 0.75f);
  }
  bool Request(const WallRunAnimToRequest& q) override {
    log_request(0, &q);
    return c.r_request;
  }
};

// Originals' stubs.
MSABI uint32_t* s_resolve(const uint64_t* ref, uint32_t* out) {
  call(1, kResolve), val(1, *ref);
  *out = resolve_of(*ref);
  return out;
}
MSABI uint8_t* s_entity(const uint32_t* h) {
  call(1, kEntity), val(1, *h);
  return entity_of(*h);
}
MSABI uint8_t* s_ref_entity(const uint64_t* ref) {
  call(1, kRefEntity), val(1, *ref);
  return ref_entity(*ref);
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
MSABI void s_base_exit(const void* self) {
  need(self == c.self);
  call(1, kBaseExit);
}
MSABI void s_a8(const void* o, uint32_t v) {
  need(o == c.a8);
  call(1, kA8), val(1, v);
}
MSABI const Vec3* s_pos(const void* self) {
  need(self == c.self);
  call(1, kPos);
  return &c.pos;
}
MSABI void s_wall_info(const void* actor, const Vec3* n, const Vec3* v, const void* z) {
  need(actor == c.actor && z == nullptr);
  call(1, kWallInfo), val(1, *n), val(1, *v);
}
MSABI void s_anim_req(const void* g, void*, uint32_t anim, uint32_t z, float f, uint64_t z2) {
  need(g == c.graph);
  call(1, kAnimReq), val(1, anim), val(1, z), val(1, f), val(1, z2);
}
MSABI void s_rate(const void* g, float rate, uint32_t z) {
  need(g == c.graph);
  call(1, kRate), val(1, rate), val(1, z);
}
MSABI void* s_layer(const void* g, uint32_t z) {
  need(g == c.graph);
  call(1, kLayer), val(1, z);
  return nullptr;
}
MSABI void s_graph_var(const void* g, uint32_t hash, float v) {
  need(g == c.graph);
  call(1, kGraphVar), val(1, hash), val(1, v);
}
MSABI float s_anim_time(const void* g, uint32_t z) {
  need(g == c.graph && z == 0);
  call(1, kAnimTime);
  return c.anim_t;
}
MSABI float s_anim_speed(const void* g, uint32_t z) {
  need(g == c.graph && z == 0);
  call(1, kAnimSpeed);
  return c.anim_speed;
}
MSABI float s_anim_len(const void* g, uint32_t z) {
  need(g == c.graph && z == 0);
  call(1, kAnimLen);
  return c.anim_len;
}
MSABI uint8_t* s_root(const void* g, uint8_t* out, float from, float to) {
  need(g == c.graph);
  call(1, kRoot), val(1, from), val(1, to);
  const WallRunAnimToRoot& R = c.roots[c.n_root[1]++ % 3];
  std::memcpy(out + 4, &R.q, sizeof R.q);
  std::memcpy(out + 0x14, &R.t, sizeof R.t);
  return out;
}
MSABI bool s_facing(const void* g, Vec3* facing, const uint8_t* d) {
  need(g == c.graph);
  call(1, kFacing), val(1, *facing), val(1, get<Vec3>(d)), val(1, get<float>(d + 0xc)), val(1, get<float>(d + 0x10));
  val(1, get<float>(d + 0x14)), val(1, get<uint16_t>(d + 0x18)), val(1, d[0x1a]);
  *facing = c.face_out;
  return c.face_ok;
}
MSABI uint32_t* s_clip_probe(const void* g, uint32_t* out, uint32_t anim, uint32_t z) {
  need(g == c.graph && z == 0);
  call(1, kClipFind), val(1, anim);
  *out = probe_id(anim);
  return out;
}
MSABI const void* s_registry(const uint8_t* reg, uint32_t id) {
  need(reg == c.base + 0xba9da60);
  return clip_by_id(id);
}
MSABI void s_clip_release(const void* g, uint32_t id) {
  need(g == c.graph);
  call(1, kClipRelease), val(1, id);
}
MSABI float s_range(const void* actor, const void* clip, uint32_t hash) {
  need(actor == c.actor);
  call(1, kRange), val(1, clip_tag(clip)), val(1, hash);
  return c.range;
}
MSABI void s_clip_tr(const void* g, const void* clip, uint8_t* out, float z, float t) {
  need(g == c.graph);
  call(1, kClipTr), val(1, clip_tag(clip)), val(1, z), val(1, t);
  std::memcpy(out + 0x14, &c.clip_tr, sizeof c.clip_tr);
}
MSABI uint32_t* s_handle_get(const uint8_t* p, uint32_t* h, uint32_t z) {
  need(p == c.graph + 0x70 && z == 0);
  *h = c.play_id;
  return h;
}
MSABI float s_actor_event(const void* actor, uint32_t hash, uint32_t z) {
  need(actor == c.actor && z == 0);
  call(1, kActorEvent), val(1, hash);
  return hash == 0x2bb08463 ? c.ev_start : c.ev_end;
}
MSABI const void* s_skel() { return c.skel; }
MSABI Mat4* s_bone(const void* clip, Mat4* out, const void* xf, float t, uint32_t hash, const void* skel) {
  need(skel == c.skel && (xf == nullptr || xf == c.actor_x));
  need(std::memcmp(out, &kIdent, sizeof kIdent) == 0);
  call(1, kBone), val(1, clip_tag(clip)), val(1, uint32_t(xf != nullptr)), val(1, t), val(1, hash);
  *out = c.bone;
  return out;
}
MSABI void s_events(const void* self, const uint8_t* desc) {
  need(self == c.self);
  call(1, kEvents), val(1, get<uint64_t>(desc) - uint64_t(c.base)), val(1, get<uint64_t>(desc + 0x18));
  val(1, get<uint32_t>(desc + 0x28));
}
MSABI void s_line_prepare(const void* lines) { call(1, kLinePrepare), val(1, line_tag(lines)); }
MSABI const void* s_line_by_id(const uint32_t* id) {
  call(1, kLineById), val(1, *id);
  return c.has_line_id ? c.lines : nullptr;
}
MSABI void s_line_start(const void* lines, uint32_t* h, uint32_t a, uint32_t hand, uint64_t b, uint32_t d, uint32_t e) {
  need(hand < 2);
  call(1, kLineStart), val(1, line_tag(lines)), val(1, field(h)), val(1, *h), val(1, a), val(1, hand), val(1, b), val(1, d);
  val(1, e);
  *h = c.ik_next + hand;
}
MSABI void s_line_target(const void* lines, uint32_t h, const Vec3* p) {
  call(1, kLineTarget), val(1, line_tag(lines)), val(1, h), val(1, *p);
}
MSABI void s_line_release(const void* lines, uint32_t* h, uint32_t a, uint32_t b) {
  call(1, kLineRelease), val(1, line_tag(lines)), val(1, field(h)), val(1, *h), val(1, a), val(1, b);
  *h = ~*h;
}
MSABI const Mat4* s_joint(const void* skel, Mat4*, uint32_t joint) {
  need(skel == c.actor_x);
  call(1, kJoint), val(1, joint);
  return &joint_of(joint);
}
MSABI bool s_rays_done(const uint32_t* h) {
  call(1, kRaysDone), val(1, field(h)), val(1, h[0]), val(1, h[1]), val(1, h[2]);
  return c.rays_ready;
}
MSABI const void* s_coll_result(uint32_t* h) {
  call(1, kCollResult), val(1, field(h)), val(1, *h);
  const void* r = result_of(*h);
  *h = 0xffff;
  return r;
}
MSABI const Vec3* s_coll_pos(const RayResult* res, uint32_t z) {
  need(z == 0);
  call(1, kCollPos), val(1, uint32_t(res - c.res));
  return &res->pos;
}
MSABI void* s_rq_ctor(uint8_t* q, uint32_t kind) {
  need(kind == 3 && c.ray_q_state == 0);
  std::memset(q, 0xff, 0x20);
  c.ray_q = q, c.ray_q_state = 1;
  return q;
}
MSABI const void* s_rq_filter(const void* actor) {
  need(actor == c.actor);
  return c.filter;
}
MSABI void s_rq_filter_set(uint8_t* q, const void* f) {
  need(q == c.ray_q && c.ray_q_state == 1 && f == c.filter);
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
  need(std::strcmp(name, "void __cdecl Hero::HeroStateWallRunAnimToWallRun::UpdateRopeProbe(void)") == 0);
  call(1, kRay), val(1, *from), val(1, *to);
  *out = 0x5000 + c.rays[1]++;
  return out;
}
MSABI void s_move(const void* m, const Vec3* disp, const Vec3* facing, uint8_t flag, uint8_t z) {
  need(m == c.mover[1]);
  call(1, kMove), val(1, *disp), val(1, *facing), val(1, flag), val(1, z);
}
MSABI uint32_t s_ev_hash(const void* ev) {
  need(ev == c.ev);
  return c.ev_hash;
}
// Transition stubs.
MSABI const uint8_t* s_hunt(const void* W) {
  need(W == c.probe);
  call(1, kHunt);
  return reinterpret_cast<const uint8_t*>(&c.hunt) + 0x48;
}
MSABI void s_from_entity(uint64_t* ref, const uint8_t* e) {
  call(1, kRef), val(1, entity_tag(e));
  *ref = ref_of(e);
}
MSABI Vec3* s_point(Vec3* out, const Vec3* p, const uint8_t* e) {
  call(1, kPoint), val(1, *p);
  *out = to_entity(*p, e, 3.25f);
  return out;
}
MSABI Vec3* s_dir(Vec3* out, const Vec3* v, const uint8_t* e) {
  call(1, kDir), val(1, *v);
  *out = to_entity(*v, e, 1.5f);
  return out;
}
MSABI Vec3* s_point_ref(Vec3* out, const Vec3* p, const uint64_t* ref) {
  call(1, kPointRef), val(1, *ref), val(1, *p);
  *out = to_ref(*p, *ref, 2.5f);
  return out;
}
MSABI Vec3* s_dir_ref(Vec3* out, const Vec3* v, const uint64_t* ref) {
  call(1, kDirRef), val(1, *ref), val(1, *v);
  *out = to_ref(*v, *ref, 0.75f);
  return out;
}
MSABI bool s_request(const void* ssm, const uint8_t* cls, const uint8_t* q) {
  need(ssm == c.ssm && cls == c.base + 0xb25d4a0);
  log_request(1, q);
  return c.r_request;
}

// Actor, wall entity and target entity.
void random_world(Rng& r) {
  c.has_actor_m = r.chance(90);
  const Mat4 am = rot(r);
  for (auto& b : c.actor_x) b = uint8_t(r.next());
  std::memcpy(c.actor_x, &am, sizeof am);
  c.actor_x[0x5f] = r.chance(70) ? 0 : uint8_t(r.next());
  put_ptr(c.actor, c.has_actor_m ? c.actor_x : nullptr);

  c.wall_h = uint32_t(r.next()) | 1;
  c.tgt_h = c.wall_h ^ 2;
  c.wall_ref = r.next() | 1;
  c.tgt_ref = c.wall_ref ^ 2;
  for (auto [xf, has_e, has_x, e] : {std::tuple{c.wxf, &c.has_went, &c.has_wxf, c.went},
                                     std::tuple{c.txf, &c.has_tent, &c.has_txf, c.tent}}) {
    *has_e = r.chance(85);
    *has_x = r.chance(90);
    const Mat4 m = rot(r);
    std::memcpy(xf, &m, sizeof m);
    for (int j = 0; j < 3; ++j) xf[0x1c + j] = r.chance(5) ? ext(r) : r.chance(30) ? 1.0f : r.uni(0.2f, 3.0f);
    put_ptr(e, *has_x ? xf : nullptr);
  }
  c.pos = ext3(r, {am.r[3].x + r.uni(-2, 2), am.r[3].y + r.uni(-3, 1), am.r[3].z + r.uni(-2, 2)});
}

float random_t(Rng& r) {
  if (r.chance(5)) return ext(r);
  if (r.chance(10)) return r.uni(-0.2f, 1.6f);
  return r.uni(0, 1.5f);
}

void random_proc(Rng& r, WallRunAnimTo& p) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof p]>(p)) b = uint8_t(r.next());
  put_ptr(reinterpret_cast<uint8_t*>(&p), c.base + 0x546bd68);
  p.actor = uint64_t(c.actor);
  p.cache = uint64_t(c.cache);
  p.wall_handle = r.chance(85) ? c.wall_h : uint32_t(r.next());
  p.target_ref = r.chance(85) ? c.tgt_ref : r.next();
  p.to_world = r.chance(10) ? kIdent : rot(r);
  p.to_local = r.chance(80) ? Inverse(p.to_world) : rot(r);
  p.target_m = r.chance(10) ? kIdent : rot(r);
  p.target_inv = r.chance(80) ? Inverse(p.target_m) : rot(r);
  const Mat4& a = *reinterpret_cast<const Mat4*>(c.actor_x);
  const Vec3 at = {a.r[3].x, a.r[3].y, a.r[3].z};
  p.target = ext3(r, {at.x + r.uni(-6, 6), at.y + r.uni(-1, 6), at.z + r.uni(-6, 6)});
  if (r.chance(3)) p.target = at;
  p.dir = ext3(r, unit(r));
  if (r.chance(5)) p.dir = {0, p.dir.y, 0};
  p.pos = ext3(r, {at.x + r.uni(-1, 1), at.y + r.uni(-1, 1), at.z + r.uni(-1, 1)});
  p.normal = ext3(r, unit(r));
  p.fwd = ext3(r, unit(r));
  for (Vec3* v : {&p.l_target, &p.l_dir, &p.l_pos, &p.l_normal, &p.l_fwd, &p.l_vel, &p.l_ray_vel, &p.l_ray_n})
    *v = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
  p.bone_inv = r.chance(20) ? kIdent : rot(r);
  p.start = r.chance(15) ? -1.0f : random_t(r);
  p.end = r.chance(5) ? ext(r) : p.start + r.uni(0, 1);
  p.done = r.chance(80) ? 0 : uint8_t(r.next());
  p.side_step = r.chance(50) ? 0 : r.chance(80) ? 1 : uint8_t(r.next());
  p.line_comp = uint32_t(r.next());
  p.lines[0] = uint32_t(r.next()), p.lines[1] = uint32_t(r.next());
  p.grab = r.chance(50) ? 0xff : uint8_t(r.next());
  p.release = r.chance(50) ? 0xff : uint8_t(r.next());
  for (int k = 0; k < 3; ++k) p.ray[k] = r.chance(90) ? 0x7000 + uint32_t(k) : uint32_t(r.next());
  p.ray_vel = ext3(r, unit(r));
  if (r.chance(10)) p.ray_vel.y = near(r, 0.9f);
  p.ray_n = ext3(r, unit(r));
  p.hit = ext3(r, {at.x + r.uni(-3, 3), at.y + r.uni(-1, 3), at.z + r.uni(-3, 3)});
  p.rays_done = r.chance(70) ? 0 : uint8_t(r.next());
  p.time_scale = r.chance(10) ? nan(r) : r.chance(50) ? 1.0f : maybe(r, r.uni(0, 2));
  static const uint8_t kFlags[] = {0, 1, 2, 3, 0x81, 0xfd};
  p.batch_flags = r.chance(80) ? 1 : kFlags[r.next() % 6];
}

void random_engine(Rng& r, const WallRunAnimTo& p) {
  switch (r.next() % 6) {
    case 0: c.anim_t = near(r, p.start); break;
    case 1: c.anim_t = near(r, p.end); break;
    case 2: c.anim_t = r.chance(50) ? ext(r) : r.uni(-0.2f, 0.2f); break;
    default: c.anim_t = r.uni(0, 1.5f); break;
  }
  c.anim_speed = maybe(r, r.chance(50) ? 1.0f : r.uni(0.5f, 1.5f));
  c.anim_len = maybe(r, r.uni(0.1f, 2.0f));
  for (auto& R : c.roots) {
    R.f0 = uint32_t(r.next());
    R.q = quat(r);
    R.t = ext3(r, {r.uni(-2, 2), r.uni(-1, 3), r.uni(-2, 2)});
    if (r.chance(10)) R.t = {r.uni(-1e-3f, 1e-3f), r.uni(-1e-3f, 1e-3f), r.uni(-1e-3f, 1e-3f)};
  }
  Vec3 d = ext3(r, {r.uni(-0.3f, 0.3f), r.uni(-0.3f, 0.3f), r.uni(-0.3f, 0.3f)});
  if (r.chance(10)) d = {-c.roots[0].t.x, -c.roots[0].t.y, -c.roots[0].t.z};
  if (r.chance(5)) d = {0, d.y, 0};
  std::memcpy(c.graph + 0x54c, &d, sizeof d);
  c.face_out = ext3(r, unit(r));
  c.face_ok = r.chance(50);
  WallRunProbe& W = *reinterpret_cast<WallRunProbe*>(c.probe);
  W.valid = r.chance(30) ? 0 : uint8_t(r.next() | 1);
  W.normal = ext3(r, unit(r));
  if (r.chance(10)) W.normal = {0, 1, 0};
  W.point = ext3(r, {c.pos.x + r.uni(-1, 1), c.pos.y + r.uni(-1, 1), c.pos.z + r.uni(-1, 1)});
  c.has_clip = r.chance(85);
  const float len = maybe(r, r.uni(0.1f, 2.0f));
  std::memcpy(c.clip + 0x400, &len, 4);
  c.range = r.chance(20) ? -r.uni(0, 1) : maybe(r, r.uni(0, 1.5f));
  c.clip_tr = ext3(r, {r.uni(-3, 3), r.uni(-1, 4), r.uni(-3, 3)});
  if (r.chance(5)) c.clip_tr = {0, 0, 0};
  c.ev_start = r.chance(15) ? (r.chance(50) ? -1.0f : near(r, 1e-4f)) : random_t(r);
  c.ev_end = r.chance(20) ? -r.uni(0, 1) : random_t(r);
  c.bone = rot(r);
  if (r.chance(3)) c.bone.r[3].y = ext(r);
  c.has_lines = r.chance(85);
  put_ptr(c.cache + 0x2e8, c.has_lines ? c.lines : nullptr);
  const uint32_t line_id = uint32_t(r.next());
  std::memcpy(c.lines + 0x1c, &line_id, 4);
  c.has_line_id = r.chance(85);
  c.ik_next = uint32_t(r.next());
  for (auto& j : c.joint) j = rot(r);
  if (r.chance(10)) c.joint[1] = c.joint[0];
  c.rays_ready = r.chance(50);
  for (int k = 0; k < 3; ++k) {
    c.ray_h[k] = 0x7000 + uint32_t(k);
    c.res_ok[k] = r.chance(50);
    c.res[k].pos = ext3(r, {c.pos.x + r.uni(-5, 5), c.pos.y + r.uni(-1, 5), c.pos.z + r.uni(-5, 5)});
  }
  c.has_a8 = r.chance(80);
  put_ptr(c.cache + 0xa8, c.has_a8 ? c.a8 : nullptr);
  c.has_mover = true;
  for (auto& x : c.mover[1]) x = uint8_t(r.next());
  std::memcpy(c.mover[0], c.mover[1], sizeof c.mover[0]);
  put_ptr(c.cache + 0xf8, c.mover[1]);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_animto_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x34d2e50, (const void*)&s_resolve},       {0x28a8970, (const void*)&s_entity},
      {0x34d2d20, (const void*)&s_ref_entity},    {0x119f190, (const void*)&s_attach},
      {0x119e1c0, (const void*)&s_flags_set},     {0x119e210, (const void*)&s_flags_clear},
      {0x119e140, (const void*)&s_detach},        {0x3674a80, (const void*)&s_base_exit},
      {0x29ba760, (const void*)&s_pos},           {0xf331d0, (const void*)&s_wall_info},
      {0x28c7080, (const void*)&s_anim_req},      {0x28ce590, (const void*)&s_rate},
      {0x28cb150, (const void*)&s_layer},         {0x28cebc0, (const void*)&s_graph_var},
      {0x28cc750, (const void*)&s_anim_time},     {0x28cc700, (const void*)&s_anim_speed},
      {0x28cc330, (const void*)&s_anim_len},      {0x28cbd60, (const void*)&s_root},
      {0x28c8f30, (const void*)&s_facing},        {0x28ce180, (const void*)&s_clip_probe},
      {0x28b6720, (const void*)&s_registry},      {0x28cc150, (const void*)&s_clip_release},
      {0x3257000, (const void*)&s_range},         {0x28cbdd0, (const void*)&s_clip_tr},
      {0x28d2480, (const void*)&s_handle_get},    {0x3256ed0, (const void*)&s_actor_event},
      {0x2af4760, (const void*)&s_skel},          {0x28da300, (const void*)&s_bone},
      {0x29b9ef0, (const void*)&s_events},        {0x10ebfb0, (const void*)&s_line_prepare},
      {0x29bd7b0, (const void*)&s_line_by_id},      {0xaac7a0, (const void*)&s_line_start},
      {0xab51d0, (const void*)&s_line_target},      {0xab25e0, (const void*)&s_line_release},
      {0x2b15fe0, (const void*)&s_joint},         {0x2beead0, (const void*)&s_rays_done},
      {0x2beea10, (const void*)&s_coll_result},   {0x2bf1a40, (const void*)&s_coll_pos},
      {0x2bcdee0, (const void*)&s_rq_ctor},       {0x2be4170, (const void*)&s_rq_filter},
      {0x2bd6cd0, (const void*)&s_rq_filter_set}, {0x2bd6bc0, (const void*)&s_rq_actor},
      {0x2bd6b90, (const void*)&s_rq_dtor},       {0x2c006d0, (const void*)&s_ray},
      {0x35145b0, (const void*)&s_move},          {0xf50970, (const void*)&s_hunt},
      {0x34d2ea0, (const void*)&s_from_entity},   {0x35361d0, (const void*)&s_point},
      {0x3535ac0, (const void*)&s_dir},           {0x3535fd0, (const void*)&s_point_ref},
      {0x3535910, (const void*)&s_dir_ref},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  // The identity 0x14a019980 and the event types are filled at game start.
  std::memcpy(&o.exe.ref<float>(0xa019980), &kIdent, sizeof kIdent);
  o.exe.ref<uint64_t>(0xba461d0) = 0x1111222233334444ull;
  o.exe.ref<uint64_t>(0xba461e8) = 0x5555666677778888ull;
  o.exe.ref<uint64_t>(0x9f57530) = uint64_t(c.world);
  const uint32_t type_id = 0x3c5a17e0;
  o.exe.ref<uint32_t>(0xb25d51c) = type_id;

  c.a8_vt[0x58 / 8] = (const void*)&s_a8;
  put_ptr(c.a8, c.a8_vt);
  c.ssm_vt[0x50 / 8] = (const void*)&s_request;
  put_ptr(c.ssm, c.ssm_vt);
  c.ev_vt[1] = (const void*)&s_ev_hash;
  put_ptr(c.ev, c.ev_vt);
  put_ptr(c.cache + 0x50, c.graph);
  put_ptr(c.cache + 0x290, c.probe);
  put_ptr(c.tm + 0x50, c.ssm);
  put_ptr(c.tm + 0x658, c.cache);

  auto o_frames = o.fn<MSABI void (*)(void*)>(0x14127b0);
  auto o_world = o.fn<MSABI void (*)(void*)>(0x142bc30);
  auto o_local = o.fn<MSABI void (*)(void*)>(0x142b910);
  auto o_basis = o.fn<MSABI Mat4* (*)(const void*, Mat4*)>(0x142ad30);
  auto o_rate = o.fn<MSABI float (*)(void*, uint32_t, float)>(0x142b2f0);
  auto o_clip = o.fn<MSABI void (*)(void*)>(0x142b630);
  auto o_gvar = o.fn<MSABI void (*)(void*, const void*)>(0x1412910);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x14125e0);
  auto o_motion = o.fn<MSABI void (*)(void*, float)>(0x142c910);
  auto o_step = o.fn<MSABI void (*)(void*, float)>(0x142c730);
  auto o_rays = o.fn<MSABI void (*)(void*)>(0x1412c50);
  auto o_batch1 = o.fn<MSABI void (*)(void* const*, int, float)>(0x14129e0);
  auto o_batch2 = o.fn<MSABI void (*)(void* const*, int, float)>(0x1412a70);
  auto o_exit = o.fn<MSABI void (*)(void*)>(0x1412750);
  auto o_event = o.fn<MSABI void (*)(void*, const void*)>(0x142b8a0);
  auto o_transition = o.fn<MSABI bool (*)(void*, const Vec3*, const Vec3*, uint32_t, float, float)>(0x112b2b0);

  Port port;
  TransitionPort tport;
  int n_done = 0, n_side = 0, n_direct = 0, n_wall = 0, n_grab = 0, n_issued = 0, n_hit = 0, n_far = 0, n_req = 0;
  int n_rate_hi = 0, n_rate_lo = 0, n_rate_mid = 0, n_bone = 0;
  auto has_call = [](Call kc) {
    for (size_t j = 0; j + 4 <= c.log[1].size(); ++j)
      if (get<uint32_t>(&c.log[1][j]) == kc) return true;
    return false;
  };

  for (int i = 0; i < n; ++i) {
    g_storm = r.chance(10);
    random_world(r);
    alignas(16) WallRunAnimTo p;
    random_proc(r, p);
    random_engine(r, p);

    // The frames, the conversions, the basis.
    {
      alignas(16) WallRunAnimTo a = p, b = p;
      clear_logs();
      o_frames(&a);
      AnimToFrames(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x14127b0 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x14127b0 calls", i);
      a = p, b = p;
      clear_logs();
      o_world(&a);
      AnimToWorld(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x142bc30 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x142bc30 calls", i);
      a = p, b = p;
      o_local(&a);
      AnimToLocal(b);
      k.eq_bytes(bytes(b), bytes(a), "0x142b910 processor", i);
      Mat4 ma;
      std::memset(&ma, 0x5a, sizeof ma);
      o_basis(&p, &ma);
      const Mat4 mb = AnimToBasis(p);
      k.eq_bytes(bytes(mb), bytes(ma), "0x142ad30 basis", i);
    }

    // The rate, the clip setup and the graph var.
    {
      const uint32_t anim = r.chance(50) ? 0x8f3b38a1u : 0x8c9a5be7u;
      c.clip_id = r.chance(85) ? probe_id(anim) : uint32_t(r.next());
      c.play_id = r.chance(80) ? c.clip_id : uint32_t(r.next());
      const float speed = r.chance(15) ? near(r, 1e-4f) : maybe(r, r.uni(0, 20));
      clear_logs();
      c.self = &p;
      const float ra = o_rate(&p, anim, speed);
      const float rb = AnimToRate(p, anim, speed, port);
      k.eq_u32(__builtin_bit_cast(uint32_t, rb), __builtin_bit_cast(uint32_t, ra), "0x142b2f0 rate", i);
      k.eq_bytes(c.log[0], c.log[1], "0x142b2f0 calls", i);
      n_rate_hi += ra == 1.25f;
      n_rate_lo += ra == FloatFromBits(0x3ea8f5c3) || ra == 0.5f;
      n_rate_mid += ra > 0.5f && ra < 1.25f && ra != 1.0f;

      alignas(16) WallRunAnimTo a = p, b = p;
      clear_logs();
      c.self = &a;
      o_clip(&a);
      c.self = &b;
      AnimToClip(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x142b630 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x142b630 calls", i);
      n_bone += has_call(kBone);

      clear_logs();
      o_gvar(&p, c.graph);
      AnimToGraphVar(p, port);
      k.eq_bytes(c.log[0], c.log[1], "0x1412910 calls", i);
    }

    // 0x14125e0 on a request from random bytes.
    {
      alignas(8) WallRunAnimToRequest q;
      for (auto& x : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) x = uint8_t(r.next());
      q.wall_ref = uint64_t(r.chance(85) ? c.wall_h : uint32_t(r.next())) << 7;
      q.target_ref = r.chance(85) ? c.tgt_ref : r.next();
      q.normal = ext3(r, unit(r));
      q.l_target = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
      q.l_dir = ext3(r, unit(r));
      q.l_vel = ext3(r, unit(r));
      q.anim = r.chance(50) ? 0x8f3b38a1u : 0x8c9a5be7u;
      q.speed = r.chance(15) ? near(r, 1e-4f) : maybe(r, r.uni(0, 20));
      q.rate_by_speed = r.chance(50) ? 0 : uint8_t(r.next() | 1);
      q.fwd_from_rays = r.chance(30) ? 0 : uint8_t(r.next() | 1);
      q.l_ray_n = ext3(r, unit(r));
      q.l_ray_vel = ext3(r, unit(r));
      if (r.chance(10)) q.l_ray_vel.y = near(r, 0.9f);
      c.clip_id = r.chance(85) ? probe_id(q.anim) : uint32_t(r.next());
      c.play_id = r.chance(80) ? c.clip_id : uint32_t(r.next());
      alignas(16) WallRunAnimTo a = p, b = p;
      clear_logs();
      c.self = &a;
      o_enter(&a, &q);
      c.self = &b;
      AnimToOnEnter(b, q, port);
      k.eq_bytes(bytes(b), bytes(a), "0x14125e0 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x14125e0 calls", i);
      k.eq_bytes(c.mover[0], c.mover[1], "0x14125e0 mover", i);
      if (r.chance(50)) {
        p = a;
        random_engine(r, p);
      }
    }

    // The motion and the step; the step's grab needs the skeleton.
    {
      const float dt = r.chance(g_storm ? 40 : 5) ? nan(r) : r.chance(3) ? ext(r) : r.uni(0, 0.05f);
      alignas(16) WallRunAnimTo a = p, b = p;
      clear_logs();
      c.self = &a;
      o_motion(&a, dt);
      c.self = &b;
      AnimToMotion(b, dt, port);
      k.eq_bytes(bytes(b), bytes(a), "0x142c910 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x142c910 calls", i);
      k.eq_bytes(c.mover[0], c.mover[1], "0x142c910 mover", i);
      if (a.done) {
        ++n_done;
        n_wall += reinterpret_cast<const WallRunProbe*>(c.probe)->valid != 0;
      } else {
        n_side += a.side_step != 0;
        n_direct += a.side_step == 0;
      }

      if (p.grab != 0xff) {
        c.has_actor_m = true;
        c.actor_x[0x5f] = 0;
        put_ptr(c.actor, c.actor_x);
      }
      a = p, b = p;
      clear_logs();
      c.self = &a;
      o_step(&a, dt);
      c.self = &b;
      AnimToStep(b, dt, port);
      k.eq_bytes(bytes(b), bytes(a), "0x142c730 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x142c730 calls", i);
      k.eq_bytes(c.mover[0], c.mover[1], "0x142c730 mover", i);
      n_grab += has_call(kLineTarget);
    }

    // The rays.
    {
      alignas(16) WallRunAnimTo a = p, b = p;
      clear_logs();
      c.self = &a;
      o_rays(&a);
      need(c.ray_q_state == 0);
      c.self = &b;
      AnimToRays(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1412c50 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1412c50 calls", i);
      n_issued += has_call(kRay);
      n_hit += has_call(kCollPos);
    }

    // Batch 1 over three copies with their own flags and time scales, one processor per call; then batch 2.
    {
      alignas(16) WallRunAnimTo a[3], b[3];
      void* ap[4] = {};
      const float dt = r.chance(g_storm ? 40 : 5) ? nan(r) : r.chance(3) ? ext(r) : r.uni(0, 0.05f);
      if (p.grab != 0xff) {
        c.has_actor_m = true;
        c.actor_x[0x5f] = 0;
        put_ptr(c.actor, c.actor_x);
      }
      for (int j = 0; j < 3; ++j) {
        a[j] = p;
        if (j) {
          a[j].time_scale = r.chance(g_storm ? 40 : 0) ? nan(r) : r.chance(50) ? 1.0f : r.uni(0, 2);
          static const uint8_t kFlags[] = {0, 1, 2, 3, 0x81, 0xfd};
          a[j].batch_flags = r.chance(70) ? 1 : kFlags[r.next() % 6];
          a[j].grab = 0xff;
        }
        b[j] = a[j];
        ap[j] = &a[j];
      }
      clear_logs();
      for (int j = 0; j < 3; ++j) {
        c.self = &a[j];
        o_batch1(&ap[j], 1, dt);
        need(c.ray_q_state == 0);
        c.self = &b[j];
        AnimToUpdate(b[j], dt, port);
      }
      for (int j = 0; j < 3; ++j) k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x14129e0 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x14129e0 calls", i);
      k.eq_bytes(c.mover[0], c.mover[1], "0x14129e0 mover", i);
      clear_logs();
      for (int j = 0; j < 3; ++j) {
        b[j] = a[j];
        c.self = &a[j];
        o_batch2(&ap[j], 1, dt);
        c.self = &b[j];
        AnimToRefresh(b[j], port);
      }
      for (int j = 0; j < 3; ++j) k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x1412a70 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1412a70 calls", i);
      p = a[0];
    }

    // 0x1412750 and the event callback.
    {
      alignas(16) WallRunAnimTo a = p, b = p;
      c.has_mover = r.chance(85);
      put_ptr(c.cache + 0xf8, c.has_mover ? c.mover[1] : nullptr);
      clear_logs();
      c.self = &a;
      o_exit(&a);
      c.self = &b;
      AnimToOnExit(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1412750 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1412750 calls", i);
      k.eq_bytes(c.mover[0], c.mover[1], "0x1412750 mover", i);

      static const uint32_t kHashes[] = {0xc2b52c3b, 0x430d2232};
      c.ev_hash = r.chance(80) ? kHashes[r.next() % 2] : uint32_t(r.next());
      c.ev[0x138] = uint8_t(r.next());
      a = p, b = p;
      o_event(&a, c.ev);
      AnimToEvent(b, c.ev_hash, c.ev[0x138]);
      k.eq_bytes(bytes(b), bytes(a), "0x142b8a0 processor", i);
    }

    // TransitionAnimToWallRun.
    {
      for (auto& x : reinterpret_cast<uint8_t(&)[sizeof c.hunt]>(c.hunt)) x = uint8_t(r.next());
      wallprobe::JumpHunt& h = c.hunt;
      h.ok = r.chance(80) ? uint8_t(r.next() | 1) : 0;
      h.maxDist = r.chance(20) ? near(r, 2.66f) : maybe(r, r.uni(0, 5));
      h.range = maybe(r, r.uni(0, 7));
      for (uint32_t* e : {&h.entity, &h.lastEntity})
        *e = r.chance(45) ? c.tgt_h : r.chance(45) ? c.wall_h : uint32_t(r.next());
      for (Vec3* v : {&h.normal2, &h.lastNormal}) *v = ext3(r, unit(r));
      for (Vec3* v : {&h.point2, &h.lastPoint}) *v = ext3(r, {r.uni(-50, 50), r.uni(0, 40), r.uni(-50, 50)});
      const Vec3 tm_pos = ext3(r, {r.uni(-50, 50), r.uni(0, 40), r.uni(-50, 50)});
      std::memcpy(c.tm + 0x710, &tm_pos, sizeof tm_pos);
      const Vec3 normal = ext3(r, unit(r));
      Vec3 vel = ext3(r, unit(r));
      if (r.chance(10)) vel = {-h.normal2.x, -h.normal2.y, -h.normal2.z};
      const uint32_t handle = r.chance(80) ? c.wall_h : uint32_t(r.next());
      const float speed = r.chance(20) ? near(r, r.chance(50) ? 14.0f : 24.0f) : maybe(r, r.uni(0, 30));
      const float time = r.uni(0, 1);
      c.r_request = r.chance(70);
      clear_logs();
      const bool ra = o_transition(c.tm, &normal, &vel, handle, speed, time);
      const bool rb = TransitionAnimToWallRun(tm_pos, normal, vel, handle, speed, type_id, tport);
      k.eq_u32(rb, ra, "0x112b2b0 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x112b2b0 calls", i);
      n_req += has_call(kRequest);
      n_far += has_call(kRequest) && h.maxDist > 2.66f;
    }
  }
  std::printf("rate: 1.25 %d, low clamp %d, between %d; start bone %d\n", n_rate_hi, n_rate_lo, n_rate_mid, n_bone);
  std::printf("motion: direct %d, side step %d, done %d (against the wall %d); web lines %d\n", n_direct, n_side, n_done,
              n_wall, n_grab);
  std::printf("rays: issued %d, hits %d; transition: requests %d (ladder %d)\n", n_issued, n_hit, n_req, n_far);
  return k.report();
}
