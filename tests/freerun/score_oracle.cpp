// Oracle test of the HeroFreeRunTargeting candidate scores Score (port/freerun/search.cpp) against the original
// 0x10a3a50 in Spider-Man2.exe. Fake entities carry the test set's curves (plus two-point paths around the
// 0.3 m short-path limit); 0x34d2d20 resolves their handles, the component lookups 0x29bd860 / 0x29bea20
// return markup components (ClassInfo 0xb1f0c00), 0x29bd7b0 the LedgePath components, 0xfaa060 is stubbed to
// log the refreshed handle. Scores, candidates (entry flags) and refreshes are compared.
// Needs the game files. Usage: freerun_score_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "curves.h"
#include "msm2/freerun.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::freerun;
using ledgetest::CurveXform;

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

constexpr int kEnts = 32;
constexpr uint64_t kHandle0 = 0x5100000000ull;
constexpr uint32_t kComp0 = 0x7700;
struct alignas(16) FakeEntity {
  const CurveXform* xform;  // +0x00
  uint8_t _08[0x50];
  uint8_t list58[0x28];     // +0x58
  uint8_t list80[0x08];     // +0x80
  uint16_t lists;           // +0x88
  uint8_t _8a[0x76];
};
struct alignas(16) Markup {
  uint8_t _00[0x1c];
  uint32_t f1c;   // +0x1c
  uint8_t _20[0x113];
  uint8_t f133;   // +0x133
  uint8_t _134[0xc];
};
struct alignas(16) PathComp {
  uint8_t _00[0x78];
  uint64_t flags;  // +0x78
  uint8_t _80[7];
  uint8_t kind;    // +0x87
  uint8_t _88[0x18];
};
static_assert(offsetof(Markup, f133) == 0x133 && offsetof(PathComp, kind) == 0x87);

FakeEntity g_ent[kEnts];
Markup g_markup[kEnts];
bool g_hasMarkup[kEnts];
PathComp g_path[kEnts];
const void* g_markupCls;
std::vector<uint8_t> g_log[2];
int g_errors;

// Two-point paths: a straight curve with its points 0.3 m apart (+- a little), placed by one of the real
// curves' transforms.
struct TwoPoint {
  CurveXform x;
  Vec3 pts[2];
};
TwoPoint g_two[kEnts];

template <class T>
void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  g_log[who].insert(g_log[who].end(), b, b + sizeof v);
}
int ent_of(uint64_t handle) {
  return handle >= kHandle0 && handle < kHandle0 + kEnts ? int(handle - kHandle0) : -1;
}

MSABI void s_refresh(ledgetest::Entry* e) { val(1, e->handle); }
MSABI void* s_resolve(const uint64_t* h) {
  const int k = ent_of(*h);
  if (k < 0) return ++g_errors, nullptr;
  return &g_ent[k];
}
MSABI void* s_findcomp(uint8_t* list, const void* cls) {
  const int k = int((reinterpret_cast<FakeEntity*>(list - 0x80)) - g_ent);
  if (k < 0 || k >= kEnts || list != g_ent[k].list80 || cls != g_markupCls) return ++g_errors, nullptr;
  return g_hasMarkup[k] ? &g_markup[k] : nullptr;
}
MSABI void* s_listcomp(uint8_t* list, const void* cls) {
  const int k = int((reinterpret_cast<FakeEntity*>(list - 0x58)) - g_ent);
  if (k < 0 || k >= kEnts || list != g_ent[k].list58 || cls != g_markupCls) return ++g_errors, nullptr;
  return g_hasMarkup[k] ? &g_markup[k] : nullptr;
}
MSABI void* s_comp(const uint32_t* h) {
  if (*h < kComp0 || *h >= kComp0 + kEnts) return ++g_errors, nullptr;
  return &g_path[*h - kComp0];
}

struct World final : ScoreWorld {
  const ledge::CurveXform* resolve(uint64_t handle, Vec3*) override {
    val(0, handle);
    return nullptr;
  }
  bool markup(uint64_t handle, uint32_t* f1c, bool* f133) override {
    const int k = ent_of(handle);
    if (!g_hasMarkup[k]) return false;
    *f1c = g_markup[k].f1c, *f133 = g_markup[k].f133;
    return true;
  }
  void pathComponent(uint32_t handle, uint64_t* flags78, uint8_t* kind) override {
    *flags78 = g_path[handle - kComp0].flags, *kind = g_path[handle - kComp0].kind;
  }
  const ledge::CurveXform* transform(uint64_t handle) override {
    const CurveXform* x = g_ent[ent_of(handle)].xform;
    return x && x->f5c >> 24 == 4 ? x : nullptr;
  }
};

