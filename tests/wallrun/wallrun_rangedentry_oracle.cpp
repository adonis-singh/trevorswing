// Oracle test of HeroStateWallRunRangedEntry and its driver (port/wallrun/rangedentry.cpp): the original functions
// from Spider-Man2.exe with their engine calls patched to stubs, and the port, on random states. Compares the
// whole processor (0x210 bytes) and driver, the requests, the results, the camera and the call logs. The stubs
// log into the side that is running, and the port's calls go through the same stubs.
//   0x1346db0 request ctor (0x119e0f0, 0x34d2b30, 0x34d2f80 real)
//   0x112a1f0 TransitionWallRunLedge (the query 0x2bcdee0 / 0x2be4170 / 0x2bd6cd0 / 0x2bd6bc0 / 0x2bd6b90, sweepNow
//     0x2c00950, 0x2bf1880, 0x34d2d20, 0x35357e0, 0x29ba730, 0x28a8970, 0x34d2ea0, 0x35361d0, 0x3535ac0, 0x14140a0,
//     0x14206e0, [tm+0x50] vf+0x50, [[tm+0x658]+0x60] vf+0x50 stubbed; 0x1347960, 0x14204d0 real)
//   0x1346820 OnEnter (State_OnEnter, 0x1347230, 0x1347690, 0x1346fb0, 0x13473d0, Mat4_Inverse real; 0x119e1c0,
//     0x34d2e50, 0x119f190, 0x28ce180, 0x28b6720, 0x3257000, 0x28cc150, 0x29ba760, AnimGraph_Request, 0x28ce590,
//     0x29b9ef0 stubbed), 0x1346fb0 / 0x1347690 / 0x13473d0 alone, 0x1346b90 OnExit (0x3674a80, 0x119e210,
//     0x119e140 stubbed)
//   0x1347ac0 motion (0x28cc750, 0x28c7f70, 0x28cbd60, MoverStandard_Move stubbed), 0x1347f40 web lines (0xaac7a0,
//     0xab5290, 0xab25e0 stubbed), the events 0x1347190 / 0x13471c0, the batches 0x1346c10 / 0x1346d30, 0x13471e0
//   driver 0x1348100 OnEnter (0x3678b70 real), 0x13481a0 CheckTransitions (0x119f3f0, the TM slots +0x5c8 / +0xb0
//     stubbed), 0x1348260 OnExit (0x119f330, 0xf7bfc0, 0xf5dfe0 stubbed), the batch 0x1348300 (0x28a8970,
//     0xf331d0, 0xf640c0 stubbed; Mat4_Inverse real)
// Needs the game files. Usage: wallrun_rangedentry_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>

#include "msm2/wallrun_rangedentry.h"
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

enum Call : uint32_t {
  kSweep = 1, kHitFlags, kResolveRef, kLedgeEnt, kActorId, kFromEntity, kToEntityPoint, kToEntity, kMoveReq,
  kTaken, kRequest, kResolve, kEntity, kFlagsSet, kFlagsClear, kAttach, kDetach, kBaseExit, kBind, kRange,
  kPos, kAnimReq, kRate, kEvents, kWarp, kRoot, kMove, kLineStart, kLineAim, kLineRelease, kWallRun, kFall,
  kBaseLocalExit, kCamExit, kHunterExit, kWallInfo, kHunterNormal
};

struct Pending {
  Vec3 point, normal, vel;
  uint32_t handle;
};

struct Ctx {
  std::vector<uint8_t> log[2];
  int side = 0;  // 1 while the original runs
  const uint8_t* base = nullptr;
  alignas(16) uint8_t cache[0x300] = {}, actor[0x40] = {}, tm[0x800] = {}, tm50[0x10] = {}, tm658[0x70] = {},
                      t60[0x10] = {}, graph[0x600] = {}, clip[2][0x410] = {}, went[0x10] = {}, cam[2][0x400] = {},
                      lines[0x10] = {}, hunter[0x10] = {}, mover[0x10] = {}, hits[4][0x10] = {}, ledge_obj[0x10] = {},
                      ledge_ent[0x10] = {};
  alignas(16) float xform[0x20] = {};
  const void* tm_vt[0xc0] = {};
  const void* tm50_vt[0x20] = {};
  const void* t60_vt[0x20] = {};
  const void* self = nullptr;  // the processor or driver the original or the port runs on
  WallRunRangedEntry* proc = nullptr;
  Pending pend{};
  uint32_t wall_h = 0, ledge_h = 0, line_next = 0, anim[2] = {};
  bool has_wall_ent = true, has_clip[2] = {}, ledge_resolves = true, r_wallrun = false, r_request = false,
       r_try_wr = false, r_fall = false, warped = false, hit[4] = {};
  uint8_t hit_flags[4] = {};
  int n_sweep = 0;
  Vec3 pos{}, warp_disp{}, warp_facing{}, root_t{};
  float lt = 0, range = 0;
} c;

void put_bytes(const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[c.side].insert(c.log[c.side].end(), b, b + n);
}
template <class T>
void val(T v) {
  put_bytes(&v, sizeof v);
}
void call(Call k) { val(uint32_t(k)); }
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
uint32_t bound_of(uint32_t anim) { return anim ^ 0x5a5a5a5au; }
const uint8_t* ent_of(uint32_t h) { return h == c.wall_h && c.has_wall_ent ? c.went : nullptr; }
Vec3 xf(const Vec3& v, const uint8_t* e) { return e ? Vec3{v.y, v.z, v.x} : v; }
const uint8_t* camera() { return get<const uint8_t*>(c.cache + 0x108); }

