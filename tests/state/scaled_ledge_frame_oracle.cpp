// Oracle test of the HeroStateScaledAnimToLedge processor frame (port/state/scaled_ledge.cpp): the originals
// batch 0x121c300, grab 0x121d400, the phases 0x121d890 / 0x121dcb0 / 0x121e530 / 0x121def0, tail 0x121e9b0 and
// OnExit 0x121c130 from Spider-Man2.exe, with the target basis 0x121cd20, SetFrame 0x32d1dc0 and the math
// running for real and the engine calls (sweeps, mover, root motion, layer time, motion warp update 0x32d21a0,
// effects, events) patched to logging stubs. The port runs on a copy of the same processor with a
// ScaledLedgeFrameWorld that logs the same way. Compares the whole 0x2d8-byte processor, the mover bits OnExit
// clears and the ordered call logs, on random states.
// Needs the game files. Usage: state_scaled_ledge_frame_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_scaled_ledge.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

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

float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float pick(Rng& r, float lo, float hi) { return r.chance(3) ? ext(r) : r.uni(lo, hi); }
float near(Rng& r, float at, float lo, float hi) {
  if (r.chance(10)) return at;
  if (r.chance(5)) return std::nextafter(at, r.chance(50) ? INFINITY : -INFINITY);
  return pick(r, lo, hi);
}

enum Call : uint32_t {
  kResolve, kAdjust, kAdvance, kTip, kTick, kReady, kHit, kHitPos, kSweep, kMoverMat, kMove, kRootStep, kRootRem,
  kRoot, kClipPhase, kWarp, kPos, kSpawn, kFxMove, kFxStop, kFxClear, kBaseExit, kDeact, kExitTick, kEvent
};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t cache[0x300] = {}, graph[0x100] = {}, ent[0x100] = {}, comp[0x40] = {}, inst[0x410] = {};
  alignas(16) uint8_t moverE[0x800] = {}, moverP[0x800] = {}, fxsys[0x10] = {}, act[0x10] = {}, ticker[0x10] = {};
  alignas(16) uint8_t res[2][0x10] = {}, dummy[0x40] = {};
  const void* compVt[0x10] = {};
  const void* actVt[0x10] = {};
  void* actor[1] = {};
  Mat4 actorMat{}, identity{}, moverMat{};
  const void* cls = nullptr;
  const void* procCls = nullptr;
  bool resolve = false, hasComp = false, ready = false, hit[2] = {}, hasMover = false, hasFx = false, hasAct = false;
  bool hasTicker = false;
  Vec3 padd{}, pdir{}, apos{}, hitPos{}, rv{}, rem{}, wpos{}, wdir{};
  launch::RootDelta root{};
  uint32_t sweepH[2] = {}, spawnH[2] = {}, ih = 0;
  int nSweep[2] = {}, nSpawn[2] = {};
  uint64_t path = 0;
  float tip = 0, now = 0;
  const uint32_t* procSweep = nullptr;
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
void need(bool ok) {
  if (!ok) std::abort();
}
void adjust(Vec3* point, Vec3* dir) {
  point->x += c.padd.x, point->y += c.padd.y, point->z += c.padd.z;
  *dir = c.pdir;
}
int hit_index(uint32_t h) {
  need(h == c.procSweep[0] || h == c.procSweep[1]);
  return h == c.procSweep[0] ? 0 : 1;
}
void log_warp(int who, const launch::MotionWarp& wp, const Vec3& pos, const Vec3& dir, const Vec3& inPos,
              const Vec3& inDir, float t, float dt) {
  call(who, kWarp), val(who, wp), val(who, pos), val(who, dir), val(who, inPos), val(who, inDir), val(who, t),
      val(who, dt);
}

