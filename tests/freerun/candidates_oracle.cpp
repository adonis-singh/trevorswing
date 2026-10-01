// Oracle test of the HeroFreeRunTargeting candidate pass Candidates (port/freerun/search.cpp) against the
// original 0x10a00d0 in Spider-Man2.exe. Fake entities carry the test set's curves (lp_curve records rebuilt
// with InitFromBaked); 0x34d2d20 resolves their handles, the component lookups 0x29bd860 / 0x29bea20 return
// their LedgePath components, 0xfaa060 is stubbed to log the refreshed handle. The segment query, the curve
// math and the sort 0x3080580 run for real. Lines that make a 3D segment test 0x30d4880 fail on a listed path
// are skipped (the original then reads uninitialised stack, docs/re/abilities/free-run.md).
// Needs the game files. Usage: freerun_candidates_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "curves.h"
#include "msm2/freerun.h"
#include "msm2/launch_gather.h"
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

constexpr int kEnts = 48;
constexpr uint64_t kHandle0 = 0x5100000000ull;
struct alignas(16) FakeEntity {
  const CurveXform* xform;  // +0x00
  uint8_t _08[0x50];
  uint8_t list58[0x28];     // +0x58
  uint8_t list80[0x08];     // +0x80
  uint16_t lists;           // +0x88
  uint8_t _8a[0x76];
};
struct alignas(16) FakeComp {
  uint8_t _00[0x10];
  const FakeEntity* owner;  // +0x10
  uint8_t _18[4];
  uint32_t compHandle;         // +0x1c
  uint8_t _20[0x58];
  uint32_t flags78;         // +0x78
  uint8_t _7c[0x84];
};
static_assert(offsetof(FakeEntity, lists) == 0x88 && offsetof(FakeComp, flags78) == 0x78);

FakeEntity g_ent[kEnts + 1];  // the last one has no transform (an owner without one)
FakeEntity g_ownerEnt[kEnts];  // owners with their own transform copy (scale and radius varied)
CurveXform g_ownerX[kEnts];
FakeComp g_comp[kEnts];
bool g_hasComp[kEnts];
const void* g_pathCls;
std::vector<uint8_t> g_log[2];
int g_errors;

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
  return k < 0 ? nullptr : &g_ent[k];
}
MSABI void* s_findcomp(uint8_t* list, const void* cls) {
  const int k = int((reinterpret_cast<FakeEntity*>(list - 0x80)) - g_ent);
  if (k < 0 || k >= kEnts || list != g_ent[k].list80 || cls != g_pathCls) return ++g_errors, nullptr;
  return g_hasComp[k] ? &g_comp[k] : nullptr;
}
MSABI void* s_listcomp(uint8_t* list, const void* cls) {
  const int k = int((reinterpret_cast<FakeEntity*>(list - 0x58)) - g_ent);
  if (k < 0 || k >= kEnts || list != g_ent[k].list58 || cls != g_pathCls) return ++g_errors, nullptr;
  return g_hasComp[k] ? &g_comp[k] : nullptr;
}

struct World final : ledge::SegLookup {
  const ledge::CurveXform* resolve(uint64_t handle, Vec3*) override {
    val(0, handle);
    return nullptr;
  }
  bool bind(uint64_t handle, ledge::SegPath* out) override {
    const int k = ent_of(handle);
    if (k < 0) return false;
    *out = {};
    out->comp = g_hasComp[k];
    if (out->comp) {
      out->compHandle = g_comp[k].compHandle, out->flags78 = g_comp[k].flags78;
      out->owner = g_comp[k].owner->xform;
    }
    const CurveXform* x = g_ent[k].xform;
    out->x = x && x->f5c >> 24 == 4 ? x : nullptr;
    return true;
  }
};