// The query and the sweep.
MSABI void* s_query_init(void* q, uint32_t kind) { return need(kind == 3), q; }
MSABI const void* s_query_owner(const void* actor) { return need(actor == c.actor), c.ledge_obj; }
MSABI void s_query_ignore(void*, const void* o) { need(o == c.ledge_obj); }
MSABI void s_query_actor(void*, const void* actor) { need(actor == c.actor); }
MSABI void s_query_free(void*) {}
MSABI const uint8_t* s_sweep(const void*, const void*, const Vec3* from, const Vec3* to, float radius, const char*) {
  call(kSweep), val(*from), val(*to), val(radius);
  const int i = c.n_sweep++;
  need(i < 4);
  return c.hit[i] ? c.hits[i] : nullptr;
}
MSABI uint8_t s_hit_flags(const uint8_t* hit, uint32_t z) {
  const int i = int((hit - c.hits[0]) / 0x10);
  call(kHitFlags), val(i), val(z);
  return c.hit_flags[i];
}
MSABI const void* s_resolve_ref(const uint64_t* ref) { return call(kResolveRef), val(*ref), c.ledge_obj; }
MSABI const uint8_t* s_ledge_ent(const void* o) {
  need(o == c.ledge_obj);
  call(kLedgeEnt);
  return c.ledge_resolves ? c.ledge_ent : nullptr;
}
MSABI uint32_t* s_actor_id(const uint8_t* e, uint32_t* out) {
  need(e == c.ledge_ent);
  call(kActorId);
  *out = c.ledge_h;
  return out;
}
MSABI const uint8_t* s_entity(const uint32_t* h) { return ent_of(*h); }
MSABI uint64_t* s_from_entity(uint64_t* out, const uint8_t* e) {
  call(kFromEntity), val(uint8_t(e != nullptr));
  *out = e ? c.wall_h * 0x10001ull : 0;
  return out;
}
MSABI Vec3* s_to_entity_point(Vec3* out, const Vec3* v, const uint8_t* e) {
  call(kToEntityPoint), val(*v), val(uint8_t(e != nullptr));
  *out = xf(*v, e);
  out->x += 3.0f;
  return out;
}
MSABI Vec3* s_to_entity(Vec3* out, const Vec3* v, const uint8_t* e) {
  call(kToEntity), val(*v), val(uint8_t(e != nullptr));
  *out = xf(*v, e);
  return out;
}

// The WallRunMove request: 0x14140a0 and 0x14206e0 park what they were given, the ctor's other fields are read
// back at the request.
MSABI void* s_setpn(void* q, const Vec3* p, const Vec3* n, uint32_t h) {
  c.pend.point = *p, c.pend.normal = *n, c.pend.handle = h;
  return q;
}
MSABI void s_setvel(void*, const Vec3* v) { c.pend.vel = *v; }
void log_move(const Pending& p, float time, float speed, float min_speed, uint32_t anim, float f1f8, float timer,
              const uint8_t* b68) {
  call(kMoveReq), val(p.point), val(p.normal), val(p.handle), val(p.vel), val(time), val(speed), val(min_speed);
  val(anim), val(f1f8), val(timer), put_bytes(b68, 9);
}
// The ctor 0x1346db0 leaves the base's +0x1d..+0x20, +0x23 and +0x4d..+0x4f as they were.
void log_data(const uint8_t* d) { call(kRequest), put_bytes(d, 0x1d), put_bytes(d + 0x21, 2), put_bytes(d + 0x24, 0x29); }
MSABI bool s_request(const void* o, const uint8_t* cls, const uint8_t* q) {
  need(o == c.tm50);
  if (cls == c.base + 0xb25edc0) {
    log_move(c.pend, get<float>(q + 0x50), get<float>(q + 0x54), get<float>(q + 0x58), get<uint32_t>(q + 0x5c),
             get<float>(q + 0x60), get<float>(q + 0x64), q + 0x68);
    return c.r_wallrun;
  }
  need(cls == c.base + 0xb24c440);
  log_data(q);
  return c.r_request;
}
MSABI void s_taken(const void* o, uint32_t a, uint32_t b, float f) {
  need(o == c.t60);
  call(kTaken), val(a), val(b), val(f);
}

