// Oracle test of ValidateWallRunPositionForSwing 0x113e080 (port/wallrun/entry.cpp) against the original in
// Spider-Man2.exe, with the query defaults 0xfa29b0, BasisFromDirectionPos 0x311dad0 and AngleBetween 0x31272c0
// running for real and the engine calls (state lookup 0x36742d0 / 0x29bd7b0, its class and ClassInfo_IsA,
// Swing_WorldAttachA, the hunter query 0xf9ede0, the LedgeRef build 0xfa51b0, the collision query and sweep) patched
// to logging stubs. The port runs on the same inputs with SwingWallCheckCalls logging the same way. Compares the
// result and the ordered call logs (with the query and the sweep's ends) on random states.
// Needs the game files. Usage: wallrun_swingvalid_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wallrun_entry.h"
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

float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float pick(Rng& r, float lo, float hi) { return r.chance(2) ? ext(r) : r.uni(lo, hi); }

enum Call : uint32_t { kState, kAnchor, kQuery, kFromHit, kSweep, kHitPos };

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t tm[0xb20] = {}, cache[0x300] = {}, machine[0x10] = {}, actor[0x10] = {}, hunter[0x10] = {};
  alignas(16) uint8_t rec[0x20] = {}, state[0x10] = {}, other[0x10] = {}, dummy[0x40] = {}, res[0x10] = {};
  const void* stateVt[0x10] = {};
  const void* swingCls = nullptr;
  uint32_t handle = 0;
  int stateKind = 0;  // 0 none, 1 a swing, 2 another state
  bool qok = false, sweepHit = false;
  Vec3 anchor{}, hitPos{};
  wallprobe::LedgeHit hit{};
  ledge::Entry ref0{};
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
int g_calls[8];
void call(int who, Call k) {
  val(who, uint32_t(k));
  g_calls[k] += who;
}
void need(bool ok) {
  if (!ok) std::abort();
}
void log_query(int who, const wallprobe::LedgeQuery& q) {
  uint8_t b[sizeof q];
  std::memcpy(b, &q, sizeof q);
  b[0x65] = b[0x66] = b[0x67] = 0;
  call(who, kQuery), put_bytes(who, b, sizeof b);
}

// The original's side.
MSABI void* s_rec(void* machine) {
  need(machine == c.machine);
  return c.rec;
}
MSABI void* s_lookup(const uint32_t* h) {
  need(*h == c.handle);
  call(1, kState), val(1, c.stateKind);
  return c.stateKind == 0 ? nullptr : c.stateKind == 1 ? (void*)c.state : (void*)c.other;
}
MSABI const void* s_class(void* s) { return s == c.state ? c.swingCls : c.dummy; }
MSABI bool s_isa(const void* cls, const void* target) {
  need(target == c.swingCls);
  return cls == target;
}
MSABI Vec3* s_anchor(void* s, Vec3* out) {
  need(s == c.state);
  call(1, kAnchor);
  *out = c.anchor;
  return out;
}
MSABI bool s_query(void* hunter, int list, const wallprobe::LedgeQuery* q, wallprobe::LedgeHit* hit, const void* skip,
                   int n) {
  need(hunter == c.hunter && list == 1 && skip == nullptr && n == 0);
  log_query(1, *q);
  *hit = c.hit;
  return c.qok;
}
MSABI void s_fromhit(ledge::Entry* e, const wallprobe::LedgeHit* h) {
  call(1, kFromHit), val(1, *h);
  *e = c.ref0;
}
MSABI void s_qinit(void* q, uint32_t type) {
  (void)q;
  need(type == 0xf);
}
MSABI void* s_actorref(void* actor) {
  need(actor == c.actor);
  return c.dummy;
}
MSABI void s_dummy() {}
MSABI void* s_sweep(void* world, void* q, const Vec3* from, const Vec3* to, float radius, const char*) {
  (void)world, (void)q;
  call(1, kSweep), val(1, *from), val(1, *to), val(1, radius);
  return c.sweepHit ? c.res : nullptr;
}
MSABI const Vec3* s_hitpos(uint8_t* res, int k) {
  need(k == 0 && res == c.res);
  call(1, kHitPos);
  return &c.hitPos;
}

