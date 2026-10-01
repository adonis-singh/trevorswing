// Oracle test of the wall run lane jumps, HeroStateWallRunBaseLocal vf23 0x1414990 and vf24 0x1414cb0
// (port/wallrun/lane.cpp), and TryWallCrawlTransition 0x1427930 (port/wallrun/tocrawl.cpp): the originals from
// Spider-Man2.exe with their engine callees patched to logging stubs, and the port with WallRunLaneCalls /
// WallRunToCrawlCalls logging the same way, on random drivers, lane volumes, velocities and ledge points.
// Compares the results and the call logs (arguments, order and the request blocks).
// Needs the game files. Usage: wallrun_lane_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wallrun_lane.h"
#include "msm2/wallrun_tocrawl.h"
#include "oracle.h"
#include "recording.h"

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
  float any(float range) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return std::nanf("");
      case 3: return -std::nanf("0x123");
      case 4: return 1e30f;
      case 5: return 1e-41f;
      default: return uni(-range, range);
    }
  }
};

enum LnCall : uint32_t {
  kPos, kVol, kF113df60, kPressed, kEnt, kComp, kEnds, kCtorLane, kRequest, kVolDodge, kF29ba730, kTmVel,
  kCtorDodge, kLedge, kQCtor, kQActor, kQFilter, kQExclude, kSweep, kQDtor, kWallCrawl
};

constexpr size_t kLaneReq = 0x70, kDodgeReq = 0x60;

struct LnCtx {
  const uint8_t* base = nullptr;
  std::vector<uint8_t> log[2];
  std::vector<uint32_t> ids[2];
  // Answers.
  bool actor_m_ok = false, vol = false, ent = false, comp = false, vdodge = false, request = false, pressed[2] = {};
  Vec3 pos{}, v{}, a{}, b{};
  uint32_t da = 0, db = 0;
  float dt = 0;
  uint64_t ent_handle = 0, h140 = 0;
  // TryWallCrawlTransition: ledge point, the second actor position, sweep answers, crawl transition answer.
  bool ledge = false, crawl = false, sweep[3] = {};
  int n_pos = 0, n_sweep = 0;
  Vec3 L{}, pos2{};
  const void* tm_vtable[0xb0] = {};
  alignas(16) uint8_t drv[0x480] = {}, W[0x10] = {}, world[0x10] = {}, tm[0x800] = {}, cache[0x200] = {}, actor[0x10] = {}, buttons[0x10] = {},
                      gate[0x400] = {}, vol_obj[0x60] = {}, holder[0x10] = {}, shape[0x60] = {}, ent_obj[0x90] = {},
                      comp_obj[0x10] = {};
  alignas(16) Mat4 actor_m{};
} ln;

void ln_put(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  ln.log[who].insert(ln.log[who].end(), b, b + n);
}
template <class T>
void ln_val(int who, T v) {
  ln_put(who, &v, sizeof v);
}
void ln_call(int who, LnCall c) {
  ln.ids[who].push_back(c);
  ln_val(who, uint32_t(c));
}
void ln_vec(int who, const Vec3& v) { ln_put(who, &v, 12); }
void need(bool ok) {
  if (!ok) std::abort();
}

// Shared loggers: the same bytes for the port's and the original's side.
bool log_pressed(int who, uint32_t hash, float t, uint32_t a, uint8_t b) {
  ln_call(who, kPressed);
  ln_val(who, hash), ln_val(who, t), ln_val(who, a), ln_val(who, b);
  return ln.pressed[hash == 0x5f911068];
}
void log_request(int who, uint32_t cls, const uint8_t* q, size_t n) {
  ln_call(who, kRequest);
  ln_val(who, cls), ln_put(who, q, n);
}

// The port's side.
const Vec3& actor_pos(int who) {
  ln_call(who, kPos);
  return ln.n_pos++ ? ln.pos2 : ln.pos;
}
bool log_sweep(int who, const Vec3& from, const Vec3& to, float r, uint8_t q14) {
  ln_call(who, kSweep), ln_vec(who, from), ln_vec(who, to), ln_val(who, r), ln_val(who, q14);
  return ln.sweep[ln.n_sweep++];
}
void log_crawl(int who, const Vec3& p, const Vec3& n, uint32_t h, const Vec3& vd) {
  ln_call(who, kWallCrawl), ln_vec(who, p), ln_vec(who, n), ln_val(who, h), ln_vec(who, vd);
}