// The processor.
MSABI uint32_t* s_resolve(const uint64_t* ref, uint32_t* out) {
  call(kResolve), val(*ref);
  *out = resolve_of(*ref);
  return out;
}
MSABI void s_flags_set(const void* actor) { need(actor == c.actor), call(kFlagsSet); }
MSABI void s_flags_clear(const void* actor) { need(actor == c.actor), call(kFlagsClear); }
MSABI uint32_t* s_attach(const void* self, uint32_t* out, uint32_t h) {
  need(self == c.self);
  call(kAttach), val(h);
  *out = h;
  return out;
}
MSABI void s_detach(const void* self, uint8_t flag) { need(self == c.self), call(kDetach), val(flag); }
MSABI void s_base_exit(const void* self) { need(self == c.self), call(kBaseExit); }
MSABI uint32_t* s_bind(const void* g, uint32_t* h, uint32_t anim, uint32_t z) {
  need(g == c.graph);
  call(kBind), val(anim), val(z);
  *h = bound_of(anim);
  return h;
}
MSABI const uint8_t* s_registry(const uint8_t* reg, uint32_t h) {
  need(reg == c.base + 0xba9da60);
  for (int i = 0; i < 2; ++i)
    if (h == bound_of(c.anim[i]) && c.has_clip[i]) return c.clip[i];
  return nullptr;
}
MSABI float s_range(const void* actor, const uint8_t* clip, uint32_t hash) {
  need(actor == c.actor);
  call(kRange), val(int(clip == c.clip[1])), val(hash);
  return c.range;
}
MSABI void s_release(const void* g, uint32_t) { need(g == c.graph); }
MSABI const Vec3* s_actor_pos(const void* self) { return need(self == c.self), call(kPos), &c.pos; }
MSABI uint32_t* s_anim_req(const void* g, uint32_t* h, uint32_t anim, uint32_t z, float f, uint64_t z2) {
  need(g == c.graph);
  call(kAnimReq), val(anim), val(z), val(f), val(z2);
  *h = 0;
  return h;
}
MSABI void s_rate(const void* g, float rate, uint32_t z) { need(g == c.graph), call(kRate), val(rate), val(z); }
MSABI void s_events(const void* self, const uint8_t* d) {
  need(self == c.self);
  call(kEvents), val(get<uint64_t>(d) - uint64_t(c.base)), val(get<uint64_t>(d + 8)), val(get<uint32_t>(d + 0x10));
  val(get<uint64_t>(d + 0x18)), val(get<uint64_t>(d + 0x20)), val(get<uint32_t>(d + 0x28));
}
MSABI float s_layer(const void* g, uint32_t z) { return need(g == c.graph && z == 0), c.lt; }
MSABI bool s_warp(const void* g, Vec3* disp, Vec3* facing, float* ratio, const anim::WarpRequest* q) {
  need(g == c.graph && ratio == nullptr);
  call(kWarp), put_bytes(q, sizeof *q);
  *disp = c.warp_disp, *facing = c.warp_facing;
  return c.warped;
}
MSABI uint8_t* s_root(const void* g, uint8_t* out, float t0, float t1) {
  need(g == c.graph);
  call(kRoot), val(t0), val(t1);
  put(out + 0x14, c.root_t);
  return out;
}
MSABI void s_move(const void* m, const Vec3* disp, const Vec3* facing, uint8_t warped, uint8_t z) {
  need(m == c.mover);
  call(kMove), val(*disp), val(*facing), val(warped), val(z);
}
MSABI bool s_line_start(const void* lines, uint32_t* id, uint32_t a, uint32_t hand, uint64_t p5, uint32_t p6,
                        uint32_t p7) {
  need(lines == c.lines);
  call(kLineStart), val(a), val(hand), val(p5), val(p6), val(p7);
  *id = c.line_next;
  return true;
}
MSABI void s_line_aim(const void* lines, uint32_t id, uint32_t h, const Vec3* p, uint8_t z) {
  need(lines == c.lines);
  call(kLineAim), val(id), val(h), val(*p), val(z);
}
MSABI void s_line_release(const void* lines, uint32_t* id, uint32_t a, uint32_t b) {
  need(lines == c.lines);
  call(kLineRelease), val(*id), val(a), val(b);
  *id = 0;
}

// The driver.
MSABI WallRunRangedEntry* s_proc_of(const void* d) { return need(d == c.self), c.proc; }
MSABI bool s_wallrun(const void* tm, uint32_t flags, uint32_t a, uint32_t b, float f) {
  need(tm == c.tm);
  call(kWallRun), val(flags), val(a), val(b), val(f);
  return c.r_try_wr;
}
MSABI bool s_fall(const void* tm, const Vec3* v, uint8_t one, uint8_t z) {
  need(tm == c.tm);
  call(kFall), val(*v), val(one), val(z);
  return c.r_fall;
}
MSABI void s_base_local_exit(const void* d) { need(d == c.self), call(kBaseLocalExit); }
MSABI void s_cam_exit(const uint8_t* o, uint32_t flag) { need(o == camera() + 0x3a8), call(kCamExit), val(flag); }
MSABI void s_hunter_exit(const void* h) { need(h == c.hunter), call(kHunterExit); }
MSABI void s_wall_info(const void* actor, const Vec3* n, const Vec3* up, const void* z) {
  need(actor == c.actor && z == nullptr);
  call(kWallInfo), val(*n), val(*up);
}
MSABI void s_hunter_normal(const void* h, const Vec3* n) { need(h == c.hunter), call(kHunterNormal), val(*n); }

bool wall_transform(uint32_t handle, Mat4* m, Vec3* s) {
  const uint8_t* e = s_entity(&handle);
  if (!e) return false;
  const uint8_t* x = get<const uint8_t*>(e);
  if (!x) return false;
  std::memcpy(m, x, sizeof *m);
  std::memcpy(s, x + 0x70, sizeof *s);
  return true;
}

struct TPort final : WallRunLedgeTransitionCalls {
  bool Blocked() override { return get<uint32_t>(c.tm + 0x7c0) >> 22 & 1; }
  Vec3 Hero() override { return get<Vec3>(c.tm + 0x710); }
  int Sweep(const Vec3& from, const Vec3& to, float radius) override {
    const uint8_t* h = s_sweep(nullptr, nullptr, &from, &to, radius, nullptr);
    return h ? int((h - c.hits[0]) / 0x10) + 1 : 0;
  }
  uint8_t HitFlags(int hit) override { return s_hit_flags(c.hits[hit - 1], 0); }
  uint32_t LedgeHandle(uint64_t handle) override {
    const uint8_t* e = s_ledge_ent(s_resolve_ref(&handle));
    uint32_t out;
    return e ? *s_actor_id(e, &out) : 0;
  }
  uint64_t WallRef(uint32_t handle) override {
    uint64_t out;
    return *s_from_entity(&out, s_entity(&handle));
  }
  Vec3 ToEntityPoint(const Vec3& p, uint32_t handle) override {
    Vec3 out;
    return *s_to_entity_point(&out, &p, s_entity(&handle));
  }
  Vec3 ToEntity(const Vec3& v, uint32_t handle) override {
    Vec3 out;
    return *s_to_entity(&out, &v, s_entity(&handle));
  }
  bool TmF7d0Bit12() override { return get<uint32_t>(c.tm + 0x7d0) >> 12 & 1; }
  bool RequestWallRun(const WallRunReentry& q) override {
    const uint8_t b[9] = {q.anim_start, q.anim_keep_clip, q.f6a, 0, q.f6c, q.f2f0, q.f2f2, q.flatten, q.reverse};
    log_move({q.point, q.normal, q.vel_dir, q.handle}, 0.0f, q.speed, q.min_speed, q.anim_override,
             FloatFromBits(0x7149f2ca), q.timer238, b);
    return c.r_wallrun;
  }
  void WallRunTaken() override { s_taken(c.t60, 0x18, 2, 0.5f); }
  bool Request(const WallRunRangedEntryData& q) override { return s_request(c.tm50, c.base + 0xb24c440, (const uint8_t*)&q); }
};