struct Port final : SwingWallCheckCalls {
  bool SwingAnchor(Vec3* anchor) override {
    call(0, kState), val(0, c.stateKind);
    if (c.stateKind != 1) return false;
    call(0, kAnchor);
    *anchor = c.anchor;
    return true;
  }
  bool HasHunter() override {
    void* p;
    std::memcpy(&p, c.cache + 0x270, 8);
    return p;
  }
  bool HunterQuery(const wallprobe::LedgeQuery& q, wallprobe::LedgeHit* hit) override {
    log_query(0, q);
    *hit = c.hit;
    return c.qok;
  }
  void FromHit(ledge::Entry& e, const wallprobe::LedgeHit& h) override {
    call(0, kFromHit), val(0, h);
    e = c.ref0;
  }
  bool Sweep(const Vec3& from, const Vec3& to, float radius, Vec3* hit) override {
    call(0, kSweep), val(0, from), val(0, to), val(0, radius);
    if (!c.sweepHit) return false;
    call(0, kHitPos);
    *hit = c.hitPos;
    return true;
  }
};

Vec3 flat_dir(Rng& r) {
  const float a = r.uni(-3.2f, 3.2f);
  return {std::cos(a), r.chance(70) ? 0.0f : r.uni(-0.4f, 0.4f), std::sin(a)};
}
template <class T>
void put(uint8_t* base, size_t off, T v) {
  std::memcpy(base + off, &v, sizeof v);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"wallrun_swingvalid_oracle"};
  Rng r(1);

  const struct {
    uint64_t rva;
    const void* fn;
  } stubs[] = {
      {0x36742d0, (const void*)&s_rec},     {0x29bd7b0, (const void*)&s_lookup},
      {0x29ba530, (const void*)&s_isa},     {0x1339490, (const void*)&s_anchor},
      {0xf9ede0, (const void*)&s_query},    {0xfa51b0, (const void*)&s_fromhit},
      {0x2bcdee0, (const void*)&s_qinit},   {0x2be4170, (const void*)&s_actorref},
      {0x2bd6cd0, (const void*)&s_dummy},   {0x2bd6bc0, (const void*)&s_dummy},
      {0x2bd6b90, (const void*)&s_dummy},   {0x2c00950, (const void*)&s_sweep},
      {0x2bf1a40, (const void*)&s_hitpos},
  };
  for (const auto& s : stubs) o.exe.patch_jump(s.rva, s.fn);
  c.swingCls = &o.exe.ref<uint8_t>(0xb24b850);
  c.stateVt[0x48 / 8] = (const void*)&s_class;
  const void* p = c.stateVt;
  std::memcpy(c.state, &p, 8), std::memcpy(c.other, &p, 8);
  auto o_valid = o.fn<MSABI bool (*)(void*, const Vec3*, const Vec3*, const Vec3*)>(0x113e080);

  int n_true = 0, n_swing = 0;
  for (int i = 0; i < n; ++i) {
    std::memset(c.tm, 0, sizeof c.tm);
    p = c.actor, put(c.tm, 0x10, p);
    p = c.machine, put(c.tm, 0x50, p);
    p = c.cache, put(c.tm, 0x658, p);
    c.handle = uint32_t(r.next());
    put(c.rec, 0x1c, c.handle);
    c.stateKind = r.chance(85) ? 1 : r.chance(50) ? 0 : 2;
    std::memset(c.cache, 0, sizeof c.cache);
    p = r.chance(85) ? (void*)c.hunter : nullptr, put(c.cache, 0x270, p);

    // The hero, the wall point ahead, the anchor around. The rope check fails only with the wall point more than
    // 20 m from the hero's chest, so a third of the cases put it 15-80 m away.
    const Vec3 hero{r.uni(-500, 500), r.uni(0, 150), r.uni(-500, 500)};
    put(c.tm, 0x710, hero);
    Vec3 N = flat_dir(r);
    const float l = std::sqrt(N.x * N.x + N.y * N.y + N.z * N.z);
    N = {N.x / l, N.y / l, N.z / l};
    if (r.chance(5)) N = {0, 0, r.chance(50) ? 1.0f : -1.0f};
    const float ahead = r.chance(33) ? r.uni(15, 80) : r.uni(0.5f, 15), aside = r.uni(-5, 5);
    Vec3 P{hero.x - N.x * ahead + N.z * aside, hero.y + r.uni(-3, 8), hero.z - N.z * ahead - N.x * aside};
    Vec3 v{r.uni(-40, 40), r.uni(-20, 20), r.uni(-40, 40)};
    if (r.chance(10)) v = {-N.x * r.uni(1, 40), v.y, -N.z * r.uni(1, 40)};
    if (r.chance(3)) v.x = v.z = 0.0f;
    // Finite: AngleBetween's acosf of NaN takes ucrtbase's error path through unbound imports.
    if (r.chance(2)) v.x = r.chance(50) ? -0.0f : 1e30f;
    const float far = r.uni(0, 90), up = r.uni(-10, 60);
    c.anchor = {hero.x + r.uni(-1, 1) * far, hero.y + up, hero.z + r.uni(-1, 1) * far};
    if (r.chance(3)) c.anchor = {hero.x, hero.y + 0.5f, hero.z};
    if (r.chance(2)) c.anchor = {P.x + N.x, P.y + N.y, P.z + N.z};
    if (r.chance(1)) c.anchor = {ext(r), ext(r), ext(r)};
    if (r.chance(1)) P = {ext(r), ext(r), ext(r)};

    // The ledge: near the wall point, its side the wall normal or not; the sweep hit 3 m behind its edge (exactly,
    // one ulp around, or anywhere).
    c.qok = r.chance(60);
    for (size_t b = 0; b < sizeof c.hit; ++b) reinterpret_cast<uint8_t*>(&c.hit)[b] = uint8_t(r.next());
    std::memset(&c.ref0, 0, sizeof c.ref0);
    c.ref0.f00 = uint32_t(r.next());
    c.ref0.point = {P.x + r.uni(-1, 1), P.y + r.uni(0, 3.5f), P.z + r.uni(-1, 1)};
    Vec3 s = r.chance(70) ? N : flat_dir(r);
    const bool axis = r.chance(20);
    if (axis) s = {0, 0, r.chance(50) ? 1.0f : -1.0f};
    c.ref0.side = s;
    c.ref0.tangent = {-s.z, 0, s.x};
    c.ref0.handle = r.next();
    c.ref0.t = pick(r, 0, 10);
    c.sweepHit = r.chance(70);
    float back = r.chance(40) ? -3.0f : r.uni(-8, 1);
    if (r.chance(30)) back = std::nextafter(back, r.chance(50) ? INFINITY : -INFINITY);
    c.hitPos = {c.ref0.point.x + s.x * back, c.ref0.point.y + r.uni(0.5f, 1.5f), c.ref0.point.z + s.z * back};
    if (axis) c.hitPos.x = c.ref0.point.x, c.hitPos.y = c.ref0.point.y;
    if (r.chance(1)) c.hitPos = {ext(r), ext(r), ext(r)};

    for (auto& lg : c.log) lg.clear();
    const bool re = o_valid(c.tm, &P, &N, &v);
    Port port;
    const bool rp = ValidateWallRunPositionForSwing(hero, P, N, v, port);

    k.eq_bytes({reinterpret_cast<const uint8_t*>(&rp), 1}, {reinterpret_cast<const uint8_t*>(&re), 1}, "result", i);
    k.eq_bytes(c.log[0], c.log[1], "calls", i);
    n_true += re;
    n_swing += c.stateKind == 1;
  }
  std::fprintf(stderr, "%d cases: %d true, %d in a swing; original calls: queries %d, sweeps %d, hit positions %d\n",
               n, n_true, n_swing, g_calls[kQuery], g_calls[kSweep], g_calls[kHitPos]);
  return k.report();
}