float odd(Rng& r, float v) {
  if (!r.chance(3)) return v;
  const float s[3] = {NAN, INFINITY, -0.0f};
  return s[r.next() % 3];
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"freerun_score_oracle"};
  Rng r(1);
  const auto curves = ledgetest::load_curves(argv[1], argv[2]);

  o.exe.patch_jump(0xfaa060, (const void*)&s_refresh);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findcomp);
  o.exe.patch_jump(0x29bea20, (const void*)&s_listcomp);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_comp);
  g_markupCls = &o.exe.ref<uint8_t>(0xb1f0c00);
  auto o_score = o.fn<MSABI void (*)(void*, CandidateScore*, SegCandidate*, uint32_t)>(0x10a3a50);

  static FreeRunTargeting oh, ph;
  static CandidateScore os[kCandidateCap], ps[kCandidateCap];
  static SegCandidate oc[kCandidateCap], pc[kCandidateCap];
  World world;
  int n_cand = 0, n_opposed = 0, n_short = 0, n_flip = 0;
  for (int i = 0; i < n; ++i) {
    for (int e = 0; e < kEnts; ++e) {
      std::memset(&g_ent[e], 0, sizeof g_ent[e]);
      const CurveXform& real = curves[r.next() % curves.size()].obj->x;
      if (r.chance(30)) {
        TwoPoint& t = g_two[e];
        t.x = real;
        const float len = r.chance(50) ? 0.3f * r.uni(0.98f, 1.02f) : r.uni(0, 2);
        const float yaw = r.uni(-3.2f, 3.2f);
        t.pts[0] = {real.curve.pts[0].x + r.uni(-5, 5), real.curve.pts[0].y + r.uni(-2, 2), real.curve.pts[0].z + r.uni(-5, 5)};
        t.pts[1] = {odd(r, t.pts[0].x + len * std::sin(yaw)), t.pts[0].y + r.uni(-0.1f, 0.1f), t.pts[0].z + len * std::cos(yaw)};
        t.x.curve.pts = t.pts;
        if (r.chance(50)) {
          // The recorded curves have identity rotations; some two-point paths get a yaw.
          const float a = r.uni(-3.2f, 3.2f), cs = std::cos(a), sn = std::sin(a);
          t.x.m.r[0] = {cs, 0.0f, -sn, 0.0f};
          t.x.m.r[2] = {sn, 0.0f, cs, 0.0f};
        }
        t.x.curve.npts = 2;
        g_ent[e].xform = &t.x;
      } else {
        g_ent[e].xform = &real;
      }
      g_ent[e].lists = r.chance(50) ? 0 : 1;
      g_hasMarkup[e] = r.chance(70);
      std::memset(&g_markup[e], 0, sizeof g_markup[e]);
      g_markup[e].f1c = uint32_t(r.next());
      g_markup[e].f133 = r.chance(30) ? uint8_t(1 + r.next() % 255) : 0;
      std::memset(&g_path[e], 0, sizeof g_path[e]);
      g_path[e].flags = r.chance(30) ? 0 : r.next() & r.next();
      g_path[e].kind = r.chance(60) ? 0 : r.chance(50) ? 4 : uint8_t(r.next() % 8);
    }
    oh.flag114 = r.chance(50);
    const Vec3 hero{r.uni(-500, 500), r.uni(0, 200), r.uni(-500, 500)};
    oh.frame.r[3] = {hero.x, hero.y, hero.z, 1.0f};
    ph.flag114 = oh.flag114, ph.frame = oh.frame;

    const uint32_t cnt = r.chance(3) ? 0 : 1 + uint32_t(r.next() % kCandidateCap);
    for (uint32_t j = 0; j < cnt; ++j) {
      SegCandidate& c = oc[j];
      for (size_t b = 0; b < sizeof c; ++b) reinterpret_cast<uint8_t*>(&c)[b] = uint8_t(r.next());
      c.e.handle = kHandle0 + r.next() % kEnts;
      c.compHandle = kComp0 + uint32_t(r.next() % kEnts);
      c.e.flag = r.chance(50) ? 0 : r.chance(50) ? 1 : uint8_t(r.next());
      const float yaw = r.uni(-3.2f, 3.2f);
      c.e.side = {odd(r, std::sin(yaw)), r.chance(80) ? 0.0f : r.uni(-0.2f, 0.2f), std::cos(yaw)};
      if (j && r.chance(40)) {
        // Near an earlier candidate, facing about the opposite way.
        const SegCandidate& p = oc[r.next() % j];
        c.e.point = {p.e.point.x + r.uni(-0.6f, 0.6f), odd(r, p.e.point.y + r.uni(-0.3f, 0.3f)), odd(r, p.e.point.z + r.uni(-0.6f, 0.6f))};
        const float s = (p.e.flag ? -1.0f : 1.0f) * (c.e.flag ? -1.0f : 1.0f);
        c.e.side = {-s * p.e.side.x + r.uni(-0.3f, 0.3f), -s * p.e.side.y, -s * p.e.side.z + r.uni(-0.3f, 0.3f)};
      } else {
        c.e.point = r.chance(3) ? hero : Vec3{hero.x + r.uni(-8, 8), hero.y + r.uni(-3, 3), hero.z + r.uni(-8, 8)};
      }
    }
    std::memcpy(pc, oc, sizeof(SegCandidate) * cnt);
    std::memset(os, 0, sizeof os), std::memset(ps, 0, sizeof ps);
    g_log[0].clear(), g_log[1].clear();
    o_score(&oh, os, oc, cnt);
    Score(ph, ps, pc, cnt, world);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(ps), sizeof(CandidateScore) * cnt},
               {reinterpret_cast<const uint8_t*>(os), sizeof(CandidateScore) * cnt}, "scores", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(pc), sizeof(SegCandidate) * cnt},
               {reinterpret_cast<const uint8_t*>(oc), sizeof(SegCandidate) * cnt}, "candidates", i);
    k.eq_bytes(g_log[0], g_log[1], "refreshes", i);
    n_cand += cnt;
    n_flip += int(g_log[1].size() / 8);
    for (uint32_t j = 0; j < cnt; ++j) {
      n_opposed += (os[j].flags & kScoreOpposed) != 0;
      n_short += (os[j].flags & kScoreShort) && os[j].kind != 4;
    }
  }
  k.eq_u32(uint32_t(g_errors), 0, "stub argument errors", 0);
  std::fprintf(stderr, "%d cases: %d candidates, %d opposed, %d short two-point paths, %d refreshed\n", n, n_cand,
               n_opposed, n_short, n_flip);
  return k.report();
}