// The original's query (0x84), as in tests/ledge/query_oracle.cpp.
struct alignas(16) OQuery {
  const ledgetest::Entry* entry;
  const uint8_t* comp;
  const CurveXform* x;
  uint8_t rest[0x84 - 0x18];
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"freerun_candidates_oracle"};
  Rng r(1);
  const auto curves = ledgetest::load_curves(argv[1], argv[2]);
  for (auto& c : curves)
    if (c.obj->x.f5c >> 24 != 4) std::abort();

  o.exe.patch_jump(0xfaa060, (const void*)&s_refresh);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findcomp);
  o.exe.patch_jump(0x29bea20, (const void*)&s_listcomp);
  g_pathCls = &o.exe.ref<uint8_t>(0xb1f8b70);
  if (o.exe.ref<float>(0x99c9a88) != kFlatBlend0 || o.exe.ref<float>(0x99c9a8c) != kFlatBlend1) std::abort();
  auto o_init = o.fn<MSABI void* (*)(void*)>(0xfa2970);
  auto o_line = o.fn<MSABI void (*)(void*, const Vec3*, const Vec3*)>(0xfa3250);
  auto o_cand = o.fn<MSABI void (*)(void*, SegCandidate*, uint32_t*, uint32_t, void*)>(0x10a00d0);

  static FreeRunTargeting oh, ph;
  static SegCandidate oc[kCandidateCap], pc[kCandidateCap];
  World world;
  int n_cand = 0, n_skipped = 0, n_full = 0;
  for (int i = 0; i < n; ++i) {
    // A neighbourhood of curves: kEnts random ones, the line near one of them.
    for (int e = 0; e < kEnts; ++e) {
      std::memset(&g_ent[e], 0, sizeof g_ent[e]);
      g_ent[e].xform = &curves[r.next() % curves.size()].obj->x;
      g_ent[e].lists = r.chance(50) ? 0 : 1;
      g_hasComp[e] = r.chance(90);
      std::memset(&g_comp[e], 0, sizeof g_comp[e]);
      g_comp[e].owner = r.chance(90) ? &g_ent[e] : r.chance(50) ? &g_ent[kEnts] : &g_ent[r.next() % kEnts];
      if (r.chance(10)) {
        g_ownerX[e] = *g_ent[e].xform;
        g_ownerX[e].scale = {r.uni(-3, 3), r.uni(-3, 3), r.uni(-3, 3)};
        g_ownerX[e].radius *= r.uni(0, 2);
        const float yaw = r.uni(-3.2f, 3.2f), cs = std::cos(yaw), sn = std::sin(yaw);
        g_ownerX[e].m.r[0] = {cs, 0.0f, -sn, 0.0f};
        g_ownerX[e].m.r[2] = {sn, 0.0f, cs, 0.0f};
        g_ownerEnt[e].xform = &g_ownerX[e];
        g_comp[e].owner = &g_ownerEnt[e];
      }
      g_comp[e].compHandle = uint32_t(r.next());
      g_comp[e].flags78 = r.chance(85) ? 0u : uint32_t(r.next());
    }
    const CurveXform& near = *g_ent[r.next() % kEnts].xform;
    const Vec3 p0 = msm2::launch::ControlPointWorld(near, int32_t(r.next() % near.curve.npts));
    const float R = near.radius + 6.0f;
    const Vec3 origin{p0.x + r.uni(-R, R), p0.y + r.uni(-4, 3), p0.z + r.uni(-R, R)};
    const float yaw = r.uni(-3.2f, 3.2f);
    const Vec3 dir{std::sin(yaw), r.chance(80) ? 0.0f : r.uni(-0.3f, 0.3f), std::cos(yaw)};

    OQuery oq;
    std::memset(&oq, 0, sizeof oq);
    o_init(&oq);
    o_line(&oq, &origin, &dir);
    ledge::SegQuery pq = ledge::InitQuery();
    ledge::SetLine(pq, origin, dir);
    const float lim[5] = {r.uni(0, 12), r.chance(80) ? -2.0f : r.uni(-5, 1), r.uni(0, 6), r.uni(-6, 0),
                          r.uni(0, 5)};
    std::memcpy(reinterpret_cast<uint8_t*>(&oq) + 0x6c, lim, sizeof lim);
    std::memcpy(&pq.alongMax, lim, sizeof lim);
    const uint8_t flat = r.chance(80) ? 1 : 0;
    reinterpret_cast<uint8_t*>(&oq)[0x80] = flat;
    pq.flat = flat;

    // The path list: mostly the fake entities' handles, some that resolve to nothing.
    oh.pathCount = r.chance(5) ? 0 : uint32_t(r.next() % (kListCap + 1));
    for (uint32_t j = 0; j < oh.pathCount; ++j) {
      Entry& e = oh.paths[j];
      for (size_t b = 0; b < sizeof e; ++b) reinterpret_cast<uint8_t*>(&e)[b] = uint8_t(r.next());
      e.handle = r.chance(90) ? kHandle0 + r.next() % kEnts : r.next();
    }
    std::memcpy(ph.paths, oh.paths, sizeof(Entry) * oh.pathCount);
    ph.pathCount = oh.pathCount;

    bool fails = false;
    for (int e = 0; e < kEnts && !fails; ++e) {
      const CurveXform& x = *g_ent[e].xform;
      for (int32_t j = 0; j < int32_t(x.curve.npts) && !fails; ++j) {
        const Vec3 a0 = msm2::launch::ControlPointWorld(x, j);
        const Vec3 a1 = msm2::launch::ControlPointWorld(x, int32_t(uint32_t(j + 1) % x.curve.npts));
        Vec3 u, v;
        float su, sv;
        fails = Len(a0 - a1) >= 0x1.0624dep-10f && !ledge::ClosestSegmentSegment(&u, &v, &su, &sv, a0, a1, pq.origin, pq.end);
      }
    }
    if (fails) {
      ++n_skipped;
      continue;
    }

    const uint32_t max = r.chance(85) ? kCandidateCap : 1 + uint32_t(r.next() % 8);
    std::memset(oc, 0, sizeof oc), std::memset(pc, 0, sizeof pc);
    g_log[0].clear(), g_log[1].clear();
    uint32_t on = 0xdeadbeef;
    o_cand(&oh, oc, &on, max, &oq);
    const uint32_t pn = Candidates(ph, pc, max, pq, world);
    n_cand += on;
    n_full += on == max;
    k.eq_u32(pn, on, "count", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(pc), sizeof(SegCandidate) * std::min(on, max)},
               {reinterpret_cast<const uint8_t*>(oc), sizeof(SegCandidate) * std::min(on, max)}, "candidates", i);
    k.eq_bytes(g_log[0], g_log[1], "refreshes", i);
    const int64_t oe = oq.entry ? oq.entry - oh.paths : -1, pe = pq.path.entry ? pq.path.entry - ph.paths : -1;
    k.eq_u32(uint32_t(pe), uint32_t(oe), "bound entry", i);
  }
  k.eq_u32(uint32_t(g_errors), 0, "stub argument errors", 0);
  std::fprintf(stderr, "%d cases: %d candidates, %d at max, %d skipped (3D test failed)\n", n, n_cand, n_full,
               n_skipped);
  return k.report();
}