struct LnPort final : WallRunLaneCalls, WallRunToCrawlCalls {
  Vec3 ActorPosition() override { return actor_pos(0); }
  bool LedgePoint(Vec3* p) override {
    ln_call(0, kLedge);
    if (ln.ledge) *p = ln.L;
    return ln.ledge;
  }
  void QueryBegin() override {
    ln_call(0, kQCtor), ln_val(0, 3), ln_call(0, kQActor), ln_call(0, kQFilter), ln_call(0, kQExclude);
  }
  void QueryEnd() override { ln_call(0, kQDtor); }
  bool SphereHit(const Vec3& from, const Vec3& to, float r) override { return log_sweep(0, from, to, r, 0xfe); }
  bool TransitionWallCrawl(const Vec3& p, const Vec3& n, uint32_t h, const Vec3& vd) override {
    log_crawl(0, p, n, h, vd);
    return ln.crawl;
  }
  const Mat4& ActorMatrix() override {
    if (ln.actor_m_ok) return ln.actor_m;
    return *reinterpret_cast<const Mat4*>(ln.base + 0xa019980);
  }
  bool FindVolume(const Vec3& p) override { return ln_call(0, kVol), ln_vec(0, p), ln.vol; }
  void Tm113df60() override { ln_call(0, kF113df60); }
  const Mat4& VolumeBox(float* half_width) override {
    std::memcpy(half_width, ln.shape + 0x50, 4);
    return *reinterpret_cast<const Mat4*>(ln.shape);
  }
  uint32_t VolumeLane(bool positive) override {
    uint32_t h;
    std::memcpy(&h, ln.vol_obj + (positive ? 0x4c : 0x50), 4);
    return h;
  }
  bool VolumeDodge(uint32_t* a, uint32_t* b, float* t) override {
    ln_call(0, kVolDodge), ln_val(0, *a), ln_val(0, *b), ln_val(0, *t);
    if (!ln.vdodge) return false;
    *a = ln.da, *b = ln.db, *t = ln.dt;
    return true;
  }
  void Volume29ba730() override { ln_call(0, kF29ba730); }
  bool HasButtons() override { return ln.buttons[0]; }
  bool Pressed(uint32_t hash) override { return log_pressed(0, hash, 0.2f, 0, 0); }
  bool DodgeAllowed() override { return !ln.gate[0] || ln.gate[0x3a0]; }
  bool LaneComponent(uint32_t handle) override {
    ln_call(0, kEnt), ln_val(0, handle);
    if (!ln.ent) return false;
    ln_call(0, kComp), ln_val(0, uint32_t(0xb261ef0));
    return ln.comp;
  }
  void LaneEnds(const Vec3& p, Vec3* a, Vec3* b) override {
    ln_call(0, kEnds), ln_vec(0, p);
    *a = ln.a, *b = ln.b;
  }
  Vec3 TmVelocity() override { return ln_call(0, kTmVel), ln.v; }
  bool RequestLaneJump(const Vec3& point, const Vec3& normal, const Vec3& a, const Vec3& b) override {
    ln_call(0, kCtorLane);
    uint8_t q[kLaneReq];
    std::memset(q, 0xcd, sizeof q);
    std::memcpy(q + 0x2c, &point, 12), std::memcpy(q + 0x38, &normal, 12), std::memcpy(q + 0x44, &ln.ent_handle, 8);
    std::memcpy(q + 0x4c, &a, 12), std::memcpy(q + 0x58, &b, 12);
    log_request(0, 0xb25e860, q, sizeof q);
    return ln.request;
  }
  bool RequestDodge(const WallRunDodgeRequest& r) override {
    ln_call(0, kCtorDodge);
    uint8_t q[kDodgeReq];
    std::memset(q, 0xcd, sizeof q);
    std::memcpy(q + 0x24, &ln.h140, 8), std::memcpy(q + 0x2c, &r.point, 12), std::memcpy(q + 0x38, &r.normal, 12);
    std::memcpy(q + 0x44, &r.target, 12), std::memcpy(q + 0x50, &r.a, 4), std::memcpy(q + 0x54, &r.b, 4);
    std::memcpy(q + 0x58, &r.speed, 4);
    log_request(0, 0xb25e960, q, sizeof q);
    return ln.request;
  }
};

