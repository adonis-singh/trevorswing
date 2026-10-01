// Oracle test: the curve arc-length functions and the ledge point pick 0xfa0670 of the traversal perch gather,
// run as original machine code (Spider-Man2.exe mapped by tests/math/pe.h) against the port on generated
// curves, bit for bit. Needs the game files.
#include <immintrin.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/launch_gather.h"
#include "msm2/zip_perch.h"

using namespace msm2;

#define MSABI __attribute__((ms_abi))

namespace {

uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }

struct Rng {
  std::mt19937_64 r{0x9e3c};
  float u(float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); }
  uint32_t n(uint32_t k) { return uint32_t(r() % k); }
  Vec3 v(float s) { return {u(-s, s), u(-s, s), u(-s, s)}; }
};

// A curve transform with its storage, filled the way the loader lays it out (ledge.h): linear, cubic or
// straight, open or looping, several arc-length samples per segment.
struct TestCurve {
  ledge::CurveObject o;
  void make(Rng& g) {
    const bool loop = g.n(4) == 0;
    const int32_t segs = g.n(5) == 0 ? 9 + int32_t(g.n(8)) : 1 + int32_t(g.n(5));
    const int32_t npts = loop ? (segs < 2 ? 2 : segs) : segs + 1;
    const int32_t nseg = loop ? npts : npts - 1;
    const bool straight = !loop && npts == 2 && g.n(3) == 0;
    const int8_t ctype = g.n(3) == 0 ? int8_t(g.n(2)) : int8_t(2);
    const float s = g.n(4) == 0 ? 40.0f : 8.0f;
    o.pts.resize(npts);
    o.up.assign(npts, {0.0f, 1.0f, 0.0f});
    for (auto& p : o.pts) p = g.v(s);
    o.coef.resize(4 * (npts + 1));
    o.splineUp.assign(npts + 1, {0.0f, 1.0f, 0.0f});
    for (int32_t i = 0; i < npts; ++i) {
      const Vec3 a = o.pts[i], b = o.pts[(i + 1) % npts];
      o.coef[4 * i] = a;
      if (ctype == 2) {
        o.coef[4 * i + 1] = b - a;
        o.coef[4 * i + 2] = o.coef[4 * i + 3] = {0.0f, 0.0f, 0.0f};
      } else {
        o.coef[4 * i + 1] = g.v(s);
        o.coef[4 * i + 2] = g.v(s);
        o.coef[4 * i + 3] = g.v(s);
      }
    }
    o.seg.resize(2 * (npts + 1));
    float cum = 0.0f;
    for (int32_t i = 0; i <= npts; ++i) {
      o.seg[2 * i] = g.n(8) == 0 ? 0.0f : g.u(0.0f, 2.0f * s);
      cum += o.seg[2 * i];
      o.seg[2 * i + 1] = cum;
    }
    const int32_t per = 1 + int32_t(g.n(6));
    const int32_t ns = nseg * per + 1;
    o.samples.resize(ns);
    cum = 0.0f;
    for (int32_t i = 0; i < ns; ++i) {
      o.samples[i] = cum;
      cum += g.n(10) == 0 ? 0.0f : g.u(0.0f, s);
    }
    const uint16_t k0 = loop && g.n(3) == 0 ? uint16_t(g.n(npts)) : uint16_t(0);
    o.spline = {o.coef.data(), o.splineUp.data(), o.seg.data(), 0, uint16_t(npts), 0, uint16_t(loop ? 1 : 0), k0,
                {}};
    ledge::Curve& c = o.x.curve;
    c = {};
    c.pts = o.pts.data();
    c.up = o.up.data();
    c.spline = &o.spline;
    c.samples = o.samples.data();
    c.nsamples = uint16_t(ns);
    c.npts = uint16_t(npts);
    c.flags = uint8_t((loop ? 1 : 0) | (straight ? 0x80 : 0));
    c.ctype = ctype;
    c.k0 = k0;
    Mat4& m = o.x.m;
    const Vec3 ax = g.v(1.0f);
    const Mat3 r = AxisAngleToMat(ax, g.u(-3.14f, 3.14f));
    for (int k = 0; k < 3; ++k) m.r[k] = {r.r[k].x, r.r[k].y, r.r[k].z, 0.0f};
    const Vec3 t = g.v(30.0f);
    m.r[3] = {t.x, t.y, t.z, 1.0f};
  }
};

int report(const char* name, uint64_t n, uint64_t bad) {
  std::printf("%s: %llu checks, %llu mismatches -> %s\n", name, (unsigned long long)n, (unsigned long long)bad,
              bad ? "FAIL" : "PASS");
  return bad ? 1 : 0;
}

}  // namespace