struct Port final : WallRunRangedEntryCalls {
  uint32_t ResolveHandle(uint64_t ref) override {
    uint32_t out;
    return *s_resolve(&ref, &out);
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* s) override { return wall_transform(handle, m, s); }
  void MoverFlagsSet() override { s_flags_set(c.actor); }
  void MoverFlagsClear() override { s_flags_clear(c.actor); }
  void MoverWallAttach(uint32_t handle) override {
    uint32_t out;
    s_attach(c.self, &out, handle);
  }
  void MoverWallDetach() override { s_detach(c.self, 1); }
  void BaseExit() override { s_base_exit(c.self); }
  bool ClipLength(uint32_t anim, float* length) override {
    uint32_t h;
    const uint8_t* clip = s_registry(c.base + 0xba9da60, *s_bind(c.graph, &h, anim, 0));
    if (!clip) return false;
    *length = get<float>(clip + 0x400);
    return true;
  }
  float ConfigRange(uint32_t anim, uint32_t hash) override {
    return s_range(c.actor, s_registry(c.base + 0xba9da60, bound_of(anim)), hash);
  }
  void AnimRequest(uint32_t anim) override {
    uint32_t h;
    s_anim_req(c.graph, &h, anim, 0, -1.0f, 0);
  }
  void AnimRate(float rate) override { s_rate(c.graph, rate, 0); }
  void RegisterEvents() override {
    const std::pair<uint32_t, uint32_t> ev[] = {{0x1347190, 0xba461d0}, {0x13471c0, 0xba461e8}};
    for (auto [fn, type] : ev) {
      alignas(8) uint8_t d[0x30] = {};
      put_ptr(d, c.base + fn);
      put(d + 0x18, get<uint64_t>(c.base + type));
      put(d + 0x28, 0x10101u);
      s_events(c.self, d);
    }
  }
  Vec3 ActorPosition() override { return *s_actor_pos(c.self); }
  float LayerTime() override { return s_layer(c.graph, 0); }
  bool GraphA0Bit() override { return c.graph[0xa0] & 1; }
  bool GraphA8Bit() override { return c.graph[0xa8] & 1; }
  bool Warp(const anim::WarpRequest& r, Vec3* disp, Vec3* facing) override {
    return s_warp(c.graph, disp, facing, nullptr, &r);
  }
  Vec3 LayerRoot(float t0, float t1) override {
    alignas(8) uint8_t out[0x20];
    return get<Vec3>(s_root(c.graph, out, t0, t1) + 0x14);
  }
  Vec3 LayerRootPosition() override { return get<Vec3>(c.graph + 0x5c4); }
  Vec3 FrameRootTranslation() override { return get<Vec3>(c.graph + 0x54c); }
  void Move(const Vec3& disp, const Vec3& facing, bool warped) override { s_move(c.mover, &disp, &facing, warped, 0); }
  bool WebLines() override { return get<uint64_t>(c.cache + 0x50) && get<uint64_t>(c.cache + 0x2e8); }
  void StartLine(uint32_t* line, int hand) override { s_line_start(c.lines, line, 3, uint32_t(hand), 0, 0, 0); }
  void AimLine(uint32_t line, uint32_t entity, const Vec3& point) override {
    s_line_aim(c.lines, line, entity, &point, 0);
  }
  void ReleaseLine(uint32_t* line) override { s_line_release(c.lines, line, 0, 0); }
};

struct LPort final : WallRunRangedEntryLocalCalls {
  uint8_t* cam = nullptr;  // the port's copy of the camera
  uint32_t ResolveHandle(uint64_t ref) override {
    uint32_t out;
    return *s_resolve(&ref, &out);
  }
  void CameraEnter() override {
    put(cam + 0x80, 1u);
    put(cam + 0x84, 2u);
  }
  bool TryWallRun(uint32_t flags) override { return s_wallrun(c.tm, flags, 0, 0, 0.0f); }
  bool TryFall() override {
    const Vec3 z{0, 0, 0};
    return s_fall(c.tm, &z, 1, 0);
  }
  void BaseLocalExit() override { s_base_local_exit(c.self); }
  void CameraExit() override {
    if (camera()) s_cam_exit(camera() + 0x3a8, 1);
  }
  void HunterExit() override {
    if (get<uint64_t>(c.cache + 0x288)) s_hunter_exit(c.hunter);
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* s) override { return wall_transform(handle, m, s); }
  void WallInfo(const Vec3& n, const Vec3& up) override { s_wall_info(c.actor, &n, &up, nullptr); }
  void HunterNormal(const Vec3& n) override {
    if (get<uint64_t>(c.cache + 0x288)) s_hunter_normal(c.hunter, &n);
  }
};

const uint32_t kAnims[] = {0x9da1dc90u, 0x61e406e3u, 0xdb5548c5u, 0x99bf0666u, 0xd541d2f4u, 0x31299750u};
static const uint8_t kFlags[] = {0, 1, 2, 3, 0x81, 0xfd};

