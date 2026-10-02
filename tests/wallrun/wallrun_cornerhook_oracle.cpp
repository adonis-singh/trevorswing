// Oracle test of HeroStateWallRunCornerHook and its driver (port/wallrun/cornerhook.cpp): the original functions
// from Spider-Man2.exe with their engine calls patched to stubs, and the port, on random states. Compares the
// whole processor (0x170 bytes) and driver (0x158), the request, the results and the call logs.
//   0x1415c90 request ctor (0x119e0f0 and TransitionData_InitBase real)
//   0x1415d70 setup, 0x14158e0 OnEnter (State_OnEnter, AngleBetween real; 0x28ce180, 0x28b6720, 0x3257000,
//     AnimGraph_Request, 0x28ce590, [cache+0xa8], 0x119e1c0 stubbed)
//   0x1416310 web line (0x28cc750, 0x107dd00, 0xaac7a0, 0xab51d0, 0xab25e0 stubbed)
//   0x14160a0 motion through the batch 0x1415c20 (State_TimeInState, HeroState_Move stubbed; SlerpDir real)
//   0x1416060 / 0x1415ce0 end tests, 0x1415b40 OnExit (0x3674a80, 0x119e210 stubbed)
//   driver 0x1416550 OnEnter (0x3678b70 real), 0x14165b0 CheckTransitions (0x119f3f0, the TM slot +0x5c8,
//     0x107dd60, 0xf2fcf0, 0x119fac0 stubbed; JumpData_Ctor / SetDirection / SetType real), 0x14167f0 OnExit
//     (0x119f330 stubbed), the camera batch 0x1416860 (the camera's vf+0x80, 0x105fce0, 0x29ba130 stubbed;
//     EngineAtan2 and FromYawNegPitch real)
// Needs the game files. Usage: wallrun_cornerhook_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>

#include "msm2/wallrun_cornerhook.h"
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

enum Call : uint32_t {
  kTime, kClipFind, kRange, kAnimReq, kRate, kLayer, kA8Enter, kA8Exit, kFlagsSet, kFlagsClear, kBaseExit, kMove,
  kSwingCfg, kLineStart, kLineTarget, kLineRelease, kWallRun, kConfig, kGravity, kJump, kBaseLocalExit,
  kCamMatrix, kHint, kUnschedule
};