int main() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  pe::Image exe = pe::map(std::string(getenv("HOME")) + "/Games/MSM2/Spider-Man2.exe");
  pe::bind_imports(exe, [](const std::string&, const std::string&) -> uint64_t { return 0; });
  using ArcAt = MSABI float (*)(const ledge::Curve*, float, char, int32_t);
  using ParamAt = MSABI float (*)(const ledge::Curve*, float, char);
  using Arc = MSABI float (*)(const ledge::Curve*, float, float, int32_t);
  using Advance = MSABI float (*)(const ledge::Curve*, float, float, char, float*);
  using Pick = MSABI bool (*)(float*, uint8_t*, const ledge::CurveXform*, const Vec3*, const Vec3*, uint32_t,
                              const float*);
  const ArcAt arcAt = (ArcAt)exe.va(0x310eab0);
  const ParamAt paramAt = (ParamAt)exe.va(0x310edf0);
  const Arc arc = (Arc)exe.va(0x3109890);
  const Advance advance = (Advance)exe.va(0x3108c00);
  const Pick pick = (Pick)exe.va(0xfa0670);
  Rng g;
  int fails = 0;
  const uint64_t N = 200000;
  uint64_t n = 0, bad = 0, nCubic = 0;
  for (uint64_t i = 0; i < N; ++i) {
    TestCurve tc;
    tc.make(g);
    const ledge::Curve& c = tc.o.x.curve;
    const int32_t segs = (c.flags & 1) ? c.npts : c.npts - 1;
    nCubic += c.ctype != 2;
    for (int k = 0; k < 4; ++k) {
      const float t = g.n(8) == 0 ? (g.n(2) ? 0.0f : 1.0f) : g.u(-0.2f, 1.2f);
      const bool exact = g.n(4) == 0;
      const int32_t steps = g.n(2) ? 0x40 : 0x20;
      float w = arcAt(&c, t, exact, steps), p = zip::CurveArcAt(c, t, exact, steps);
      ++n;
      if (bits(w) != bits(p) && bad++ < 10)
        std::printf("CurveArcAt %llu t %08x exact %d ctype %d: got %08x want %08x\n", (unsigned long long)i,
                    bits(t), exact, c.ctype, bits(p), bits(w));
      const float x0 = g.u(-0.5f, float(segs) + 0.5f), x1 = g.n(6) == 0 ? x0 : g.u(-0.5f, float(segs) + 0.5f);
      w = arc(&c, x0, x1, steps), p = zip::CurveArc(c, x0, x1, steps);
      ++n;
      if (bits(w) != bits(p) && bad++ < 10)
        std::printf("CurveArc %llu x %08x %08x ctype %d: got %08x want %08x\n", (unsigned long long)i, bits(x0),
                    bits(x1), c.ctype, bits(p), bits(w));
      const float s = g.u(-2.0f, c.samples[c.nsamples - 1] + 2.0f);
      w = paramAt(&c, s, exact), p = zip::CurveParamAtArc(c, s, exact);
      ++n;
      if (bits(w) != bits(p) && bad++ < 10)
        std::printf("CurveParamAtArc %llu s %08x exact %d ctype %d: got %08x want %08x\n", (unsigned long long)i,
                    bits(s), exact, c.ctype, bits(p), bits(w));
      const float d = g.u(-30.0f, 30.0f);
      float wm = -7.0f, pm = -7.0f;
      w = advance(&c, t, d, exact, &wm), p = zip::CurveAdvance(c, t, d, exact, &pm);
      ++n;
      if ((bits(w) != bits(p) || bits(wm) != bits(pm)) && bad++ < 10)
        std::printf("CurveAdvance %llu t %08x d %08x ctype %d loop %d: got %08x %08x want %08x %08x\n",
                    (unsigned long long)i, bits(t), bits(d), c.ctype, c.flags & 1, bits(p), bits(pm), bits(w),
                    bits(wm));
    }
  }
  std::printf("(%llu of %llu curves cubic)\n", (unsigned long long)nCubic, (unsigned long long)N);
  fails += report("zip_perch_oracle_curve", n, bad);

  n = bad = 0;
  uint64_t found = 0, flipped = 0;
  for (uint64_t i = 0; i < N; ++i) {
    TestCurve tc;
    tc.make(g);
    const ledge::CurveXform& x = tc.o.x;
    const Vec3 c0 = launch::ControlPointWorld(x, 0);
    const Vec3 P = c0 + g.v(15.0f);
    Vec3 d = g.v(1.0f);
    if (g.n(2)) d = Norm(d);
    const uint32_t mode = g.n(2) ? 1u : 9u;
    float wt = -3.0f, pt = -3.0f;
    uint8_t wf = 0x55, pf = 0x55;
    const bool wr = pick(&wt, &wf, &x, &P, &d, mode, nullptr);
    const bool pr = zip::PickLedgePoint(&pt, &pf, x, P, d, mode);
    ++n;
    found += wr;
    flipped += wr && wf;
    if ((wr != pr || bits(wt) != bits(pt) || wf != pf) && bad++ < 10)
      std::printf("PickLedgePoint %llu mode %u ctype %d npts %d: got %d %08x %d want %d %08x %d\n",
                  (unsigned long long)i, mode, x.curve.ctype, x.curve.npts, pr, bits(pt), pf, wr, bits(wt), wf);
  }
  std::printf("(%llu found, %llu with the side flipped)\n", (unsigned long long)found, (unsigned long long)flipped);
  fails += report("zip_perch_oracle_pick", n, bad);

  // 0x39c130 on random transforms (1 in 8 null).
  using BoundsFn = MSABI float* (*)(const zip::PerchEntity*, float*);
  const BoundsFn bounds = (BoundsFn)exe.va(0x39c130);
  n = bad = 0;
  for (uint64_t i = 0; i < N; ++i) {
    TestCurve tc;
    tc.make(g);
    ledge::CurveXform& x = tc.o.x;
    x.center = g.v(5.0f);
    x.radius = g.u(0.0f, 20.0f);
    x.scale = g.v(3.0f);
    zip::PerchEntity ent{};
    ent.xform = g.n(8) == 0 ? nullptr : &x;
    float w[4] = {-1.0f, -1.0f, -1.0f, -1.0f};
    bounds(&ent, w);
    const Vec4 p = zip::Bounds(ent.xform);
    const float pv[4] = {p.x, p.y, p.z, p.w};
    ++n;
    if (std::memcmp(w, pv, sizeof w) && bad++ < 10)
      std::printf("Bounds %llu: got %08x %08x %08x %08x want %08x %08x %08x %08x\n", (unsigned long long)i,
                  bits(pv[0]), bits(pv[1]), bits(pv[2]), bits(pv[3]), bits(w[0]), bits(w[1]), bits(w[2]), bits(w[3]));
  }
  fails += report("zip_perch_oracle_bounds", n, bad);

  // 0x1141450 on random lists (scores with ties and NaNs).
  using InsertFn = MSABI bool (*)(void*, launch::PerchRecord*, launch::PerchRecord**, uint32_t*, uint32_t);
  const InsertFn insert = (InsertFn)exe.va(0x1141450);
  n = bad = 0;
  {
    std::vector<launch::PerchRecord> recs(8);
    auto score = [&] {
      const uint32_t k = g.n(16);
      return k == 0 ? __builtin_nanf("") : k < 4 ? float(k) : g.u(-2.0f, 2.0f);
    };
    for (uint64_t i = 0; i < N; ++i) {
      for (auto& r : recs) r.Score = score();
      const uint32_t max = 1 + g.n(4);
      const uint32_t cnt = g.n(max + 1);
      launch::PerchRecord* wl[4] = {};
      for (uint32_t k = 0; k < cnt; ++k) wl[k] = &recs[k];
      launch::PerchRecord* pl[4];
      std::memcpy(pl, wl, sizeof wl);
      uint32_t wn = cnt, pn = cnt;
      launch::PerchRecord* r = &recs[4 + g.n(4)];
      const bool wr = insert(nullptr, r, wl, &wn, max);
      const bool pr = zip::InsertRecord(pl, pn, max, r);
      ++n;
      if ((wr != pr || wn != pn || std::memcmp(wl, pl, sizeof wl)) && bad++ < 10)
        std::printf("InsertRecord %llu max %u count %u: got %d %u want %d %u\n", (unsigned long long)i, max, cnt, pr,
                    pn, wr, wn);
    }
  }
  fails += report("zip_perch_oracle_insert", n, bad);

  // 0x1152e20 on random hero / swing / candidate geometry (targeting object with the context at +0x40).
  using ReachFn = MSABI bool (*)(const uint8_t*, const Vec3*);
  const ReachFn reach = (ReachFn)exe.va(0x1152e20);
  n = bad = 0;
  uint64_t reached = 0;
  {
    std::vector<uint8_t> t(0x300);
    for (uint64_t i = 0; i < N; ++i) {
      zip::PerchCtx c{};
      const Vec3 H = g.v(50.0f);
      c.hero.r[3] = {H.x, H.y, H.z, 1.0f};
      const Vec3 p = H + Vec3{g.u(-15.0f, 15.0f), g.u(-2.0f, 14.0f), g.u(-15.0f, 15.0f)};
      c.vel = g.n(10) == 0 ? Vec3{0.0f, g.u(-10.0f, 10.0f), 0.0f} : g.v(30.0f);
      if (g.n(50) == 0) c.vel.x = __builtin_nanf("");
      const uint32_t sk = g.n(10);
      c.speedXZ = sk == 0 ? 0.005f : sk == 1 ? g.u(0.009f, 0.03f) : g.u(0.0f, 30.0f);
      c.attach = p + Vec3{g.u(-30.0f, 30.0f), g.u(-15.0f, 40.0f), g.u(-30.0f, 30.0f)};
      c.swingY = p.y + g.u(-3.0f, 3.0f);
      std::memcpy(t.data() + 0x40, &c, sizeof c);
      const bool wr = reach(t.data(), &p);
      const bool pr = zip::SwingReach(c, p);
      ++n;
      reached += wr;
      if (wr != pr && bad++ < 10)
        std::printf("SwingReach %llu: got %d want %d\n", (unsigned long long)i, pr, wr);
    }
  }
  std::printf("(%llu of %llu reachable)\n", (unsigned long long)reached, (unsigned long long)N);
  fails += report("zip_perch_oracle_reach", n, bad);
  return fails;
}
