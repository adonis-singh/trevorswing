// Oracle test of the LedgePath segment query (port/ledge/query.cpp) against the original in Spider-Man2.exe:
// 0xfa2970 + 0xfa3250 (line), 0xfa33f0 (bind, with 0x34d2d20 and the component lookups stubbed), 0xfa2d70
// (segment, flat and 3D, with and without the ahead test) and 0xfa2a90 (collect, with 0xfaa060 stubbed to log
// the refreshed entry and the curve calls 0x795640 / 0x30d4880 / 0x3108c00 running for real), on the curves of
// the test set's first session (lp_curve records rebuilt with InitFromBaked) and random lines near them.
// Needs the game files. Usage: ledge_query_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#include "common.h"
#include "msm2/launch_gather.h"
#include "msm2/ledge_query.h"
#include "oracle.h"

using namespace ledgetest;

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
float pick(Rng& r, float lo, float hi) { return r.chance(1) ? ext(r) : r.uni(lo, hi); }

// The original's query (0x84).
struct alignas(16) OQuery {
  const Entry* entry;
  const uint8_t* comp;
  const CurveXform* x;
  uint8_t rest[0x84 - 0x18];
};

std::vector<uint8_t> g_log[2];
template <class T>
void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  g_log[who].insert(g_log[who].end(), b, b + sizeof v);
}

alignas(16) uint8_t g_ent[0x100], g_comp[0x100];
bool g_resolves, g_hasComp;
const void* g_pathCls;

MSABI void s_refresh(Entry* e) { val(1, e->handle); }
MSABI void* s_resolve(const uint64_t*) { return g_resolves ? g_ent : nullptr; }
MSABI void* s_findcomp(void* list, const void* cls) {
  if (list != g_ent + 0x80 || cls != g_pathCls) std::abort();
  return g_hasComp ? g_comp : nullptr;
}
MSABI void* s_listcomp(void* list, const void* cls) {
  if (list != g_ent + 0x58 || cls != g_pathCls) std::abort();
  return g_hasComp ? g_comp : nullptr;
}

struct World final : SegLookup {
  const CurveXform* resolve(uint64_t handle, Vec3*) override {
    val(0, handle);
    return nullptr;
  }
  bool bind(uint64_t, SegPath* out) override {
    if (!g_resolves) return false;
    out->comp = g_hasComp;
    if (g_hasComp) {
      std::memcpy(&out->flags1c, g_comp + 0x1c, 4);
      std::memcpy(&out->flags78, g_comp + 0x78, 4);
    }
    const CurveXform* x;
    std::memcpy(&x, g_ent, 8);
    out->x = x && x->f5c >> 24 == 4 ? x : nullptr;
    return true;
  }
};

