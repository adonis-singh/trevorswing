// Random curve transforms and inputs for the perch oracles (tests/zip/zip_perch_oracle.cpp,
// tests/zip/zip_perch_issue_oracle.cpp).
#pragma once
#include <cstdint>
#include <random>

#include "msm2/ledge.h"
#include "msm2/math.h"

namespace perchtest {
using namespace msm2;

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
  void make(Rng& g, const Vec3& at = {0.0f, 0.0f, 0.0f}) {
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
    const Vec3 t = at + g.v(30.0f);
    m.r[3] = {t.x, t.y, t.z, 1.0f};
  }
  // One linear segment from a to b in world space (identity rotation).
  void line(const Vec3& a, const Vec3& b) {
    o.pts = {{0.0f, 0.0f, 0.0f}, b - a};
    o.up.assign(2, {0.0f, 1.0f, 0.0f});
    o.coef = {{0.0f, 0.0f, 0.0f}, b - a, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {}, {}, {}, {}, {}, {}, {}, {}};
    o.splineUp.assign(3, {0.0f, 1.0f, 0.0f});
    o.seg = {Len(b - a), Len(b - a), 0.0f, Len(b - a), 0.0f, Len(b - a)};
    o.samples = {0.0f, Len(b - a)};
    o.spline = {o.coef.data(), o.splineUp.data(), o.seg.data(), 0, 2, 0, 0, 0, {}};
    ledge::Curve& c = o.x.curve;
    c = {};
    c.pts = o.pts.data();
    c.up = o.up.data();
    c.spline = &o.spline;
    c.samples = o.samples.data();
    c.nsamples = 2;
    c.npts = 2;
    c.ctype = 2;
    o.x.m = {};
    o.x.m.r[0].x = o.x.m.r[1].y = o.x.m.r[2].z = 1.0f;
    o.x.m.r[3] = {a.x, a.y, a.z, 1.0f};
  }
};

}  // namespace perchtest