// The original's side.
MSABI void* s_resolve(const uint64_t* h) {
  need(*h == c.path);
  call(1, kResolve);
  return c.resolve ? c.ent : nullptr;
}
MSABI void* s_comp(void* list, const void* cls) {
  need(cls == c.cls && (list == c.ent + 0x80 || list == c.ent + 0x58));
  return c.hasComp ? c.comp : nullptr;
}
MSABI void s_vf60(void* comp, Vec3* point, Vec3* dir) {
  need(comp == c.comp);
  call(1, kAdjust);
  adjust(point, dir);
}
MSABI void s_advance(void*, const void* cls, uint64_t z, float dt) {
  need(cls == c.procCls && z == 0);
  call(1, kAdvance), val(1, dt);
}
MSABI float s_tip(void*, int k) {
  need(k == 0);
  call(1, kTip);
  return c.tip;
}
MSABI void s_tick(void* x, const Vec3* point) {
  need(x == c.ticker);
  call(1, kTick), val(1, *point);
}
MSABI bool s_ready(const uint32_t* h) {
  need(h == c.procSweep);
  call(1, kReady);
  return c.ready;
}
MSABI void* s_result(uint32_t* h) {
  const int i = hit_index(*h);
  call(1, kHit), val(1, *h);
  *h = 0xffff;
  return c.hit[i] ? c.res[i] : nullptr;
}
MSABI const Vec3* s_hitpos(void* res, int k) {
  need(res == c.res[1] && k == 0);
  call(1, kHitPos);
  return &c.hitPos;
}
MSABI void* s_dummy() { return c.dummy; }
// Coll_IssueSweep(mgr, u32* out, query, from, to, radius, kind, name): the caller's out slot first held its
// probe offset, which is not the radius.
MSABI uint32_t* s_sweep(void*, uint32_t*, void*, const Vec3* from, const Vec3* to, float radius, int two,
                        const char*) {
  need((two & 0xff) == 2);
  call(1, kSweep), val(1, radius), val(1, *from), val(1, *to);
  return &c.sweepH[c.nSweep[1]++ & 1];
}
MSABI Mat4* s_movermat(void* mover, Mat4* out) {
  need(mover == (c.hasMover ? c.moverE : nullptr));
  call(1, kMoverMat);
  *out = c.moverMat;
  return out;
}
MSABI void s_move(void* mover, const Vec3* step, const Vec3* dir, uint64_t a, uint64_t b) {
  need(mover == (c.hasMover ? c.moverE : nullptr) && (a & 0xff) == 0 && (b & 0xff) == 0);
  call(1, kMove), val(1, *step), val(1, *dir);
}
MSABI void s_rootstep(void* graph, uint8_t* out) {
  need(graph == c.graph);
  call(1, kRootStep);
  std::memcpy(out + 0x14, &c.rv, 12);
}
MSABI void s_rootrem(void* graph, uint8_t* out, int one) {
  need(graph == c.graph && (one & 0xff) == 1);
  call(1, kRootRem);
  std::memcpy(out + 0x14, &c.rem, 12);
}
MSABI void s_root(void* graph, uint8_t* out, float t0, float t1) {
  need(graph == c.graph);
  call(1, kRoot), val(1, t0), val(1, t1);
  std::memcpy(out + 4, &c.root.q, 16);
  std::memcpy(out + 0x14, &c.root.t, 12);
}
MSABI float s_now(void* graph, int k) {
  need(graph == c.graph && k == 0);
  return c.now;
}
MSABI float s_zerof() { return 0.0f; }
MSABI uint32_t* s_handle(void* x, uint32_t* out, int k) {
  need(x == c.graph + 0x70 && k == 0);
  call(1, kClipPhase);
  *out = c.ih;
  return out;
}
MSABI void* s_lookup(void*, uint32_t h) {
  need(h == c.ih);
  return c.inst;
}
MSABI void s_warp(launch::MotionWarp* wp, Vec3* pos, Vec3* dir, const Vec3* inPos, const Vec3* inDir, float t,
                  float dt) {
  log_warp(1, *wp, *pos, *dir, *inPos, *inDir, t, dt);
  *pos = c.wpos, *dir = c.wdir;
}
MSABI const Vec3* s_pos(void*) {
  call(1, kPos);
  return &c.apos;
}
MSABI void* s_null() { return nullptr; }
MSABI void s_spawn(void* fx, uint32_t* h, int three, int first, void* obj, int a, int b) {
  need(fx == (c.hasFx ? (void*)c.fxsys : nullptr) && three == 3 && obj == nullptr && a == 0 && b == 0);
  call(1, kSpawn), val(1, uint8_t(first));
  *h = c.spawnH[c.nSpawn[1]++ & 1];
}
MSABI void s_fxmove(void* fx, uint32_t h, const Vec3* point) {
  need(fx == (c.hasFx ? (void*)c.fxsys : nullptr));
  call(1, kFxMove), val(1, h), val(1, *point);
}
MSABI void s_fxstop(void* fx, uint32_t* h, uint64_t a, uint64_t b) {
  need(fx == (c.hasFx ? (void*)c.fxsys : nullptr) && (a & 0xff) == 0 && (b & 0xff) == 0);
  call(1, kFxStop), val(1, *h);
  *h = 0;
}
MSABI void s_fxclear(void* fx, uint32_t* h) {
  need(fx == (c.hasFx ? (void*)c.fxsys : nullptr));
  call(1, kFxClear), val(1, *h);
}
MSABI void s_baseexit(void*) { call(1, kBaseExit); }
MSABI void s_deact(void* x, uint32_t k) {
  need(x == c.act);
  call(1, kDeact), val(1, k);
}
MSABI void s_exittick(void* x) {
  need(x == c.ticker);
  call(1, kExitTick);
}
MSABI uint32_t* s_id(void*, uint32_t* out) {
  *out = 0x1234;
  return out;
}
MSABI void s_event(void*, uint32_t id) { call(1, kEvent), val(1, id); }