// The wall entity: its transform with a scale row at +0x70 (some scales 0 or NaN).
void random_wall(Rng& r) {
  c.wall_h = uint32_t(r.next()) | 1;
  c.has_wall_ent = r.chance(85);
  put_ptr(c.went, r.chance(90) ? c.xform : nullptr);
  const Mat4 m = rot(r);
  std::memcpy(c.xform, &m, sizeof m);
  for (int j = 0; j < 3; ++j)
    c.xform[0x1c + j] = r.chance(5) ? (r.chance(50) ? 0.0f : nan(r)) : r.chance(60) ? 1.0f : r.uni(0.5f, 2);
}

void random_proc(Rng& r, WallRunRangedEntry& p) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof p]>(p)) b = uint8_t(r.next());
  p.actor = uint64_t(c.actor);
  p.cache = uint64_t(c.cache);
  p.time_scale = maybe(r, r.uni(0, 2));
  p.batch_flags = r.chance(80) ? 1 : kFlags[r.next() % 6];
  p.wall_handle = r.chance(80) ? c.wall_h : uint32_t(r.next()) | 1;
  p.to_world = rot(r);
  p.to_local = rot(r);
  const Vec3 o = {p.to_world.r[3].x, p.to_world.r[3].y, p.to_world.r[3].z};
  p.normal = ext3(r, unit(r));
  p.l_normal = ext3(r, unit(r));
  p.target = ext3(r, o + Vec3{r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
  p.l_target = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
  p.launch = ext3(r, p.target + Vec3{r.uni(-3, 3), r.uni(-6, 1), r.uni(-3, 3)});
  p.l_launch = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
  p.line_target = ext3(r, p.target + Vec3{0, 1, 0});
  p.l_line_target = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
  for (auto& l : p.line) l = r.chance(50) ? 0 : uint32_t(r.next());
  for (auto& e : p.event) e = r.chance(40) ? 0 : r.chance(80) ? 1 : uint8_t(r.next());
  c.anim[0] = kAnims[r.next() % 6], c.anim[1] = kAnims[r.next() % 6];
  if (r.chance(10)) c.anim[1] = c.anim[0];
  p.anim1 = c.anim[0];
  p.anim2 = c.anim[1];
  p.playing = r.chance(45) ? p.anim1 : r.chance(90) ? p.anim2 : uint32_t(r.next());
  p.anim1_length = maybe(r, r.uni(0.2f, 2));
  p.anim2_length = maybe(r, r.uni(0.2f, 2));
  p.end_time = r.chance(20) ? 5.0f : maybe(r, r.uni(0, 2));
  p.rate = maybe(r, r.uni(1, 2));
}

void random_engine(Rng& r, const WallRunRangedEntry& p) {
  put_ptr(c.cache + 0x50, c.graph);
  put_ptr(c.cache + 0x2e8, r.chance(85) ? c.lines : nullptr);
  c.graph[0xa0] = uint8_t(r.next());
  c.graph[0xa8] = uint8_t(r.next());
  put(c.graph + 0x54c, ext3(r, unit(r) * r.uni(0, 3)));
  put(c.graph + 0x5c4, ext3(r, unit(r) * r.uni(0, 6)));
  c.root_t = ext3(r, unit(r) * r.uni(0, 6));
  if (r.chance(5)) c.root_t = {0, 0, 0};
  if (r.chance(5)) put(c.graph + 0x5c4, Vec3{0, 0, 0});
  c.pos = ext3(r, p.target + Vec3{r.uni(-4, 4), r.uni(-7, 2), r.uni(-4, 4)});
  c.lt = r.chance(40) ? near(r, p.end_time) : maybe(r, r.uni(0, 2));
  c.warped = r.chance(60);
  c.warp_disp = ext3(r, unit(r) * r.uni(0, 1));
  c.warp_facing = ext3(r, unit(r));
  c.line_next = uint32_t(r.next()) | 1;
  for (int i = 0; i < 2; ++i) {
    c.has_clip[i] = r.chance(85);
    put(c.clip[i] + 0x400, maybe(r, r.uni(0.2f, 2)));
  }
  c.range = r.chance(30) ? -r.uni(0, 1) : r.chance(5) ? -0.0f : maybe(r, r.uni(0, 2));
  c.r_try_wr = r.chance(40), c.r_fall = r.chance(50);
}

// A ledge entry with the hero around the gates: the height near 3.5 / 4.5, the offset along the side near 0 / 0.25.
ledge::Entry random_entry(Rng& r, float radius, float height) {
  ledge::Entry e;
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof e]>(e)) b = uint8_t(r.next());
  e.point = ext3(r, {r.uni(-200, 200), r.uni(0, 80), r.uni(-200, 200)});
  const float a = r.uni(0, 6.2831853f);
  e.side = ext3(r, {std::cos(a), r.chance(80) ? 0.0f : r.uni(-0.3f, 0.3f), std::sin(a)});
  e.handle = r.next();
  static const float kDy[] = {3.5f, 4.5f};
  const float dy = r.chance(30) ? near(r, kDy[r.next() % 2]) : r.uni(-2, 7);
  const float off = r.chance(30) ? near(r, 0.25f) : r.chance(10) ? 0.0f : r.uni(-1.5f, 1.5f);
  const Vec3 ex = {e.side.x * radius + e.point.x, e.point.y + e.side.y * radius, e.point.z + e.side.z * radius};
  Vec3 h = {ex.x - e.side.x * off, ex.y - dy, ex.z - e.side.z * off};
  if (r.chance(15)) {
    // The dot exactly on the 0.25 gate with all three terms nonzero, so its summation order shows.
    e.point = {r.uni(-2, 2), r.uni(-2, 2), r.uni(-2, 2)};
    e.side = {r.uni(0.2f, 1), r.uni(0.2f, 1), r.uni(0.2f, 1)};
    const sf rr = radius;
    const Vec3& p = e.point;
    const Vec3& n = e.side;
    const sf ex2 = sf(n.x) * rr + p.x, ey2 = sf(p.y) + sf(n.y) * rr, ez2 = sf(p.z) + sf(n.z) * rr;
    h = {float(ex2 - r.uni(-1, 1)), 0.0f, float(ez2 - r.uni(-1, 1))};
    const sf dx = ex2 - h.x, dz = ez2 - h.z;
    h.y = float(ey2 - (sf(0.25f) - dx * n.x - dz * n.z) / n.y);
    for (int s = 0; s < 64; ++s) {
      const sf dy2 = ey2 - h.y;
      const sf dot = (dx * n.x + sf(n.y) * dy2) + sf(n.z) * dz;
      if (float(dot) == 0.25f) break;
      h.y = std::nextafter(h.y, float(dot) > 0.25f ? INFINITY : -INFINITY);
    }
  }
  put(c.tm + 0x710, ext3(r, h));
  (void)height;
  return e;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_rangedentry_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x2bcdee0, (const void*)&s_query_init},     {0x2be4170, (const void*)&s_query_owner},
      {0x2bd6cd0, (const void*)&s_query_ignore},   {0x2bd6bc0, (const void*)&s_query_actor},
      {0x2bd6b90, (const void*)&s_query_free},     {0x2c00950, (const void*)&s_sweep},
      {0x2bf1880, (const void*)&s_hit_flags},      {0x34d2d20, (const void*)&s_resolve_ref},
      {0x35357e0, (const void*)&s_ledge_ent},      {0x29ba730, (const void*)&s_actor_id},
      {0x28a8970, (const void*)&s_entity},         {0x34d2ea0, (const void*)&s_from_entity},
      {0x35361d0, (const void*)&s_to_entity_point}, {0x3535ac0, (const void*)&s_to_entity},
      {0x14140a0, (const void*)&s_setpn},          {0x14206e0, (const void*)&s_setvel},
      {0x34d2e50, (const void*)&s_resolve},        {0x119e1c0, (const void*)&s_flags_set},
      {0x119e210, (const void*)&s_flags_clear},    {0x119f190, (const void*)&s_attach},
      {0x119e140, (const void*)&s_detach},         {0x3674a80, (const void*)&s_base_exit},
      {0x28ce180, (const void*)&s_bind},           {0x28b6720, (const void*)&s_registry},
      {0x3257000, (const void*)&s_range},          {0x28cc150, (const void*)&s_release},
      {0x29ba760, (const void*)&s_actor_pos},      {0x28c7080, (const void*)&s_anim_req},
      {0x28ce590, (const void*)&s_rate},           {0x29b9ef0, (const void*)&s_events},
      {0x28cc750, (const void*)&s_layer},          {0x28c7f70, (const void*)&s_warp},
      {0x28cbd60, (const void*)&s_root},           {0x35145b0, (const void*)&s_move},
      {0xaac7a0, (const void*)&s_line_start},      {0xab5290, (const void*)&s_line_aim},
      {0xab25e0, (const void*)&s_line_release},    {0x119f3f0, (const void*)&s_proc_of},
      {0x119f330, (const void*)&s_base_local_exit}, {0xf7bfc0, (const void*)&s_cam_exit},
      {0xf5dfe0, (const void*)&s_hunter_exit},    {0xf331d0, (const void*)&s_wall_info},
      {0xf640c0, (const void*)&s_hunter_normal},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  const Mat4 ident = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  // The identity 0x14a019980 is filled at game start.
  std::memcpy(&o.exe.ref<float>(0xa019980), &ident, sizeof ident);
  const uint32_t req_type = 0x51a6c0de;
  o.exe.ref<uint32_t>(0xb24c4bc) = req_type;
  o.exe.ref<uint64_t>(0xba461d0) = 0x1111aaaa2222bbbbull;
  o.exe.ref<uint64_t>(0xba461e8) = 0x3333cccc4444ddddull;

  c.tm_vt[0x5c8 / 8] = (const void*)&s_wallrun;
  c.tm_vt[0xb0 / 8] = (const void*)&s_fall;
  put_ptr(c.tm, c.tm_vt);
  put_ptr(c.tm + 0x10, c.actor);
  put_ptr(c.tm + 0x50, c.tm50);
  put_ptr(c.tm + 0x658, c.tm658);
  put_ptr(c.tm658 + 0x60, c.t60);
  c.tm50_vt[0x50 / 8] = (const void*)&s_request;
  put_ptr(c.tm50, c.tm50_vt);
  c.t60_vt[0x50 / 8] = (const void*)&s_taken;
  put_ptr(c.t60, c.t60_vt);
  put_ptr(c.cache + 0xf8, c.mover);

  auto o_ctor = o.fn<MSABI void* (*)(void*)>(0x1346db0);
  auto o_trans = o.fn<MSABI bool (*)(void*, const ledge::Entry*, float, float, bool)>(0x112a1f0);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x1346820);
  auto o_setup = o.fn<MSABI void (*)(void*)>(0x1346fb0);
  auto o_world = o.fn<MSABI void (*)(void*)>(0x1347690);
  auto o_local = o.fn<MSABI void (*)(void*)>(0x13473d0);
  auto o_exit = o.fn<MSABI void (*)(void*)>(0x1346b90);
  auto o_motion = o.fn<MSABI void (*)(void*, float)>(0x1347ac0);
  auto o_lines = o.fn<MSABI void (*)(void*, float, bool)>(0x1347f40);
  auto o_event = o.fn<MSABI void (*)(void*, const void*)>(0x1347190);
  auto o_event_end = o.fn<MSABI void (*)(void*, const void*)>(0x13471c0);
  auto o_update = o.fn<MSABI void (*)(void* const*, int, float)>(0x1346c10);
  auto o_refresh = o.fn<MSABI void (*)(void* const*, int, float)>(0x1346d30);
  auto o_done = o.fn<MSABI bool (*)(void*)>(0x13471e0);
  auto o_lenter = o.fn<MSABI void (*)(void*, const void*)>(0x1348100);
  auto o_ct = o.fn<MSABI bool (*)(void*)>(0x13481a0);
  auto o_lexit = o.fn<MSABI void (*)(void*)>(0x1348260);
  auto o_lbatch = o.fn<MSABI void (*)(void* const*, int, float)>(0x1348300);

  TPort tport;
  Port port;
  LPort lport;
  int n_req = 0, n_wr = 0, n_high = 0, n_above = 0, n_warp = 0, n_path = 0, n_hold = 0, n_line = 0, n_rel = 0,
      n_clip2 = 0, n_done = 0, n_dframe = 0;
  auto has_call = [](Call kc) {
    for (size_t j = 0; j + 4 <= c.log[0].size(); ++j)
      if (get<uint32_t>(&c.log[0][j]) == kc) return true;
    return false;
  };
  // The original on side 1, then the port on side 0.
  auto orig = [](const void* self) { c.side = 1, c.self = self, c.n_sweep = 0; };
  auto ported = [](const void* self) { c.side = 0, c.self = self, c.n_sweep = 0; };

  for (int i = 0; i < n; ++i) {
    g_storm = r.chance(10);
    random_wall(r);
    alignas(16) WallRunRangedEntry p;
    random_proc(r, p);
    random_engine(r, p);

    // The request ctor; the base's +0x1d..+0x20, +0x23, the clips and +0x4d..+0x4f stay as they were.
    {
      alignas(8) uint8_t a[0x50];
      for (auto& b : a) b = uint8_t(r.next());
      o_ctor(a);
      const WallRunRangedEntryData b = NewRangedEntryData(req_type);
      const auto* bb = reinterpret_cast<const uint8_t*>(&b);
      static const std::pair<int, int> kWritten[] = {{0, 0x1d}, {0x21, 0x23}, {0x2c, 0x4d}};
      for (const auto [from, to] : kWritten)
        k.eq_bytes(std::span(bb + from, to - from), std::span(a + from, to - from), "0x1346db0 request", i);
    }

    // TransitionWallRunLedge with the sweeps hitting or not.
    {
      const float radius = r.chance(70) ? 0.4f : maybe(r, r.uni(0.1f, 1));
      const float height = r.chance(70) ? 1.0f : maybe(r, r.uni(0, 2));
      const ledge::Entry e = random_entry(r, radius, height);
      const bool b4 = r.chance(50);
      uint32_t f7c0 = uint32_t(r.next());
      if (r.chance(90)) f7c0 &= ~(1u << 22);
      put(c.tm + 0x7c0, f7c0);
      put(c.tm + 0x7d0, uint32_t(r.next()));
      // Above the ledge the first of 4 sweeps goes out to it; below, the 3 sweeps start at the second.
      const int first_down = r.chance(50) ? 1 : 2;
      for (int j = 0; j < 4; ++j) {
        c.hit[j] = (j >= first_down) != r.chance(8);
        c.hit_flags[j] = uint8_t(r.next()) | (r.chance(85) ? 0x80 : 0);
      }
      c.wall_h = r.chance(80) ? c.wall_h : uint32_t(r.next()) | 1;
      c.ledge_h = r.chance(85) ? c.wall_h : uint32_t(r.next());
      c.ledge_resolves = r.chance(90);
      c.r_wallrun = r.chance(50), c.r_request = r.chance(80);
      clear_logs();
      orig(nullptr);
      const bool ra = o_trans(c.tm, &e, radius, height, b4);
      ported(nullptr);
      const bool rb = TransitionWallRunLedge(e, radius, height, b4, req_type, tport);
      k.eq_u32(rb, ra, "0x112a1f0 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x112a1f0 calls", i);
      if (has_call(kRequest)) {
        ++n_req;
        const auto& l = c.log[0];
        const uint32_t a1 = get<uint32_t>(&l[l.size() - 0x29 + 0]);
        n_high += a1 == 0x9da1dc90u || a1 == 0xdb5548c5u;
        n_above += a1 == 0x9da1dc90u || a1 == 0xd541d2f4u;
      }
      n_wr += has_call(kTaken);
    }

    // 0x1346820 on a request from random bytes.
    {
      alignas(8) WallRunRangedEntryData q;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) b = uint8_t(r.next());
      q.anim1 = c.anim[0];
      q.anim2 = c.anim[1];
      q.wall_ref = r.next();
      if (r.chance(80)) c.wall_h = resolve_of(q.wall_ref);
      q.point = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
      q.normal = ext3(r, unit(r));
      alignas(16) WallRunRangedEntry a = p, b = p;
      clear_logs();
      orig(&a);
      o_enter(&a, &q);
      ported(&b);
      RangedEntryOnEnter(b, q, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1346820 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1346820 calls", i);
      if (r.chance(50)) p = a;
    }

    // The setup and the frames alone.
    {
      alignas(16) WallRunRangedEntry a = p, b = p;
      clear_logs();
      orig(&a);
      o_setup(&a);
      ported(&b);
      RangedEntrySetup(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1346fb0 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1346fb0 calls", i);
      a = p, b = p;
      o_world(&a);
      RangedEntryToWorld(b);
      k.eq_bytes(bytes(b), bytes(a), "0x1347690 processor", i);
      a = p, b = p;
      o_local(&a);
      RangedEntryToLocal(b);
      k.eq_bytes(bytes(b), bytes(a), "0x13473d0 processor", i);
    }

    // The motion and the web lines alone, the graph sometimes missing for the lines.
    {
      const float dt = maybe(r, r.uni(0, 0.05f));
      alignas(16) WallRunRangedEntry a = p, b = p;
      clear_logs();
      orig(&a);
      o_motion(&a, dt);
      ported(&b);
      RangedEntryMotion(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1347ac0 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1347ac0 calls", i);
      n_warp += has_call(kWarp);
      n_path += has_call(kRoot);
      n_hold += !has_call(kWarp) && !has_call(kRoot);
      const bool clear = r.chance(20);
      put_ptr(c.cache + 0x50, r.chance(95) ? c.graph : nullptr);
      a = p, b = p;
      clear_logs();
      orig(&a);
      o_lines(&a, dt, clear);
      ported(&b);
      RangedEntryLines(b, clear, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1347f40 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1347f40 calls", i);
      put_ptr(c.cache + 0x50, c.graph);
      n_line += has_call(kLineStart);
      n_rel += has_call(kLineRelease);
    }

    // The event callbacks: the event's +0x138.
    {
      alignas(8) uint8_t ev[0x140] = {};
      const int value = r.chance(80) ? int(r.next() % 4) : int(r.next());
      put(ev + 0x138, value);
      alignas(16) WallRunRangedEntry a = p, b = p;
      o_event(&a, ev);
      RangedEntryLineEvent(b, value);
      k.eq_bytes(bytes(b), bytes(a), "0x1347190 processor", i);
      a = p, b = p;
      o_event_end(&a, ev);
      RangedEntryLineEventEnd(b);
      k.eq_bytes(bytes(b), bytes(a), "0x13471c0 processor", i);
    }

    // The batches on one processor (the array holds the next pointer the batch prefetches).
    {
      const float dt = maybe(r, r.uni(0, 0.05f));
      alignas(16) WallRunRangedEntry a = p, b = p;
      void* procs[2] = {&a, &a};
      clear_logs();
      orig(&a);
      o_update(procs, 1, dt);
      ported(&b);
      RangedEntryUpdate(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1346c10 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1346c10 calls", i);
      n_clip2 += p.playing == p.anim1 && b.playing == b.anim2 && p.anim1 != p.anim2;
      a = p, b = p;
      clear_logs();
      orig(&a);
      o_refresh(procs, 1, dt);
      ported(&b);
      RangedEntryRefresh(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1346d30 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1346d30 calls", i);
      orig(&p);
      const bool da = o_done(&p);
      ported(&p);
      const bool db = RangedEntryDone(p, port);
      k.eq_u32(db, da, "0x13471e0 result", i);
      n_done += db;
    }

    // The driver: OnEnter, CheckTransitions on the processor, OnExit with the camera and the hunter sometimes
    // missing.
    {
      alignas(16) uint8_t da[sizeof(WallRunRangedEntryLocal)], db[sizeof da];
      for (auto& v : da) v = uint8_t(r.next());
      put_ptr(da + 0x110, c.tm);
      put_ptr(da + 0x128, c.cache);
      std::memcpy(db, da, sizeof da);
      alignas(8) WallRunRangedEntryData q;
      for (auto& v : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) v = uint8_t(r.next());
      for (auto& v : c.cam) std::memset(v, 0, sizeof v);
      clear_logs();
      put_ptr(c.cache + 0x108, c.cam[1]);
      orig(da);
      o_lenter(da, &q);
      ported(db);
      lport.cam = c.cam[0];
      RangedEntryLocalOnEnter(*reinterpret_cast<WallRunRangedEntryLocal*>(db), q, lport);
      k.eq_bytes(std::span(db), std::span(da), "0x1348100 driver", i);
      k.eq_bytes(std::span(c.cam[0]), std::span(c.cam[1]), "0x1348100 camera", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1348100 calls", i);

      c.proc = &p;
      clear_logs();
      orig(da);
      const bool ra = o_ct(da);
      ported(db);
      const bool rb =
          RangedEntryCheckTransitions(*reinterpret_cast<const WallRunRangedEntryLocal*>(db), p, port, lport);
      k.eq_u32(rb, ra, "0x13481a0 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x13481a0 calls", i);

      put_ptr(c.cache + 0x108, r.chance(80) ? c.cam[1] : nullptr);
      put_ptr(c.cache + 0x288, r.chance(70) ? c.hunter : nullptr);
      clear_logs();
      orig(da);
      o_lexit(da);
      ported(db);
      RangedEntryLocalOnExit(lport);
      k.eq_bytes(c.log[0], c.log[1], "0x1348260 calls", i);

      auto& d = *reinterpret_cast<WallRunRangedEntryLocal*>(db);
      d.batch_flags = r.chance(80) ? 1 : kFlags[r.next() % 6];
      put_ptr(db + 0x10, c.actor);
      d.wall_handle = r.chance(80) ? c.wall_h : uint32_t(r.next()) | 1;
      d.l_normal = ext3(r, unit(r));
      std::memcpy(da, db, sizeof da);
      void* drvs[2] = {da, da};
      clear_logs();
      orig(da);
      o_lbatch(drvs, 1, maybe(r, r.uni(0, 0.05f)));
      ported(db);
      RangedEntryDriverFrame(d, lport);
      k.eq_bytes(std::span(db), std::span(da), "0x1348300 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1348300 calls", i);
      n_dframe += has_call(kWallInfo);
    }

    // 0x1346b90, the lines sometimes missing.
    {
      alignas(16) WallRunRangedEntry a = p, b = p;
      clear_logs();
      orig(&a);
      o_exit(&a);
      ported(&b);
      RangedEntryOnExit(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1346b90 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1346b90 calls", i);
    }
  }
  std::fprintf(stderr,
               "%d cases: %d requests (%d high, %d above), %d wall runs, motion %d warped / %d along the path / %d "
               "held, %d web lines, %d releases, %d clip 2 starts, %d done, %d driver frames\n",
               n, n_req, n_high, n_above, n_wr, n_warp, n_path, n_hold, n_line, n_rel, n_clip2, n_done, n_dframe);
  return k.report();
}