// The original's side.
MSABI const Vec3* s_pos(void* d) { return need(d == ln.drv), &actor_pos(1); }
MSABI bool s_ledge(void* w, Vec3* p) {
  need(w == ln.W);
  ln_call(1, kLedge);
  if (ln.ledge) *p = ln.L;
  return ln.ledge;
}
MSABI void* s_q_ctor(uint8_t* q, int kind) {
  std::memset(q, 0xff, 0x20);
  ln_call(1, kQCtor), ln_val(1, kind);
  return q;
}
MSABI void* s_q_actor(void* actor) { return need(actor == ln.actor), ln_call(1, kQActor), ln.world; }
MSABI void s_q_filter(void*, void* x) { need(x == ln.world), ln_call(1, kQFilter); }
MSABI void s_q_exclude(void*, void* actor) { need(actor == ln.actor), ln_call(1, kQExclude); }
MSABI void s_q_dtor(void*) { ln_call(1, kQDtor); }
MSABI void* s_sweep(void* world, const uint8_t* q, const Vec3* from, const Vec3* to, float r, const char*) {
  need(world == ln.world);
  return log_sweep(1, *from, *to, r, q[0x14]) ? ln.world : nullptr;
}
MSABI bool s_wallcrawl(void* tm, const Vec3* p, const Vec3* n, uint32_t h, const Vec3* vd) {
  need(tm == ln.tm);
  log_crawl(1, *p, *n, h, *vd);
  return ln.crawl;
}
MSABI void* s_vol(const Vec3* p) {
  ln_call(1, kVol), ln_vec(1, *p);
  return ln.vol ? ln.vol_obj : nullptr;
}
MSABI void s_113df60(void* tm) { need(tm == ln.tm), ln_call(1, kF113df60); }
MSABI bool s_pressed(void* bc, uint32_t hash, float t, uint32_t a, uint8_t b) {
  need(bc == (ln.buttons[0] ? ln.buttons : nullptr));
  return log_pressed(1, hash, t, a, b);
}
MSABI void* s_ent(const uint32_t* h) {
  ln_call(1, kEnt), ln_val(1, *h);
  return ln.ent ? ln.ent_obj : nullptr;
}
MSABI void* s_comp(const void* cls) {
  ln_call(1, kComp), ln_val(1, uint32_t((const uint8_t*)cls - ln.base));
  return ln.comp ? ln.comp_obj : nullptr;
}
MSABI void* s_comp_860(void* list, const void* cls) { return need(list == ln.ent_obj + 0x80), s_comp(cls); }
MSABI void* s_comp_a20(void* list, const void* cls) { return need(list == ln.ent_obj + 0x58), s_comp(cls); }
MSABI void s_ends(void* comp, const Vec3* p, Vec3* a, Vec3* b) {
  need(comp == ln.comp_obj);
  ln_call(1, kEnds), ln_vec(1, *p);
  *a = ln.a, *b = ln.b;
}
MSABI void s_ctor_lane(uint8_t* q) { std::memset(q, 0xcd, kLaneReq), ln_call(1, kCtorLane); }
MSABI void s_ctor_dodge(uint8_t* q) { std::memset(q, 0xcd, kDodgeReq), ln_call(1, kCtorDodge); }
MSABI void* s_handle_ent(void* out, void* ent) {
  need(ent == ln.ent_obj);
  std::memcpy(out, &ln.ent_handle, 8);
  return out;
}
MSABI void* s_handle_140(void* out, const void* h) {
  need(h == ln.drv + 0x140);
  std::memcpy(out, &ln.h140, 8);
  return out;
}
MSABI bool s_request(void* d, const void* cls, const uint8_t* q) {
  need(d == ln.drv);
  const uint32_t c = uint32_t((const uint8_t*)cls - ln.base);
  log_request(1, c, q, c == 0xb25e860 ? kLaneReq : kDodgeReq);
  return ln.request;
}
MSABI bool s_vdodge(void* vol, uint32_t* a, uint32_t* b, float* t) {
  need(vol == ln.vol_obj);
  ln_call(1, kVolDodge), ln_val(1, *a), ln_val(1, *b), ln_val(1, *t);
  if (!ln.vdodge) return false;
  *a = ln.da, *b = ln.db, *t = ln.dt;
  return true;
}
MSABI void* s_29ba730(void* vol, uint8_t* out) {
  need(vol == ln.vol_obj);
  ln_call(1, kF29ba730);
  std::memset(out, 0xab, 4);
  return out;
}
MSABI Vec3* s_tmvel(void* tm, Vec3* out) {
  need(tm == ln.tm);
  ln_call(1, kTmVel);
  *out = ln.v;
  return out;
}