struct Port final : ScaledLedgeFrameWorld {
  Mat4 ActorMatrix() override { return c.actor[0] ? c.actorMat : c.identity; }
  Vec3 ActorPosition() override {
    call(0, kPos);
    return c.apos;
  }
  bool PathAdjust(Vec3& point, Vec3& dir) override {
    call(0, kResolve);
    if (!c.resolve || !c.hasComp) return false;
    call(0, kAdjust);
    adjust(&point, &dir);
    return true;
  }
  void PathFlags(bool*, bool*) override { std::abort(); }
  void LedgePathOnEnter(const ScaledLedgeData&) override { std::abort(); }
  bool Clip(uint32_t) override { std::abort(); }
  float ClipLength() override { std::abort(); }
  bool Reswing(float*, uint32_t*, uint64_t*) override { std::abort(); }
  float Config(uint32_t) override { std::abort(); }
  Mat4 SampleBone(float) override { std::abort(); }
  Vec3 RootMotion() override { std::abort(); }
  void ClipDone() override { std::abort(); }
  void Activate() override { std::abort(); }
  void GraphReset() override { std::abort(); }
  void GraphVar(uint32_t, float) override { std::abort(); }
  void StartClip(uint32_t, float) override { std::abort(); }
  void Enter() override { std::abort(); }
  void Callbacks() override { std::abort(); }