struct Ctx {
  std::vector<uint8_t> log[2];
  const uint8_t* base = nullptr;
  alignas(16) uint8_t cache[0x300] = {}, actor[0x10] = {}, tm[0x10] = {}, graph[0x10] = {}, a8[0x10] = {};
  alignas(16) uint8_t lines[0x10] = {}, cache80[0x10] = {}, camera[0xe70] = {}, swingcfg[0x800] = {};
  alignas(16) uint8_t wrcfg[0x160] = {}, clip[0x410] = {};
  alignas(16) Mat4 actor_m{}, cam_m{};
  const void* tm_vt[0xc0] = {};
  const void* a8_vt[0x20] = {};
  const void* cam_vt[0x20] = {};
  const void* proc_self = nullptr;
  const void* drv_self = nullptr;
  WallRunCornerHook* proc = nullptr;
  bool has_graph = true, has_a8 = true, has_lines = true, has_cache80 = true, has_camera = true, has_clip = true;
  bool has_actor_m = true, r_wallrun = false, r_jump = false;
  uint32_t line_next = 0;
  float t_proc = 0, t_drv = 0, lt = 0, grav = 0, range[3] = {};
  uint8_t cam_e64 = 0;  // the port's [camera +0xe64]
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
uint32_t probe_id(uint32_t anim) { return anim * 0x9e3779b9u; }
int range_of(uint32_t hash) { return hash == 0x3bff28c9u ? 0 : hash == 0xc2b52c3bu ? 1 : 2; }
// JumpData_Ctor 0x12dec80 leaves +0x1d..+0x20, +0x23, +0x93, +0x9a bits 2..7 and +0x9b as they were.
void log_jump(int who, const uint8_t* d) {
  call(who, kJump), put_bytes(who, d, 0x1d), put_bytes(who, d + 0x21, 2), put_bytes(who, d + 0x24, 0x93 - 0x24);
  put_bytes(who, d + 0x94, 0x9a - 0x94), val(who, uint8_t(d[0x9a] & 3));
}

struct Port final : WallRunCornerHookCalls {
  float TimeInState() override {
    call(0, kTime), val(0, uint8_t(0));
    return c.t_proc;
  }
  const Mat4* ActorMatrix() override { return c.has_actor_m ? &c.actor_m : nullptr; }
  const void* ClipFind(uint32_t anim) override {
    call(0, kClipFind), val(0, anim), val(0, uint8_t(1));
    return c.has_clip && anim == 0xa46429beu ? c.clip : nullptr;
  }
  float ClipLength(const void* clip) override { return get<float>(static_cast<const uint8_t*>(clip) + 0x400); }
  float ConfigRange(const void* clip, uint32_t hash) override {
    call(0, kRange), val(0, uint64_t(static_cast<const uint8_t*>(clip) - c.clip)), val(0, hash);
    return c.range[range_of(hash)];
  }
  void AnimRequest(uint32_t anim) override { call(0, kAnimReq), val(0, anim), val(0, 0u), val(0, -1.0f), val(0, 0ull); }
  void AnimRate(float rate) override { call(0, kRate), val(0, rate), val(0, 0u); }
  bool HasGraph() override { return c.has_graph; }
  float LayerTime() override {
    call(0, kLayer), val(0, 0u);
    return c.lt;
  }
  void A8Enter() override { call(0, kA8Enter), val(0, 4u); }
  void A8Exit() override {
    if (c.has_a8) call(0, kA8Exit), val(0, 4u);
  }
  void MoverFlagsSet() override { call(0, kFlagsSet); }
  void MoverFlagsClear() override { call(0, kFlagsClear); }
  void BaseExit() override { call(0, kBaseExit); }
  void Move(const Vec3& disp, const Vec3& facing) override { call(0, kMove), val(0, disp), val(0, facing), val(0, 0u); }
  bool HasCache80() override { return c.has_cache80; }
  bool HasWebLines() override { return c.has_lines; }
  void LineStart(uint32_t* id, bool right) override {
    call(0, kSwingCfg);
    call(0, kLineStart), val(0, *id), val(0, 1u), val(0, uint32_t(right)), val(0, 0x7d8ull), val(0, 0u), val(0, 0u);
    *id = c.line_next;
  }
  void LineTarget(uint32_t id, const Vec3& p) override { call(0, kLineTarget), val(0, id), val(0, p); }
  void LineRelease(uint32_t* id) override {
    call(0, kLineRelease), val(0, *id), val(0, 0u), val(0, 0u);
    *id = ~*id;
  }
};

struct LocalPort final : WallRunCornerHookLocalCalls {
  float TimeInState() override {
    call(0, kTime), val(0, uint8_t(1));
    return c.t_drv;
  }
  bool TryWallRun() override {
    call(0, kWallRun), val(0, 0u), val(0, 0u), val(0, 0u), val(0, 0.0f);
    return c.r_wallrun;
  }
  WallRunCornerData CornerJump() override {
    call(0, kConfig);
    WallRunCornerData j;
    std::memcpy(&j, c.wrcfg + 0x140, sizeof j);
    return j;
  }
  float HeroGravity() override {
    call(0, kGravity);
    return c.grav;
  }
  bool RequestJump(const state::FallData& d) override {
    log_jump(0, reinterpret_cast<const uint8_t*>(&d));
    return c.r_jump;
  }
  void BaseLocalExit() override { call(0, kBaseLocalExit); }
  void CameraCorner(bool on) override {
    if (c.has_camera) c.cam_e64 = on;
  }
  Mat4 CameraMatrix() override {
    call(0, kCamMatrix);
    return c.cam_m;
  }
  void CameraHint(const WallRunCornerCameraHint& h) override {
    call(0, kHint), val(0, 0u), put_bytes(0, &h, 0x38), val(0, h.f40);
  }
  void Unschedule() override { call(0, kUnschedule), val(0, uint16_t(1)); }
};

// Processor stubs.
MSABI float s_time(const void* self) {
  need(self == c.proc_self || self == c.drv_self);
  call(1, kTime), val(1, uint8_t(self == c.drv_self));
  return self == c.drv_self ? c.t_drv : c.t_proc;
}
MSABI uint32_t* s_clip_probe(const void* g, uint32_t* out, uint32_t anim, uint8_t z) {
  need(g == c.graph);
  call(1, kClipFind), val(1, anim), val(1, z);
  *out = probe_id(anim);
  return out;
}
MSABI const void* s_clip_lookup(const uint8_t* reg, uint32_t id) {
  need(reg == c.base + 0xba9da60);
  return c.has_clip && id == probe_id(0xa46429beu) ? c.clip : nullptr;
}
MSABI float s_range(const void* actor, const uint8_t* clip, uint32_t hash) {
  need(actor == c.actor);
  call(1, kRange), val(1, uint64_t(clip - c.clip)), val(1, hash);
  return c.range[range_of(hash)];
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
MSABI float s_layer(const void* g, uint32_t z) {
  need(g == c.graph);
  call(1, kLayer), val(1, z);
  return c.lt;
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
MSABI void s_base_exit(const void* self) {
  need(self == c.proc_self);
  call(1, kBaseExit);
}
MSABI void s_move(const void* self, const Vec3* disp, const Vec3* facing, uint32_t z) {
  need(self == c.proc_self);
  call(1, kMove), val(1, *disp), val(1, *facing), val(1, z);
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
MSABI void s_line_target(const void* lines, uint32_t id, const Vec3* p) {
  need(lines == c.lines);
  call(1, kLineTarget), val(1, id), val(1, *p);
}
MSABI void s_line_release(const void* lines, uint32_t* id, uint32_t a, uint32_t b) {
  need(lines == c.lines);
  call(1, kLineRelease), val(1, *id), val(1, a), val(1, b);
  *id = ~*id;
}
// Driver stubs.
MSABI WallRunCornerHook* s_proc_of(const void* d) {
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
MSABI bool s_request(const void* d, const uint8_t* cls, const uint8_t* data) {
  need(d == c.drv_self && cls == c.base + 0xb245e90);
  log_jump(1, data);
  return c.r_jump;
}
MSABI void s_base_local_exit(const void* d) {
  need(d == c.drv_self);
  call(1, kBaseLocalExit);
}
MSABI Mat4* s_cam_matrix(const void* cam, Mat4* out) {
  need(cam == c.camera);
  call(1, kCamMatrix);
  *out = c.cam_m;
  return out;
}
MSABI void s_hint(const void* cam, uint32_t* out, uint32_t z, const uint8_t* h) {
  need(cam == c.camera && get<uint64_t>(h + 0x38) == uint64_t(c.base + 0x546c178));
  call(1, kHint), val(1, z), put_bytes(1, h, 0x38), val(1, get<uint32_t>(h + 0x40));
  *out = 0;
}
MSABI void s_unschedule(const void* d, uint16_t phase) {
  need(d == c.drv_self);
  call(1, kUnschedule), val(1, phase);
}

static const uint8_t kFlags[] = {0, 1, 2, 3, 0x81, 0xfd};

void random_proc(Rng& r, WallRunCornerHook& p) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof p]>(p)) b = uint8_t(r.next());
  p.actor = uint64_t(c.actor);
  p.cache = uint64_t(c.cache);
  p.time_scale = r.chance(10) ? nan(r) : r.chance(50) ? 1.0f : maybe(r, r.uni(0, 2));
  p.batch_flags = r.chance(80) ? 1 : kFlags[r.next() % 6];
  p.from_dir = ext3(r, unit(r));
  p.to_dir = ext3(r, unit(r));
  if (r.chance(5)) p.from_dir = {0, p.from_dir.y, 0};
  if (r.chance(5)) p.to_dir = p.from_dir;
  if (r.chance(50)) p.from_dir.y = p.to_dir.y = 0.0f;
  p.vel = ext3(r, unit(r) * r.uni(0, 20));
  p.facing = ext3(r, unit(r));
  p.point = ext3(r, {r.uni(-50, 50), r.uni(0, 40), r.uni(-50, 50)});
  p.normal = ext3(r, unit(r));
  p.speed_from = r.chance(70) ? 15.0f : maybe(r, r.uni(0, 30));
  p.speed_to = r.chance(70) ? 15.0f : maybe(r, r.uni(0, 30));
  p.lead = r.chance(70) ? FloatFromBits(0x3cf5c28f) : maybe(r, r.uni(-0.1f, 0.3f));
  p.turn = r.chance(60) ? r.uni(0.13f, 0.23f) : r.chance(30) ? near(r, 1e-4f) : maybe(r, r.uni(-0.1f, 0.3f));
  p.tail = r.chance(70) ? FloatFromBits(0x3e19999a) : maybe(r, r.uni(-0.1f, 0.3f));
  if (r.chance(5)) p.tail = -p.lead - p.turn;
  p.anim_end = r.chance(30) ? FloatFromBits(0x7149f2ca) : maybe(r, r.uni(0, 0.6f));
  p.line_from = r.chance(20) ? FloatFromBits(0x7149f2ca) : maybe(r, r.uni(0, 0.4f));
  p.line_to = r.chance(20) ? FloatFromBits(0x7149f2ca) : maybe(r, r.uni(0, 0.6f));
  p.rate = maybe(r, r.uni(0.5f, 3));
  p.line = r.chance(50) ? 0 : uint32_t(r.next());
}

void random_engine(Rng& r, const WallRunCornerHook& p) {
  c.has_graph = r.chance(85);
  c.has_a8 = r.chance(80);
  c.has_lines = r.chance(85);
  c.has_cache80 = r.chance(90);
  c.has_camera = r.chance(80);
  c.has_clip = r.chance(85);
  c.has_actor_m = r.chance(90);
  put_ptr(c.cache + 0x50, c.has_graph ? c.graph : nullptr);
  put_ptr(c.cache + 0xa8, c.has_a8 ? c.a8 : nullptr);
  put_ptr(c.cache + 0x2e8, c.has_lines ? c.lines : nullptr);
  put_ptr(c.cache + 0x80, c.has_cache80 ? c.cache80 : nullptr);
  put_ptr(c.cache + 0x108, c.has_camera ? c.camera : nullptr);
  c.actor_m = rnd_mat(r);
  put_ptr(c.actor, c.has_actor_m ? &c.actor_m : nullptr);
  c.cam_m = rnd_mat(r);
  if (r.chance(5)) c.cam_m.r[2].x = c.cam_m.r[2].z = 0.0f;
  const float total = p.lead + p.turn + p.tail;
  switch (r.next() % 6) {
    case 0: c.t_proc = near(r, p.lead); break;
    case 1: c.t_proc = near(r, p.lead + p.turn); break;
    case 2: c.t_proc = near(r, total); break;
    case 3: c.t_proc = near(r, std::fmin((p.tail + p.lead) * 0.5f, 0.3f)); break;
    case 4: c.t_proc = r.chance(30) ? ext(r) : -r.uni(0, 0.1f); break;
    default: c.t_proc = r.uni(0, 0.6f);
  }
  c.t_drv = r.chance(30) ? near(r, 0.02f) : maybe(r, r.uni(0, 0.5f));
  switch (r.next() % 4) {
    case 0: c.lt = near(r, p.line_from); break;
    case 1: c.lt = near(r, p.line_to); break;
    case 2: c.lt = near(r, p.anim_end); break;
    default: c.lt = maybe(r, r.uni(0, 0.6f));
  }
  c.line_next = uint32_t(r.next());
  c.grav = maybe(r, r.uni(10, 40));
  const float ttp = r.chance(5) ? ext(r) : r.uni(0.2f, 0.6f), jh = maybe(r, r.uni(0.5f, 3));
  std::memcpy(c.wrcfg + 0x14c, &ttp, 4);
  std::memcpy(c.wrcfg + 0x150, &jh, 4);
  for (auto& v : c.range) v = r.chance(20) ? -r.uni(0, 1) : maybe(r, r.uni(0, 0.5f));
  const float len = maybe(r, r.uni(0.1f, 1.5f));
  std::memcpy(c.clip + 0x400, &len, 4);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_cornerhook_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x3673d70, (const void*)&s_time},          {0x28ce180, (const void*)&s_clip_probe},
      {0x28b6720, (const void*)&s_clip_lookup},   {0x3257000, (const void*)&s_range},
      {0x28c7080, (const void*)&s_anim_req},      {0x28ce590, (const void*)&s_rate},
      {0x28cc750, (const void*)&s_layer},         {0x119e1c0, (const void*)&s_flags_set},
      {0x119e210, (const void*)&s_flags_clear},   {0x3674a80, (const void*)&s_base_exit},
      {0x119e880, (const void*)&s_move},          {0x107dd00, (const void*)&s_swingcfg},
      {0xaac7a0, (const void*)&s_line_start},     {0xab51d0, (const void*)&s_line_target},
      {0xab25e0, (const void*)&s_line_release},   {0x119f3f0, (const void*)&s_proc_of},
      {0x107dd60, (const void*)&s_config},        {0xf2fcf0, (const void*)&s_gravity},
      {0x119fac0, (const void*)&s_request},       {0x119f330, (const void*)&s_base_local_exit},
      {0x105fce0, (const void*)&s_hint},          {0x29ba130, (const void*)&s_unschedule},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  const Mat4 ident = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  // The identity 0x14a019980 is filled at game start.
  std::memcpy(&o.exe.ref<float>(0xa019980), &ident, sizeof ident);
  const uint32_t req_type = 0x3c0ffee1, jump_type = 0x5a17e0a3;
  o.exe.ref<uint32_t>(0xb25da1c) = req_type;
  o.exe.ref<uint32_t>(0xb245f0c) = jump_type;

  c.tm_vt[0x5c8 / 8] = (const void*)&s_wallrun;
  put_ptr(c.tm, c.tm_vt);
  c.a8_vt[0x50 / 8] = (const void*)&s_a8_enter;
  c.a8_vt[0x58 / 8] = (const void*)&s_a8_exit;
  put_ptr(c.a8, c.a8_vt);
  c.cam_vt[0x80 / 8] = (const void*)&s_cam_matrix;
  put_ptr(c.camera, c.cam_vt);

  auto o_ctor = o.fn<MSABI void* (*)(void*)>(0x1415c90);
  auto o_setup = o.fn<MSABI void (*)(void*)>(0x1415d70);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x14158e0);
  auto o_exit = o.fn<MSABI void (*)(void*)>(0x1415b40);
  auto o_line = o.fn<MSABI void (*)(void*, bool)>(0x1416310);
  auto o_batch = o.fn<MSABI void (*)(void* const*, int, float)>(0x1415c20);
  auto o_timeup = o.fn<MSABI bool (*)(void*)>(0x1416060);
  auto o_animdone = o.fn<MSABI bool (*)(void*)>(0x1415ce0);
  auto o_lenter = o.fn<MSABI void (*)(void*, const void*)>(0x1416550);
  auto o_ct = o.fn<MSABI bool (*)(void*)>(0x14165b0);
  auto o_lexit = o.fn<MSABI void (*)(void*)>(0x14167f0);
  auto o_camera = o.fn<MSABI void (*)(void* const*, int, float)>(0x1416860);