// The port's query in the original's layout from +0x18 on.
void port_bytes(const SegQuery& q, uint8_t* b) {
  std::memcpy(b + 0x18, &q.origin, 12 * 7);
  std::memcpy(b + 0x6c, &q.alongMax, 4 * 5);
  b[0x80] = q.flat;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"ledge_query_oracle"};
  Rng r(1);

  std::vector<std::unique_ptr<CurveObject>> curves, shortSeg;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    const auto rec = ts::Recording::load(dir, {"lp_curve"});
    for (auto& c : rec.calls("lp_curve")) {
      auto src = c.pre_dump("src");
      auto Rw = c.post_dump("R");
      CurveXform want;
      std::memcpy(&want, Rw.data(), sizeof(want));
      if ((ts::at<uint32_t>(src, 0x7c) & 0x7fffffff) > src.size() || ts::at<uint16_t>(src, 0x9c) > 32 ||
          ts::at<uint16_t>(src, 0x9c) < 2 || want.curve.nsamples > 256)
        continue;
      auto obj = std::make_unique<CurveObject>();
      obj->x.f5c = want.f5c;
      InitFromBaked(*obj, src.data(), want.f6c);
      if (obj->x.curve.npts == 2 && !(obj->x.curve.flags & 1)) {
        // The same path with its one segment shorter than 1 mm.
        auto deg = std::make_unique<CurveObject>();
        deg->x.f5c = want.f5c;
        InitFromBaked(*deg, src.data(), want.f6c);
        Vec3* pts = const_cast<Vec3*>(deg->x.curve.pts);
        pts[1] = {pts[0].x + 1e-4f, pts[0].y, pts[0].z};
        shortSeg.push_back(std::move(deg));
      }
      curves.push_back(std::move(obj));
    }
    if (!curves.empty()) break;
  }
  if (curves.empty()) {
    std::fprintf(stderr, "no lp_curve records\n");
    return 2;
  }

  o.exe.patch_jump(0xfaa060, (const void*)&s_refresh);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findcomp);
  o.exe.patch_jump(0x29bea20, (const void*)&s_listcomp);
  g_pathCls = &o.exe.ref<uint8_t>(0xb1f8b70);
  float& g9a88 = o.exe.ref<float>(0x99c9a88);
  float& g9a8c = o.exe.ref<float>(0x99c9a8c);
  const float g9a880 = g9a88, g9a8c0 = g9a8c;
  auto o_init = o.fn<MSABI void* (*)(void*)>(0xfa2970);
  auto o_line = o.fn<MSABI void (*)(void*, const Vec3*, const Vec3*)>(0xfa3250);
  auto o_bind = o.fn<MSABI void (*)(void*, const Entry*)>(0xfa33f0);
  auto o_seg = o.fn<MSABI bool (*)(const void*, int32_t, Vec3*, float*, float*, uint64_t)>(0xfa2d70);
  auto o_collect = o.fn<MSABI uint32_t (*)(const void*, SegCandidate*, uint32_t)>(0xfa2a90);

  int n_edge = 0, n_cand = 0, n_flat = 0, n_ahead_false = 0, n_skipped = 0;
  World world;
  for (int i = 0; i < n; ++i) {
    const CurveXform& x = !shortSeg.empty() && r.chance(3) ? shortSeg[r.next() % shortSeg.size()]->x
                                                           : curves[r.next() % curves.size()]->x;
    const Vec3 c{float(sf(x.center.x) * x.m.r[0].x + sf(x.center.y) * x.m.r[1].x + sf(x.center.z) * x.m.r[2].x +
                       x.m.r[3].x),
                 float(sf(x.center.x) * x.m.r[0].y + sf(x.center.y) * x.m.r[1].y + sf(x.center.z) * x.m.r[2].y +
                       x.m.r[3].y),
                 float(sf(x.center.x) * x.m.r[0].z + sf(x.center.y) * x.m.r[1].z + sf(x.center.z) * x.m.r[2].z +
                       x.m.r[3].z)};
    const float R = x.radius + 4.0f;
    const Vec3 origin{c.x + pick(r, -R, R), c.y + pick(r, -4, 4), c.z + pick(r, -R, R)};
    const float yaw = r.uni(-3.2f, 3.2f);
    Vec3 dir{std::sin(yaw), r.chance(70) ? 0.0f : r.uni(-0.5f, 0.5f), std::cos(yaw)};
    if (r.chance(10)) {
      // Toward the curve, or along one of its segments.
      const Vec3 p0 = msm2::launch::ControlPointWorld(x, int32_t(r.next() % x.curve.npts));
      const Vec3 p1 = msm2::launch::ControlPointWorld(x, int32_t(r.next() % x.curve.npts));
      dir = Norm(r.chance(50) ? p0 - origin : p1 - p0);
      if (r.chance(50)) dir = Norm(Vec3{dir.x, dir.y + r.uni(-0.3f, 0.3f), dir.z});
    }
    if (r.chance(2)) dir = {ext(r), ext(r), ext(r)};
    const bool axis = r.chance(5);
    if (axis) dir = r.chance(20) ? Vec3{0.0f, r.chance(50) ? 1.0f : -1.0f, 0.0f}
                                 : r.chance(50) ? Vec3{r.chance(50) ? 1.0f : -1.0f, 0.0f, 0.0f}
                                                : Vec3{0.0f, 0.0f, r.chance(50) ? 1.0f : -1.0f};
    g9a88 = r.chance(90) ? g9a880 : pick(r, 0, 1);
    g9a8c = r.chance(90) ? g9a8c0 : (r.chance(30) ? g9a88 : pick(r, 0, 1));

    OQuery oq;
    std::memset(&oq, 0xcd, sizeof oq);
    o_init(&oq);
    o_line(&oq, &origin, &dir);
    SegQuery pq = InitQuery();
    SetLine(pq, origin, dir);
    uint8_t pb[0x84];
    std::memcpy(pb, &oq, sizeof pb);
    port_bytes(pq, pb);
    k.eq_bytes({pb + 0x18, 0x7c - 0x18}, {reinterpret_cast<const uint8_t*>(&oq) + 0x18, 0x7c - 0x18}, "line", i);

    // Limits as the free-run search sets them, sometimes random.
    const float lim[5] = {pick(r, 0, 12), r.chance(70) ? -2.0f : pick(r, -5, 1), pick(r, 0, 6), pick(r, -6, 0),
                          pick(r, 0, 4)};
    std::memcpy(reinterpret_cast<uint8_t*>(&oq) + 0x6c, lim, sizeof lim);
    std::memcpy(&pq.alongMax, lim, sizeof lim);
    const uint8_t flat = r.chance(60) ? 1 : uint8_t(r.next() & 0xfe);
    reinterpret_cast<uint8_t*>(&oq)[0x80] = flat;
    pq.flat = flat;
    n_flat += flat & 1;

    // Bind.
    Entry e{};
    e.handle = r.next(), e.t = r.uni(0, 1), e.flag = r.chance(50);
    e.point = origin;
    g_resolves = r.chance(90), g_hasComp = r.chance(90);
    std::memset(g_comp, 0, sizeof g_comp);
    const uint32_t f1c = uint32_t(r.next()), f78 = r.chance(80) ? 0u : uint32_t(r.next());
    std::memcpy(g_comp + 0x1c, &f1c, 4), std::memcpy(g_comp + 0x78, &f78, 4);
    const CurveXform* xp = &x;
    std::memcpy(g_ent, &xp, 8);
    const uint16_t lists = r.chance(50) ? 0 : 1;
    std::memcpy(g_ent + 0x88, &lists, 2);
    oq.entry = nullptr, oq.comp = nullptr, oq.x = nullptr;
    o_bind(&oq, &e);
    Bind(pq, e, world);
    const uint8_t ob[3] = {oq.entry == &e, oq.comp != nullptr, oq.x == &x};
    const uint8_t pbd[3] = {pq.path.entry == &e, pq.path.comp, pq.path.x == &x};
    k.eq_bytes({pbd, 3}, {ob, 3}, "bind", i);
    if (!g_resolves || !g_hasComp) continue;
    const int32_t seg = int32_t(r.next() % x.curve.npts);

    // Axis lines through the segment point's coordinate: the ahead test's dot product is exactly zero.
    if (axis && r.chance(50)) {
      Vec3 p;
      float s, len;
      Segment(pq, seg, &p, &s, &len, false, g9a88, g9a8c);
      Vec3 o2 = origin;
      if (dir.x != 0.0f) o2.x = p.x;
      if (dir.y != 0.0f) o2.y = p.y;
      if (dir.z != 0.0f) o2.z = p.z;
      o_line(&oq, &o2, &dir);
      SetLine(pq, o2, dir);
    }

    // One segment with the ahead test, then the whole path. Lines whose 3D segment test 0x30d4880 fails are
    // skipped: the original then returns a point from uninitialised stack and a parameter from the bits of
    // its own pointer argument (docs/re/abilities/free-run.md).
    auto fails3d = [&](int32_t j) {
      const Vec3 a0 = msm2::launch::ControlPointWorld(x, j);
      const Vec3 a1 = msm2::launch::ControlPointWorld(x, int32_t(uint32_t(j + 1) % x.curve.npts));
      Vec3 u, v;
      float su, sv;
      return Len(a0 - a1) >= 0x1.0624dep-10f && !ClosestSegmentSegment(&u, &v, &su, &sv, a0, a1, pq.origin, pq.end);
    };
    bool anyFail = false;
    for (int32_t j = 0; j < int32_t(x.curve.npts); ++j) anyFail |= fails3d(j);
    if (anyFail) {
      ++n_skipped;
      continue;
    }
    // A limit exactly at a candidate's value.
    if (r.chance(15)) {
      SegQuery wide = pq;
      wide.alongMax = wide.dyMax = wide.lateral = INFINITY;
      wide.alongMin = wide.dyMin = -INFINITY;
      SegCandidate wc[40];
      const uint32_t wn = Collect(wide, wc, 40, g9a88, g9a8c, world);
      if (wn) {
        const SegCandidate& c = wc[r.next() % wn];
        float* lims = reinterpret_cast<float*>(reinterpret_cast<uint8_t*>(&oq) + 0x6c);
        switch (r.next() % 5) {
          case 0: lims[0] = pq.alongMax = c.along; break;
          case 1: lims[1] = pq.alongMin = c.along; break;
          case 2: lims[2] = pq.dyMax = c.dy; break;
          case 3: lims[3] = pq.dyMin = c.dy; break;
          case 4: lims[4] = pq.lateral = std::fabs(c.lateral); break;
        }
        ++n_edge;
      }
    }
    Vec3 op{}, pp{};
    float os = 0, ps = 0, ol = 0, pl = 0;
    const bool ahead = r.chance(70);
    const bool ore = o_seg(&oq, seg, &op, &os, &ol, ahead);
    const bool pre = Segment(pq, seg, &pp, &ps, &pl, ahead, g9a88, g9a8c);
    n_ahead_false += !ore;
    struct S {
      uint32_t ok;
      Vec3 p;
      float s, len;
    } so{ore, op, os, ol}, sp{pre, pp, ps, pl};
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&sp), sizeof sp}, {reinterpret_cast<const uint8_t*>(&so), sizeof so},
               "segment", i);

    SegCandidate oc[40], pc[40];
    std::memset(oc, 0, sizeof oc), std::memset(pc, 0, sizeof pc);
    const uint32_t max = r.chance(80) ? 40 : uint32_t(r.next() % 4);
    g_log[0].clear(), g_log[1].clear();
    const uint32_t on = o_collect(&oq, oc, max);
    const uint32_t pn = Collect(pq, pc, max, g9a88, g9a8c, world);
    n_cand += on;
    k.eq_u32(pn, on, "count", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(pc), sizeof(SegCandidate) * on},
               {reinterpret_cast<const uint8_t*>(oc), sizeof(SegCandidate) * on}, "candidates", i);
    k.eq_bytes(g_log[0], g_log[1], "refreshes", i);
  }
  std::fprintf(stderr,
               "%d cases over %zu curves (%zu short): %d flat, %d candidates, %d segment tests false, %d skipped (3D test "
               "failed), %d with a limit at a candidate\n",
               n, curves.size(), shortSeg.size(), n_flat, n_cand, n_ahead_false, n_skipped, n_edge);
  return k.report();
}