  void Advance(float dt) override { call(0, kAdvance), val(0, dt); }
  float TimeInPhase() override {
    call(0, kTip);
    return c.tip;
  }
  void LedgeTick(const Vec3& point) override {
    if (c.hasTicker) call(0, kTick), val(0, point);
  }
  bool SweepReady() override {
    call(0, kReady);
    return c.ready;
  }
  uint64_t SweepResult(uint32_t* h) override {
    const int i = hit_index(*h);
    call(0, kHit), val(0, *h);
    *h = 0xffff;
    return c.hit[i] ? uint64_t(c.res[i]) : 0;
  }
  Vec3 SweepHitPosition(uint64_t r) override {
    need(r == uint64_t(c.res[1]));
    call(0, kHitPos);
    return c.hitPos;
  }
  uint32_t Sweep(float radius, const Vec3& from, const Vec3& to) override {
    call(0, kSweep), val(0, radius), val(0, from), val(0, to);
    return c.sweepH[c.nSweep[0]++ & 1];
  }
  Mat4 MoverMatrix() override {
    call(0, kMoverMat);
    return c.moverMat;
  }
  void Move(const Vec3& step, const Vec3& dir) override { call(0, kMove), val(0, step), val(0, dir); }
  Vec3 RootStep() override {
    call(0, kRootStep);
    return c.rv;
  }
  Vec3 RootRemaining() override {
    call(0, kRootRem);
    return c.rem;
  }
  launch::RootDelta Root(float t0, float t1) override {
    call(0, kRoot), val(0, t0), val(0, t1);
    return c.root;
  }
  float LayerTime() override { return c.now; }
  bool LayerDone() override { return !(c.graph[0xa0] & 1) || (c.graph[0xa8] & 1); }
  void ClipPhase(float* phase, float* prev, float* duration) override {
    call(0, kClipPhase);
    std::memcpy(phase, c.inst + 0x3f4, 4);
    std::memcpy(prev, c.inst + 0x3f0, 4);
    std::memcpy(duration, c.inst + 0x400, 4);
  }
  void WarpUpdate(launch::MotionWarp& wp, Vec3* pos, Vec3* dir, const Vec3& inPos, const Vec3& inDir, float t,
                  float dt) override {
    log_warp(0, wp, *pos, *dir, inPos, inDir, t, dt);
    *pos = c.wpos, *dir = c.wdir;
  }
  void FxSpawn(uint32_t* h, bool first, uint64_t) override {
    call(0, kSpawn), val(0, uint8_t(first));
    *h = c.spawnH[c.nSpawn[0]++ & 1];
  }
  void FxMove(uint32_t h, const Vec3& point) override { call(0, kFxMove), val(0, h), val(0, point); }
  void FxStop(uint32_t* h) override {
    call(0, kFxStop), val(0, *h);
    *h = 0;
  }
  void FxClear(uint32_t* h) override { call(0, kFxClear), val(0, *h); }
  bool HasFx() override { return c.hasFx; }
  void LedgePathOnExit() override { call(0, kBaseExit); }
  void MoverExit() override {
    if (!c.hasMover) return;
    uint32_t a, b;
    std::memcpy(&a, c.moverP + 0x154, 4);
    std::memcpy(&b, c.moverP + 0x77c, 4);
    a &= ~1u, b &= 0xffffff5fu;
    std::memcpy(c.moverP + 0x154, &a, 4);
    std::memcpy(c.moverP + 0x77c, &b, 4);
  }
  void Deactivate() override {
    if (c.hasAct) call(0, kDeact), val(0, 0x80000u);
  }
  void ExitEvents() override {
    if (c.hasTicker) call(0, kExitTick);
    call(0, kEvent), val(0, 0x4e13b3deu);
  }
};