  Port port;
  LocalPort lport;
  int n_clip = 0, n_line = 0, n_rel = 0, n_up = 0, n_done = 0, n_wr = 0, n_jump = 0, n_hint = 0;
  auto has_call = [](Call kc) {
    for (size_t j = 0; j + 4 <= c.log[1].size(); j += 1)
      if (get<uint32_t>(&c.log[1][j]) == kc) return true;
    return false;
  };
  auto random_driver = [&](WallRunCornerHookLocal& d) {
    for (auto& b : reinterpret_cast<uint8_t(&)[sizeof d]>(d)) b = uint8_t(r.next());
    d.actor = uint64_t(c.actor);
    d.tm = uint64_t(c.tm);
    d.cache = uint64_t(c.cache);
    d.batch_flags = r.chance(80) ? 1 : kFlags[r.next() % 6];
    d.cam_dir = ext3(r, unit(r));
    if (r.chance(5)) d.cam_dir = {0, d.cam_dir.y, 0};
    d.speed = maybe(r, r.uni(5, 30));
  };

  for (int i = 0; i < n; ++i) {
    alignas(16) WallRunCornerHook p;
    random_proc(r, p);
    random_engine(r, p);

    // The request ctor; the normal (+0x30..+0x3b) and the base's +0x1d..+0x20, +0x23 stay as they were.
    {
      alignas(8) uint8_t a[0x58];
      for (auto& b : a) b = uint8_t(r.next());
      o_ctor(a);
      const WallRunCornerHookData b = NewCornerHookData(req_type);
      const auto* bb = reinterpret_cast<const uint8_t*>(&b);
      static const std::pair<int, int> kWritten[] = {{0, 0x1d}, {0x21, 0x23}, {0x24, 0x30}, {0x3c, 0x58}};
      for (const auto [from, to] : kWritten)
        k.eq_bytes(std::span(bb + from, to - from), std::span(a + from, to - from), "0x1415c90 request", i);
    }

    {
      alignas(16) WallRunCornerHook a = p, b = p;
      o_setup(&a);
      CornerHookSetup(b);
      k.eq_bytes(bytes(b), bytes(a), "0x1415d70 processor", i);
    }

    // 0x14158e0 on a request from random bytes (the a8 object is not null-checked there).
    {
      alignas(8) WallRunCornerHookData q;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) b = uint8_t(r.next());
      q.point = ext3(r, {r.uni(-50, 50), r.uni(0, 40), r.uni(-50, 50)});
      q.normal = ext3(r, unit(r));
      q.vel_dir = ext3(r, unit(r));
      q.cam_dir = r.chance(10) ? q.vel_dir : ext3(r, unit(r));
      if (r.chance(50)) q.cam_dir.y = 0.0f;
      q.speed = r.chance(80) ? 15.0f : maybe(r, r.uni(0, 30));
      alignas(16) WallRunCornerHook a = p, b = p;
      put_ptr(c.cache + 0x50, c.graph);
      put_ptr(c.cache + 0xa8, c.a8);
      clear_logs();
      c.proc_self = &a;
      o_enter(&a, &q);
      c.proc_self = &b;
      CornerHookOnEnter(b, q, port);
      k.eq_bytes(bytes(b), bytes(a), "0x14158e0 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x14158e0 calls", i);
      put_ptr(c.cache + 0x50, c.has_graph ? c.graph : nullptr);
      put_ptr(c.cache + 0xa8, c.has_a8 ? c.a8 : nullptr);
      n_clip += has_call(kRange);
      if (r.chance(50)) p = a;
    }