void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}

Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }
Vec3 maybe_nan(Rng& r, Vec3 v) {
  if (r.chance(3)) (&v.x)[r.next() % 3] = std::nanf("");
  return v;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_lane_oracle"};
  Rng r(1);
  ln.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x29ba760, (const void*)&s_pos},        {0x145e650, (const void*)&s_vol},
      {0x113df60, (const void*)&s_113df60},    {0x1056720, (const void*)&s_pressed},
      {0x28a8970, (const void*)&s_ent},        {0x29bd860, (const void*)&s_comp_860},
      {0x29bea20, (const void*)&s_comp_a20},   {0x145e760, (const void*)&s_ends},
      {0x141d840, (const void*)&s_ctor_lane},  {0x141e5b0, (const void*)&s_ctor_dodge},
      {0x34d2ea0, (const void*)&s_handle_ent}, {0x34d2ae0, (const void*)&s_handle_140},
      {0x119fac0, (const void*)&s_request},    {0x145e620, (const void*)&s_vdodge},
      {0x29ba730, (const void*)&s_29ba730},    {0x1136cd0, (const void*)&s_tmvel},
      {0xf509c0, (const void*)&s_ledge},       {0x2bcdee0, (const void*)&s_q_ctor},
      {0x2be4170, (const void*)&s_q_actor},    {0x2bd6cd0, (const void*)&s_q_filter},
      {0x2bd6bc0, (const void*)&s_q_exclude},  {0x2bd6b90, (const void*)&s_q_dtor},
      {0x2c00950, (const void*)&s_sweep},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  put64(ln.drv + 0x10, ln.actor);
  put64(ln.drv + 0x110, ln.tm);
  put64(ln.drv + 0x128, ln.cache);
  put64(ln.vol_obj + 0x10, ln.holder);
  put64(ln.holder, ln.shape);
  ln.shape[0x5f] = 2;
  put64(ln.cache + 0x290, ln.W);
  ln.tm_vtable[0x520 / 8] = (const void*)&s_wallcrawl;
  put64(ln.tm, ln.tm_vtable);
  o.exe.ref<uint64_t>(0x9f57530) = (uint64_t)ln.world;
  auto o_crawl = o.fn<MSABI bool (*)(void*)>(0x1427930);
  const WallRunMove& drv = *reinterpret_cast<const WallRunMove*>(ln.drv);
  auto o_lane = o.fn<MSABI bool (*)(void*, const Vec3*, const Vec3*, const Vec3*)>(0x1414990);
  auto o_dodge = o.fn<MSABI bool (*)(void*, const Vec3*, const Vec3*, const Vec3*)>(0x1414cb0);

  int n_edge = 0, n_lane_req = 0, n_dodge_req = 0, n_sweeps = 0, n_crawl_calls = 0, n_true[3] = {};
  for (int i = 0; i < n; ++i) {
    const uint32_t f7c0 = r.chance(60) ? 0u : uint32_t(r.next());
    put(ln.tm + 0x7c0, f7c0);
    ln.pos = {r.uni(-1000, 1000), r.uni(-50, 300), r.uni(-1000, 1000)};
    const Vec3 point = maybe_nan(r, ln.pos + unit(r)), normal = maybe_nan(r, unit(r));
    ln.vol = r.chance(80);

    // Lane box around the actor: the actor's lateral offset near +-half width.
    Mat4 box{};
    const Vec3 side = r.chance(90) ? unit(r) : Vec3{r.any(1), r.any(1), r.any(1)}, up = unit(r);
    const float hw = r.chance(5) ? r.any(5) : r.uni(0.5f, 5);
    const float lx = (r.chance(50) ? hw : -hw) + (r.chance(60) ? r.uni(-1.5f, 1.5f) : r.uni(-8, 8));
    const Vec3 t = ln.pos - side * lx + up * r.uni(-3, 3);
    box.r[0] = {side.x, side.y, side.z, r.any(1)};
    box.r[1] = {up.x, up.y, up.z, r.any(1)};
    box.r[2] = {r.any(1), r.any(1), r.any(1), r.any(1)};
    box.r[3] = {t.x, t.y, t.z, r.any(1)};
    std::memcpy(ln.shape, &box, sizeof box);
    put(ln.shape + 0x50, hw), put(ln.shape + 0x54, r.any(5));
    put(ln.vol_obj + 0x4c, uint32_t(r.next())), put(ln.vol_obj + 0x50, uint32_t(r.next()));
    Vec3 stick = r.chance(70) ? Norm(side * r.uni(-1, 1) + unit(r) * r.uni(0, 1)) : unit(r);
    if (r.chance(3)) stick = {0, 0, 0};
    stick = maybe_nan(r, stick);
    if (r.chance(4)) {
      // Exact arithmetic on the edge test (|dot| * 0.75 + 0.5 == |hw - |lx||) and the |dot| = 0.5 gate.
      ln.pos = {100, 20, -50};
      const float s = r.chance(50) ? 0.5f : 1.0f, x = r.chance(50) ? 2.0f : -2.0f;
      box.r[0] = {1, 0, 0, 0}, box.r[3] = {100 - x, 25, -40, 1};
      std::memcpy(ln.shape, &box, sizeof box);
      put(ln.shape + 0x50, r.chance(70) ? 2.5f + 0.75f * s : r.uni(0, 5));
      stick = {r.chance(50) ? s : -s, r.uni(-1, 1), r.uni(-1, 1)};
    }

    ln.pressed[0] = r.chance(40), ln.pressed[1] = r.chance(40);
    ln.ent = r.chance(85), ln.comp = r.chance(85), ln.request = r.chance(80);
    put<uint16_t>(ln.ent_obj + 0x88, uint16_t(r.chance(50) ? 0 : r.next() % 4));
    ln.a = unit(r), ln.b = unit(r);
    ln.ent_handle = r.next(), ln.h140 = r.next();
    put(ln.drv + 0x140, uint32_t(ln.h140));

    // Dodge: actor matrix, buttons, gate, volume answers and the velocity.
    ln.actor_m_ok = r.chance(85);
    put64(ln.actor, ln.actor_m_ok ? &ln.actor_m : nullptr);
    for (int j = 0; j < 4; ++j) ln.actor_m.r[j] = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    ln.actor_m.r[3] = {ln.pos.x, ln.pos.y, ln.pos.z, 1};
    ln.buttons[0] = uint8_t(r.chance(85));
    put64(ln.cache + 0x68, ln.buttons[0] ? ln.buttons : nullptr);
    ln.gate[0] = uint8_t(r.chance(50));
    ln.gate[0x3a0] = uint8_t(r.chance(50) ? 0 : r.next() | 1);
    put64(ln.cache + 0x198, ln.gate[0] ? ln.gate : nullptr);
    ln.vdodge = r.chance(70);
    ln.da = uint32_t(r.next()), ln.db = uint32_t(r.next()), ln.dt = r.any(5);
    switch (r.next() % 8) {
      case 0: ln.v = {0, 0, 0}; break;
      case 1: ln.v = {r.any(20), r.any(20), r.any(20)}; break;
      case 2: ln.v = maybe_nan(r, unit(r) * r.uni(0, 25)), (&ln.v.x)[r.next() % 3] = std::nanf(""); break;
      default: ln.v = unit(r) * r.uni(0, 25);
    }

    // TryWallCrawlTransition: a wall normal, the ledge point around the -1.75 gate, the wall point.
    const Vec3 wn = r.chance(90) ? Norm({r.uni(-1, 1), r.chance(70) ? 0.0f : r.uni(-0.3f, 0.3f), r.uni(-1, 1)})
                                 : Vec3{r.any(1), r.any(1), r.any(1)};
    put(ln.drv + 0x35c, r.chance(3) ? Vec3{0, r.uni(-1, 1), 0} : wn);
    put(ln.drv + 0x344, maybe_nan(r, ln.pos - wn * r.uni(0.2f, 0.8f) + unit(r) * r.uni(0, 0.5f)));
    put(ln.drv + 0x374, maybe_nan(r, unit(r)));
    put(ln.drv + 0x24c, maybe_nan(r, unit(r)));
    ln.ledge = r.chance(85), ln.crawl = r.chance(70);
    const float along = r.chance(30) ? -1.75f + r.uni(-0.01f, 0.01f) : r.uni(-4, 2);
    ln.L = maybe_nan(r, ln.pos + wn * along + Vec3{r.uni(-1, 1), r.uni(-1, 3), r.uni(-1, 1)});
    ln.pos2 = r.chance(50) ? ln.pos : ln.pos + unit(r) * r.uni(0, 2);
    if (r.chance(10)) ln.pos2.y = ln.L.y - 0.75f;
    if (r.chance(3)) ln.pos2.y = std::nanf("");
    if (r.chance(3)) {
      // Exactly on the gate: (L - A) . n = -1.75.
      ln.pos = {100, 20, -50}, ln.L = {98.25f, r.uni(15, 25), -50};
      put(ln.drv + 0x35c, Vec3{1, 0, 0});
    }
    for (bool& b : ln.sweep) b = r.chance(r.chance(50) ? 20 : 60);

    for (int who = 0; who < 2; ++who) ln.log[who].clear(), ln.ids[who].clear();
    static LnPort port;
    ln.n_pos = 0;
    const bool la = o_lane(ln.drv, &stick, &point, &normal);
    ln.n_pos = 0;
    const bool lb = LaneJump(f7c0, stick, point, normal, port);
    k.eq_u32(lb, la, "0x1414990 result", i);
    k.eq_bytes(ln.log[0], ln.log[1], "0x1414990 calls", i);
    for (uint32_t c : ln.ids[1]) n_lane_req += c == kCtorLane, n_edge += c == kEnt;
    n_true[0] += la;

    for (int who = 0; who < 2; ++who) ln.log[who].clear(), ln.ids[who].clear();
    const bool da = o_dodge(ln.drv, &stick, &point, &normal);
    const bool db = LaneJumpDodge(f7c0, point, normal, port);
    k.eq_u32(db, da, "0x1414cb0 result", i);
    k.eq_bytes(ln.log[0], ln.log[1], "0x1414cb0 calls", i);
    for (uint32_t c : ln.ids[1]) n_dodge_req += c == kCtorDodge;
    n_true[1] += da;

    for (int who = 0; who < 2; ++who) ln.log[who].clear(), ln.ids[who].clear();
    ln.n_pos = 0, ln.n_sweep = 0;
    const bool ca = o_crawl(ln.drv);
    ln.n_pos = 0, ln.n_sweep = 0;
    const bool cb = TryWallCrawlTransition(drv, port);
    k.eq_u32(cb, ca, "0x1427930 result", i);
    k.eq_bytes(ln.log[0], ln.log[1], "0x1427930 calls", i);
    for (uint32_t c : ln.ids[1]) n_sweeps += c == kSweep, n_crawl_calls += c == kWallCrawl;
    n_true[2] += ca;
  }
  std::fprintf(stderr,
               "0x1414990: %d lane lookups, %d requests, %d true; 0x1414cb0: %d requests, %d true; 0x1427930: %d "
               "sweeps, %d crawl transitions, %d true\n",
               n_edge, n_lane_req, n_true[0], n_dodge_req, n_true[1], n_sweeps, n_crawl_calls, n_true[2]);
  return k.report();
}