Vec3 rand_dir(Rng& r) {
  if (r.chance(3)) return {ext(r), ext(r), ext(r)};
  if (r.chance(3)) return {0.0f, r.chance(50) ? 0.0f : r.uni(-1, 1), 0.0f};
  const float a = r.uni(-3.2f, 3.2f);
  return {std::cos(a), pick(r, -0.3f, 0.3f), std::sin(a)};
}
Vec3 rand_vec(Rng& r, float lo, float hi) { return {pick(r, lo, hi), pick(r, lo, hi), pick(r, lo, hi)}; }
Mat4 rand_pose(Rng& r, float span) {
  const float yaw = r.uni(-3.2f, 3.2f), pitch = r.chance(50) ? 0.0f : r.uni(-0.5f, 0.5f);
  const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
  Mat4 m{{{cy, 0, -sy, 0}, {sy * sp, cp, cy * sp, 0}, {sy * cp, -sp, cy * cp, 0}, {0, 0, 0, 1}}};
  m.r[3] = {r.uni(-span, span), r.uni(-span, span), r.uni(-span, span), 1};
  if (r.chance(5)) m.r[r.next() % 4].x = ext(r);
  if (r.chance(3)) m.r[r.next() % 3] = {0, 0, 0, 0};
  return m;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"state_scaled_ledge_frame_oracle"};
  Rng r(1);

  const struct {
    uint64_t rva;
    const void* fn;
  } stubs[] = {
      {0x34d2d20, (const void*)&s_resolve},  {0x29bd860, (const void*)&s_comp},
      {0x29bea20, (const void*)&s_comp},     {0x29ba030, (const void*)&s_advance},
      {0x3673d20, (const void*)&s_tip},      {0x10a4a60, (const void*)&s_tick},
      {0x2beead0, (const void*)&s_ready},    {0x2beea10, (const void*)&s_result},
      {0x2bf1a40, (const void*)&s_hitpos},   {0x2bcdee0, (const void*)&s_dummy},
      {0x2be4170, (const void*)&s_dummy},    {0x2bd6cd0, (const void*)&s_dummy},
      {0x2bd6bc0, (const void*)&s_dummy},    {0x2bd6b90, (const void*)&s_dummy},
      {0x2c00900, (const void*)&s_sweep},    {0x35133c0, (const void*)&s_movermat},
      {0x35145b0, (const void*)&s_move},     {0x425ee0, (const void*)&s_rootstep},
      {0x28ccbe0, (const void*)&s_rootrem},  {0x28cbd60, (const void*)&s_root},
      {0x28cc750, (const void*)&s_now},      {0x28cc330, (const void*)&s_zerof},
      {0x28d2480, (const void*)&s_handle},   {0x28b6720, (const void*)&s_lookup},
      {0x32d21a0, (const void*)&s_warp},     {0x29ba760, (const void*)&s_pos},
      {0x3093c20, (const void*)&s_null},     {0xaac7a0, (const void*)&s_spawn},
      {0xab51d0, (const void*)&s_fxmove},    {0xab25e0, (const void*)&s_fxstop},
      {0x10ebec0, (const void*)&s_fxclear},  {0x12183f0, (const void*)&s_baseexit},
      {0x109d720, (const void*)&s_exittick}, {0x29ba730, (const void*)&s_id},
      {0x2a3eea0, (const void*)&s_event},
  };
  for (const auto& s : stubs) o.exe.patch_jump(s.rva, s.fn);
  c.identity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  o.exe.ref<Mat4>(0xa019980) = c.identity;
  c.cls = &o.exe.ref<uint8_t>(0xb1f8b70);
  c.procCls = &o.exe.ref<uint8_t>(0xb238de0);
  c.compVt[0x60 / 8] = (const void*)&s_vf60;
  const void* cv = c.compVt;
  std::memcpy(c.comp, &cv, 8);
  c.actVt[0x58 / 8] = (const void*)&s_deact;
  const void* av = c.actVt;
  std::memcpy(c.act, &av, 8);
  const uint8_t* vtable = &o.exe.ref<uint8_t>(0x5446570);
  void* graph = c.graph;
  std::memcpy(c.cache + 0x50, &graph, 8);

  using Step = MSABI void (*)(void*, float);
  auto o_batch = o.fn<MSABI void (*)(void**, int, float)>(0x121c300);
  auto o_grab = o.fn<Step>(0x121d400);
  auto o_early = o.fn<Step>(0x121d890);
  auto o_hold = o.fn<Step>(0x121dcb0);
  auto o_mid = o.fn<Step>(0x121e530);
  auto o_late = o.fn<Step>(0x121def0);
  auto o_tail = o.fn<Step>(0x121e9b0);
  auto o_exit = o.fn<MSABI void (*)(void*)>(0x121c130);
  static const char* names[] = {"0x121c300", "0x121d400", "0x121d890", "0x121dcb0",
                                "0x121e530", "0x121def0", "0x121e9b0", "0x121c130"};

  static ScaledLedgeProc s0, pe, pp;
  static LedgeRef ledge;
  int n_tiny = 0, n_b05 = 0, n_bq = 0, n_grabset = 0, n_sweeps = 0, n_late_len = 0, n_spawn = 0, n_stop = 0, n_batch = 0;
  int n_phase[4] = {};
  for (int i = 0; i < n; ++i) {
    // Ledge, actor and lookups (target basis).
    std::memset(&ledge, 0, sizeof ledge);
    ledge.point = {r.uni(-100, 100), r.uni(-10, 60), r.uni(-100, 100)};
    ledge.normal = rand_dir(r);
    c.path = r.next();
    std::memcpy(ledge.handle, &c.path, 8);
    c.actorMat = rand_pose(r, 1);
    c.actorMat.r[3] = {ledge.point.x + r.uni(-3, 3), ledge.point.y - r.uni(-1, 3), ledge.point.z + r.uni(-3, 3), 1};
    c.actor[0] = r.chance(10) ? nullptr : &c.actorMat;
    c.apos = r.chance(80) ? Vec3{c.actorMat.r[3].x, c.actorMat.r[3].y, c.actorMat.r[3].z} : rand_vec(r, -100, 100);
    c.resolve = r.chance(80), c.hasComp = r.chance(80);
    uint16_t w88 = r.chance(50) ? 0 : 1;
    std::memcpy(c.ent + 0x88, &w88, 2);
    c.padd = rand_vec(r, -1, 1), c.pdir = rand_dir(r);
    // Engine answers.
    c.tip = pick(r, 0, 2), c.now = pick(r, 0, 2);
    c.ready = r.chance(50), c.hit[0] = r.chance(50), c.hit[1] = r.chance(60);
    c.hitPos = {ledge.point.x + pick(r, -1, 1), ledge.point.y + pick(r, -1, 1), ledge.point.z + pick(r, -1, 1)};
    c.moverMat = rand_pose(r, 1);
    c.moverMat.r[3] = {ledge.point.x + pick(r, -3, 3), ledge.point.y + pick(r, -3, 1), ledge.point.z + pick(r, -3, 3), 1};
    if (r.chance(5)) c.moverMat.r[3] = {ledge.point.x + r.uni(-0.3f, 0.3f), ledge.point.y, ledge.point.z, 1};
    c.rv = r.chance(5) ? Vec3{0, 0, 0} : rand_vec(r, -0.3f, 0.3f);
    c.rem = r.chance(10) ? Vec3{r.uni(-5e-4f, 5e-4f), r.uni(-5e-4f, 5e-4f), r.uni(-5e-4f, 5e-4f)} : rand_vec(r, -3, 3);
    if (r.chance(5)) c.rem.x = near(r, 0.001f, -1, 1), c.rem.z = 0.0f;
    if (r.chance(5)) c.rem.y = r.chance(50) ? -0.001f : std::nextafter(-0.001f, 0.0f);
    {
      const float a = r.uni(-3.2f, 3.2f), b = r.uni(-1, 1);
      c.root.q = r.chance(5) ? Quat{ext(r), 0, 0, 1} : Quat{0, std::sin(a) * b, 0, std::cos(a)};
      c.root.t = rand_vec(r, -2, 2);
    }
    for (int j : {0xa0, 0xa8}) c.graph[j] = uint8_t(r.next());
    c.ih = uint32_t(r.next());
    for (int off : {0x3f0, 0x3f4, 0x400}) {
      const float v = pick(r, 0, 1.5f);
      std::memcpy(c.inst + off, &v, 4);
    }
    c.wpos = rand_vec(r, -100, 100), c.wdir = rand_dir(r);
    c.sweepH[0] = uint32_t(r.next()), c.sweepH[1] = uint32_t(r.next());
    c.spawnH[0] = r.chance(80) ? uint32_t(r.next()) : 0, c.spawnH[1] = r.chance(80) ? uint32_t(r.next()) : 0;
    c.hasMover = r.chance(90), c.hasFx = r.chance(90), c.hasAct = r.chance(80), c.hasTicker = r.chance(70);
    void* p;
    p = c.hasMover ? c.moverE : nullptr, std::memcpy(c.cache + 0xf8, &p, 8);
    p = c.hasFx ? c.fxsys : nullptr, std::memcpy(c.cache + 0x2e8, &p, 8);
    p = c.hasAct ? c.act : nullptr, std::memcpy(c.cache + 0xa8, &p, 8);
    p = c.hasTicker ? c.ticker : nullptr, std::memcpy(c.cache + 0x240, &p, 8);
    for (size_t b = 0; b < sizeof c.moverE; b += 8) {
      const uint64_t v = r.next();
      std::memcpy(c.moverE + b, &v, 8);
    }

    // The processor.
    for (size_t b = 0x100; b < sizeof s0; ++b) reinterpret_cast<uint8_t*>(&s0)[b] = uint8_t(r.next());
    std::memset(s0.base, 0, sizeof s0.base);
    std::memcpy(s0.base, &vtable, 8);
    void* actorp = c.actor;
    std::memcpy(s0.base + 0x10, &actorp, 8);
    void* cachep = c.cache;
    std::memcpy(s0.base + 0xf0, &cachep, 8);
    const float scale = r.chance(80) ? 1.0f : pick(r, 0, 2);
    std::memcpy(s0.base + 0x18, &scale, 4);
    s0.base[0x25] = r.chance(80) ? 1 : uint8_t(r.next());
    s0.ledge = &ledge;
    s0.pathAdjust = r.chance(70) ? 0 : 1;
    s0.localTarget = r.chance(50) ? 0 : 1;
    s0.localPos = rand_vec(r, -1, 1);
    s0.localDir = r.chance(30) ? Vec3{-0.0f, -0.0f, -1.0f} : rand_dir(r);
    s0.awayDir = r.chance(50) ? Vec3{0, 0, 0} : rand_dir(r);
    s0.boneOff = rand_vec(r, -1, 1);
    s0.grab = rand_vec(r, -0.5f, 0.5f);
    s0.boneInv = rand_pose(r, 1);
    s0.grabDone = r.chance(50) ? 0 : 1;
    s0.f145 = r.chance(50) ? 0 : uint8_t(r.next());
    s0.sweep[0] = uint32_t(r.next()), s0.sweep[1] = s0.sweep[0] + 1 + uint32_t(r.next() % 1000);
    s0.yAcc = r.chance(30) ? 0.0f : pick(r, -1, 1);
    s0.tGrab = near(r, c.tip, 0, 1), s0.tEnd = near(r, c.tip, 0, 2);
    s0.tMid = r.chance(30) ? near(r, 0.0f, -1, 1) : near(r, c.now, 0, 2);
    s0.noEarly = r.chance(50) ? 0 : 1;
    s0.f2d7 = r.chance(50) ? 0 : uint8_t(r.next());
    s0.f2a1 = r.chance(50) ? 0 : uint8_t(r.next());
    s0.hspeed = r.chance(10) ? near(r, 0.0f, -1, 1) : pick(r, 0, 15);
    s0.fx[0] = r.chance(50) ? 0 : uint32_t(r.next()), s0.fx[1] = r.chance(50) ? 0 : uint32_t(r.next());
    s0.fxType = uint32_t(r.next() % 6);
    if (r.chance(5)) s0.fxType = uint32_t(r.next());
    s0.fxId = r.next();
    s0.fxStart = r.chance(30) ? c.tip : pick(r, 0, 2), s0.fxStop = r.chance(30) ? c.tip : pick(r, 0, 2);
    if (r.chance(20)) s0.fxStart = s0.fxStop = 1e30f;
    s0.activate = r.chance(50) ? 0 : uint8_t(r.next());

    // Exact boundaries: the mover at the target (zero distance), at distance 0.5 along x, and at squared
    // distance 1e-15 from a target at the origin.
    const int bnd = int(r.next() % 34);
    if (bnd == 2) {
      ledge.point = {0, 0, 0};
      const float a = r.uni(-3.2f, 3.2f);
      ledge.normal = {std::cos(a), 0.0f, std::sin(a)};
      s0.localTarget = 1, s0.pathAdjust = 0, s0.localPos = {0, 0, 0};
      s0.boneOff = {0, 0, 0}, s0.grab = {0, 0, 0};
      s0.boneInv.r[3] = {0, 0, 0, 1};
    }
    if (bnd < 3) {
      static ScaledLedgeProc tmp;
      tmp = s0;
      tmp.yAcc = s0.yAcc = 0.0f;
      Port port;
      const Mat4 tw = ScaledLedgeTargetWorld(tmp, port);
      c.log[0].clear();
      c.moverMat.r[3] = tw.r[3];
      const float step = r.chance(34) ? -INFINITY : r.chance(50) ? INFINITY : 0.0f;
      if (bnd == 0) n_tiny++;
      if (bnd == 1) {
        const float off = step == 0.0f ? 0.5f : std::nextafter(0.5f, step);
        c.moverMat.r[3].x = tw.r[3].x - off;
        n_b05 += tw.r[3].x - c.moverMat.r[3].x == 0.5f;
      }
      if (bnd == 2 && tw.r[3].x == 0.0f && tw.r[3].y == 0.0f) {
        float dx = __builtin_bit_cast(float, 0x3307d19cu);
        if (step != 0.0f) dx = std::nextafter(dx, step);
        c.moverMat.r[3].x = -dx;
        c.moverMat.r[3].y = -__builtin_bit_cast(float, 0x2d033d30u);
        n_bq++;
      }
    }

    const float dt = r.chance(5) ? ext(r) : r.uni(0.005f, 0.05f);
    for (int step = 0; step < 8; ++step) {
      pe = s0, pp = s0;
      std::memcpy(c.moverP, c.moverE, sizeof c.moverP);
      static uint8_t moverSaved[0x800];
      std::memcpy(moverSaved, c.moverE, sizeof moverSaved);
      for (int who = 0; who < 2; ++who) c.log[who].clear(), c.nSweep[who] = 0, c.nSpawn[who] = 0;
      Port port;
      c.procSweep = pe.sweep;
      switch (step) {
        case 0: {
          void* arr[2] = {&pe, &pe};
          o_batch(arr, 1, dt);
          c.procSweep = pp.sweep;
          ScaledLedgeUpdate(pp, dt, port);
          break;
        }
        case 1: o_grab(&pe, dt), c.procSweep = pp.sweep, ScaledLedgeGrab(pp, port); break;
        case 2: o_early(&pe, dt), c.procSweep = pp.sweep, ScaledLedgeEarly(pp, dt, port); break;
        case 3: o_hold(&pe, dt), c.procSweep = pp.sweep, ScaledLedgeHold(pp, dt, port); break;
        case 4: o_mid(&pe, dt), c.procSweep = pp.sweep, ScaledLedgeMid(pp, dt, port); break;
        case 5: o_late(&pe, dt), c.procSweep = pp.sweep, ScaledLedgeLate(pp, dt, port); break;
        case 6: o_tail(&pe, dt), c.procSweep = pp.sweep, ScaledLedgeTail(pp, port); break;
        case 7: o_exit(&pe), c.procSweep = pp.sweep, ScaledLedgeOnExit(pp, port); break;
      }
      char what[64];
      std::snprintf(what, sizeof what, "%s processor", names[step]);
      if (std::memcmp(&pp, &pe, sizeof pe))
        for (size_t b = 0; b < sizeof pe; ++b)
          if (reinterpret_cast<uint8_t*>(&pp)[b] != reinterpret_cast<uint8_t*>(&pe)[b]) {
            std::fprintf(stderr, "  case %d: %s first differs at +%#zx\n", i, what, b);
            break;
          }
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&pp), sizeof pp}, {reinterpret_cast<const uint8_t*>(&pe), sizeof pe},
                 what, i);
      std::snprintf(what, sizeof what, "%s mover", names[step]);
      k.eq_bytes({c.moverP, sizeof c.moverP}, {c.moverE, sizeof c.moverE}, what, i);
      std::memcpy(c.moverE, moverSaved, sizeof moverSaved);
      std::snprintf(what, sizeof what, "%s calls", names[step]);
      k.eq_bytes(c.log[0], c.log[1], what, i);
      if (step == 0 && (s0.base[0x25] & 3) == 1) {
        n_batch++;
        const int ph = c.tip > s0.tEnd ? 3 : !(c.tip >= s0.tGrab) ? (s0.noEarly ? 1 : 0) : !(0.0f >= s0.tMid) ? 2 : 1;
        n_phase[ph]++;
      }
      if (step == 1 && !s0.grabDone) (c.ready ? n_grabset : n_sweeps) += 1;
      if (step == 5 && s0.f2d7 && s0.hspeed > 0.0f) n_late_len++;
      if (step == 6 && c.tip > s0.fxStart && s0.fx[0] == 0) n_spawn++;
      if (step == 6 && c.tip > s0.fxStop) n_stop++;
    }
  }
  std::fprintf(stderr, "%d cases: %d batches (early %d, hold %d, mid %d, late %d), %d grab results, %d sweep issues, "
               "%d late with the hspeed length, %d effect spawns, %d effect stops, movers at the target %d, at 0.5 "
               "%d, at squared distance 1e-15 from the origin %d\n", n, n_batch, n_phase[0], n_phase[1], n_phase[2],
               n_phase[3], n_grabset, n_sweeps, n_late_len, n_spawn, n_stop, n_tiny, n_b05, n_bq);
  return k.report();
}