    // 0x1416310 alone.
    {
      alignas(16) WallRunCornerHook a = p, b = p;
      const bool release = r.chance(10);
      clear_logs();
      c.proc_self = &a;
      o_line(&a, release);
      c.proc_self = &b;
      CornerHookLine(b, release, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1416310 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1416310 calls", i);
      n_line += has_call(kLineTarget);
      n_rel += has_call(kLineRelease);
    }

    // The batch over three copies with their own flags and time scales, one processor per call.
    {
      alignas(16) WallRunCornerHook a[3], b[3];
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
      clear_logs();
      for (int j = 0; j < 3; ++j) {
        c.proc_self = &a[j];
        o_batch(&ap[j], 1, dt);
        c.proc_self = &b[j];
        CornerHookUpdate(b[j], dt, port);
      }
      for (int j = 0; j < 3; ++j) k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x1415c20 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1415c20 calls", i);
      p = a[0];
    }

    // The end tests (0x1415ce0 reads the graph without a null check).
    {
      put_ptr(c.cache + 0x50, c.graph);
      c.proc_self = &p;
      clear_logs();
      const bool ua = o_timeup(&p), ub = CornerHookTimeUp(p, port);
      k.eq_u32(ub, ua, "0x1416060 result", i);
      const bool da = o_animdone(&p), db = CornerHookAnimDone(p, port);
      k.eq_u32(db, da, "0x1415ce0 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1416060 / 0x1415ce0 calls", i);
      n_up += ua, n_done += da;
    }

    // The driver: OnEnter, CheckTransitions, the camera batch, OnExit.
    {
      alignas(16) WallRunCornerHookLocal d;
      random_driver(d);
      alignas(8) WallRunCornerHookData q;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) b = uint8_t(r.next());
      q.cam_dir = ext3(r, unit(r));
      q.speed = maybe(r, r.uni(5, 30));
      put_ptr(c.cache + 0x108, c.camera);
      alignas(16) WallRunCornerHookLocal a = d, b = d;
      c.camera[0xe64] = c.cam_e64 = uint8_t(r.next());
      const bool cam = c.has_camera;
      c.has_camera = true;
      o_lenter(&a, &q);
      CornerHookLocalOnEnter(b, q, lport);
      k.eq_bytes(bytes(b), bytes(a), "0x1416550 driver", i);
      k.eq_u32(c.cam_e64, c.camera[0xe64], "0x1416550 camera +0xe64", i);
      c.has_camera = cam;
      if (r.chance(50)) d = a;

      c.r_wallrun = r.chance(40), c.r_jump = r.chance(50);
      put_ptr(c.cache + 0x80, c.cache80);
      c.proc = &p;
      c.proc_self = &p;
      c.drv_self = &d;
      clear_logs();
      const bool ra = o_ct(&d);
      const bool rb = CornerHookCheckTransitions(d, p, jump_type, port, lport);
      k.eq_u32(rb, ra, "0x14165b0 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x14165b0 calls", i);
      n_wr += has_call(kWallRun) && c.r_wallrun;
      n_jump += has_call(kJump);

      a = d, b = d;
      void* dp[1] = {&a};
      put_ptr(c.cache + 0x108, c.camera);
      clear_logs();
      c.drv_self = &a;
      o_camera(dp, 1, 0.0f);
      c.drv_self = &b;
      CornerHookCamera(b, lport);
      k.eq_bytes(bytes(b), bytes(a), "0x1416860 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1416860 calls", i);
      n_hint += has_call(kHint);

      a = d, b = d;
      put_ptr(c.cache + 0x108, c.has_camera ? c.camera : nullptr);
      c.camera[0xe64] = c.cam_e64 = uint8_t(r.next());
      clear_logs();
      c.drv_self = &a;
      o_lexit(&a);
      c.drv_self = &b;
      CornerHookLocalOnExit(b, lport);
      k.eq_bytes(bytes(b), bytes(a), "0x14167f0 driver", i);
      k.eq_u32(c.cam_e64, c.camera[0xe64], "0x14167f0 camera +0xe64", i);
      k.eq_bytes(c.log[0], c.log[1], "0x14167f0 calls", i);
    }

    // 0x1415b40.
    {
      put_ptr(c.cache + 0x50, c.has_graph ? c.graph : nullptr);
      put_ptr(c.cache + 0x80, c.has_cache80 ? c.cache80 : nullptr);
      alignas(16) WallRunCornerHook a = p, b = p;
      clear_logs();
      c.proc_self = &a;
      o_exit(&a);
      c.proc_self = &b;
      CornerHookOnExit(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1415b40 processor", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1415b40 calls", i);
    }
  }
  std::fprintf(stderr,
               "%d cases: %d clip lookups, %d web lines, %d line releases, %d time ups, %d anim ends, "
               "%d wall runs, %d jumps, %d camera hints\n",
               n, n_clip, n_line, n_rel, n_up, n_done, n_wr, n_jump, n_hint);
  return k.report();
}
