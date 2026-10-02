// HeroTransitionManager TransitionWallRun 0x1127070.
#include "msm2/wallrun_entry.h"

namespace msm2::wallrun {

namespace {

constexpr sf F(uint32_t bits) { return FloatFromBits(bits); }
constexpr sf kDeg = F(0x42652ee0);  // 57.2958
constexpr sf k0 = 0.0f, k1 = 1.0f;

// vucomiss against 0 then jne: NaN counts as zero.
bool ZeroOrNaN(sf v) { return !(v < k0 || v > k0); }

// Sat((v - lo)/(hi - lo)); with |hi - lo| <= 1e-4 a step: 0 below lo, 0.5 at lo, 1 above.
sf Ramp(sf v, float lo_, float hi_) {
  const sf lo = lo_, g = sf(hi_) - lo;
  if (fabs_bits(g) > F(0x38d1b717)) return Sat((v - lo) / g);
  if (!(v >= lo)) return k0;
  return lo < v ? k1 : sf(0.5f);
}

sf Mix(sf lo, sf hi, sf t) { return (hi - lo) * t + lo; }

// (x, 0, z) normalized with the scale m = max(max(|z|, 0), |x|); unchanged unless m > 0.
void NormXZ(sf* x, sf* z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(*z), k0), fabs_bits(*x));
  if (!(m > k0)) return;
  const sf s = k1 / m;
  const sf zs = s * *z, xs = s * *x;
  const sf r = k1 / sqrt_ss(zs * zs + xs * xs);
  *x = r * xs, *z = r * zs;
}

Vec3 V(sf x, sf y, sf z) { return {float(x), float(y), float(z)}; }

}  // namespace

bool TransitionWallRun(const WallRunEntryInput& in, uint32_t flags, const Vec3* ovr, uint32_t anim, float min_speed,
                       WallRunEntryCalls& c) {
  if (in.f7c0 >> 22 & 1) return false;
  const sf minw = fmax_sse(sf(in.min_speed), sf(min_speed));
  const bool fixed_anim = flags >> 12 & 1, crawl = flags >> 9 & 1, swing = flags >> 8 & 1, skip = flags >> 18 & 1;
  const bool no_reject = flags >> 10 & 1, wingsuit = flags >> 15 & 1;
  if (crawl && sf(in.g1820) > sf(in.f7d4) && !skip) return false;
  const WallRunEngageConfig& cfg = c.Config(swing ? 1 : wingsuit ? 2 : 0);
  if ((flags >> 7 & 1) || c.ActorF31010()) flags |= 8;

  Vec3 P = {}, N = {};
  uint32_t handle = 0;
  if (!c.AttachTest(ovr ? *ovr : in.dir, ovr ? *ovr : in.vel, flags >> 17 & 1, &P, &N, &handle)) return false;
  Vec3 v = c.MoverVelocity();
  c.HunterDir2(&v);
  const sf vx = v.x, vy = v.y, vz = v.z;

  Vec3 hdir;
  {
    const sf m = fmax_sse(fmax_sse(k0, fabs_bits(vz)), fabs_bits(vx));
    sf hx = vx, hy = k0, hz = vz;
    if (m > k0) {
      const sf s = k1 / m;
      const sf a = s * vx, cz = s * vz, b = s * k0;
      const sf r = k1 / sqrt_ss((b * b + a * a) + cz * cz);
      hx = r * a, hy = r * b, hz = r * cz;
    }
    hdir = ZeroOrNaN(hx) && ZeroOrNaN(hy) && ZeroOrNaN(hz) ? in.dir : V(hx, hy, hz);
  }
  sf hspeed;
  {
    const sf m = fmax_sse(fabs_bits(vz), fabs_bits(vx));
    const sf s = k1 / m;
    const sf zs = vz * s, xs = vx * s;
    const sf l = sqrt_ss(zs * zs + xs * xs) * m;
    hspeed = k0 < m ? l : k0;
  }

  Vec3 dir = ovr ? *ovr : sf(F(0x3d4ccccd)) > sf(in.f7d4) && !(flags & 1) ? hdir : in.dir;
  c.HunterDir(&dir);
  if (wingsuit) {
    const Vec4& f = c.ActorTransform().r[2];
    const sf d = (sf(dir.y) * f.y + sf(dir.x) * f.x) + sf(dir.z) * f.z;
    if (!(d >= sf(-0.0f))) {
      const Vec4& g = c.ActorTransform().r[2];
      const sf y3 = sf(dir.y) * g.y, x2 = sf(g.x) * dir.x, z1 = sf(g.z) * dir.z;
      const sf t = ((y3 + x2) + y3) + ((z1 + z1) + x2);
      const sf k = t / sf(Len({g.x, g.y, g.z}));
      const sf x = sf(dir.x) - k * g.x, z = sf(dir.z) - k * g.z;
      const sf r = k1 / sqrt_ss(z * z + x * x);
      dir = V(r * x, k0, r * z);
    }
    if (F(0x3eb33333) > sf(c.MoverF6e0())) return false;
  }

  // The way to the wall point, and the angles against the wall.
  const sf dx = sf(P.x) - in.pos.x, dy = sf(P.y) - in.pos.y, dz = sf(P.z) - in.pos.z;
  Vec3 tw;
  {
    sf hx = dx, hz = dz;
    NormXZ(&hx, &hz);
    const sf m = fmax_sse(fmax_sse(fabs_bits(hz), k0), fabs_bits(hx));
    const sf s = k1 / m;
    const sf zs = hz * s, xs = hx * s;
    const sf l = k0 < m ? sqrt_ss(zs * zs + xs * xs) * m : k0;
    tw = !(l >= F(0x3a83126f)) ? in.wall_dir : V(hx, k0, hz);
  }
  const sf nx = -sf(N.x), ny = -sf(N.y), nz = -sf(N.z);
  const Vec3 nN = V(nx, ny, nz);
  const sf dn = (sf(dir.y) * ny + sf(dir.x) * nx) + sf(dir.z) * nz;
  const sf th = (sf(tw.y) * hdir.y + sf(tw.x) * hdir.x) + sf(tw.z) * hdir.z;
  const sf nh = fmin_sse(fmax_sse((ny * hdir.y + nx * hdir.x) + sf(hdir.z) * nz, sf(-1.0f)), k1);
  const sf a1 = sf(AngleBetween(dir, nN)) * kDeg;
  const sf a2 = sf(AngleBetween(dir, tw)) * kDeg;
  const sf ahn = sf(crt_acosf(float(fabs_bits(nh)))) * kDeg;
  const sf dpl = fabs_bits((sf(N.y) * dy + sf(N.x) * dx) + sf(N.z) * dz);
  const sf vin = -((sf(N.x) * vx + sf(N.y) * vy) + sf(N.z) * vz);
  const bool headon = vin > sf(cfg.headon_speed) &&
                      th > sf(crt_cosf(float(sf(cfg.headon_angle) * F(0x3c8efa35)))) &&
                      !(dpl >= sf(cfg.headon_dist));
  const bool reject = (a1 > sf(cfg.max_dir_angle) || a2 > sf(cfg.max_wall_angle)) && !(headon && swing) &&
                      !(flags & 1) && !skip;
  if (!crawl) {
    if (!no_reject && reject) return false;
  } else {
    for (int i = 0; i < 8; ++i) {
      Vec3 rp;
      if (!c.Record(i, &rp)) continue;
      const sf ddx = sf(rp.x) - in.pos.x, ddz = sf(rp.z) - in.pos.z;
      const sf m = fmax_sse(fabs_bits(ddz), fabs_bits(ddx));
      const sf s = k1 / m;
      const sf zs = ddz * s, xs = ddx * s;
      const sf hd = k0 < m ? sqrt_ss(zs * zs + xs * xs) * m : k0;
      if (!(hd >= sf(0.5f)) && sf(rp.y) > sf(in.pos.y) && !(sf(rp.y) >= sf(in.pos.y) + sf(2.0f))) return false;
    }
  }

  const sf r1 = Ramp(ahn, cfg.angle_lo, cfg.angle_hi);
  const sf pw =
      crt_powf(float((k1 - Sat((hspeed - k1) * sf(0.5f))) * r1 + (k1 - r1)), cfg.ramp_exp);
  const sf r2 = Ramp(hspeed, cfg.speed_lo, cfg.speed_hi);
  sf cx = in.cam_x, cz = in.cam_z;
  NormXZ(&cx, &cz);
  const sf cn = cz * nz + cx * nx;
  const sf acam = sf(AngleBetween(V(cx, k0, cz), nN)) * kDeg;
  if (!skip) {
    const float* q = cfg.dist;
    const sf A = Mix(q[4], q[5], r2), B = Mix(q[0], q[1], r2), C = Mix(q[2], q[3], r2);
    const sf E = Mix(B, C, pw);
    const sf D = Mix(q[6], q[7], r2);
    const sf G = Mix(A, D, pw);
    if (dpl > Mix(E, G, cn)) return false;
  }

  // Entry up direction: blends of the velocity along the wall plane with up and the horizontal velocity.
  const sf vn = (vx * sf(N.x) + vy * sf(N.y)) + vz * sf(N.z);
  const sf px = vx - vn * N.x, pz = vz - vn * N.z, py = vy - vn * N.y;
  const sf m3 = fmax_sse(fabs_bits(px), fmax_sse(fabs_bits(py), fabs_bits(pz)));
  const sf qx = px / m3, qy = py / m3, qz = pz / m3;
  const sf s3 = sqrt_ss((qx * qx + qy * qy) + qz * qz);
  const sf plen = k0 < m3 ? m3 * s3 : k0;
  const sf mh = fmax_sse(fmax_sse(fabs_bits(pz), k0), fabs_bits(px));
  const sf hx2 = px / mh, hz2 = pz / mh;
  const sf s2 = sqrt_ss(hx2 * hx2 + hz2 * hz2);
  const sf hlen = k0 < mh ? mh * s2 : k0;
  const Vec3 up = {0.0f, 1.0f, 0.0f};
  auto along = [&] {
    if (!(m3 > k0)) return V(px, k0, pz);
    const sf k = k1 / s3;
    return V(qx * k, k0, qz * k);
  };
  auto horiz = [&] {
    if (!(mh > k0)) return V(px, k0, pz);
    const sf k = k1 / s2;
    return V(hx2 * k, k0, hz2 * k);
  };
  auto signed_a1 = [&](const Vec3& hd) { return (k0 <= sf(hd.x) * dir.x + sf(hd.z) * dir.z ? k1 : sf(-1.0f)) * a1; };
  const sf k033 = F(0x3ea8f5c3);
  Vec3 pdir = along();
  if (plen > k1) {
    const Vec3 hd = horiz();
    const sf sa = signed_a1(hd);
    pdir = SlerpDir(pdir, hd, float(Sat((sa - sf(45.0f)) * F(0x3d088889)) * k033));
    pdir = SlerpDir(pdir, up, float((k1 - Sat((sa - sf(20.0f)) * F(0x3d23d70a))) * k033));
    const sf m5 = fmax_sse(fabs_bits(px), fabs_bits(pz));
    const sf s = k1 / m5;
    const sf zs = s * pz, xs = s * px;
    const sf hl = k0 < m5 ? sqrt_ss(zs * zs + xs * xs) * m5 : k0;
    pdir = SlerpDir(hd, pdir, float(Sat(sf(Atan2(float(py), float(hl))) * F(0x40b758b3) - sf(1.5f))));
  }
  Vec3 e = along();
  if (plen > k1) {
    const Vec3 hd = horiz();
    const sf sa = signed_a1(hd);
    e = SlerpDir(e, hd, float(Sat((sa - sf(45.0f)) * F(0x3cea0ea1)) * k033));
    e = SlerpDir(e, up, float((k1 - Sat((sa - sf(30.0f)) * F(0x3d888889))) * F(0x3f28f5c3)));
  }
  Vec3 G = SlerpDir(e, pdir, float(Sat((acam - sf(35.0f)) * F(0x3d088889))));
  const sf ra = Sat((nh - sf(0.75f)) * F(0x40a00001));
  const sf rb = Sat((hlen - sf(4.0f)) * F(0x3e2aaaab));
  const sf w = (k1 - rb) * (k1 - ra) + ra;
  const sf rc = Sat(((px * dir.x + pz * dir.z < k0 ? k1 : dn) - sf(0.75f)) * F(0x40a00001));
  G = SlerpDir(G, up, float(w * rc));

  // Side-on entries lean the up direction toward the wall's side axis Q.
  Vec3 H = up;
  if (a1 > sf(45.0f)) {
    const sf Qx = -sf(N.z), Qy = k0, Qz = N.x;
    const bool qd = (Qx * dir.x + Qy * dir.y) + Qz * dir.z > k0;
    const bool qh = (Qy * hdir.y + Qx * hdir.x) + Qz * hdir.z > k0;
    const bool qc = (Qy * k0 + Qx * cx) + Qz * cz > k0;
    sf lim = (k1 - Sat((acam - sf(30.0f)) * F(0x3d888889))) * F(0x3e0f5c28) + F(0x3f6147ae);
    if (qd == qc) lim = fmin_sse(lim, F(0x3f70a3d7));
    const bool slow = !(hspeed >= sf(6.0f)) || nh > lim;
    if (qd != qc && acam > sf(20.0f) && !(ahn >= sf(20.0f))) {
    } else if (qd) {
      if (qh || slow) H = SlerpDir(up, V(Qx, Qy, Qz), 1.0f);
    } else if (!qh || slow) {
      H = SlerpDir(up, V(-Qx, -Qy, -Qz), 1.0f);
    }
  }
  const sf tu = Sat((ahn - sf(25.0f)) * F(0x3dcccccd));
  Vec3 U = SlerpDir(H, G, float((k1 - tu) * rb + tu));
  if (!(sf(in.g181c) >= sf(in.f7d4)) && (crawl || c.LaneMarkup())) U = c.Lane(N, in.lane_angle, in.f7ff >> 2 & 1);
  if (flags & 2) U = up;
  if (!(k0 >= sf(in.min_speed))) U = in.up_override;
  if ((flags & 8) && !(sf(U.y) >= F(0x3f733333))) return false;
  if (flags >> 16 & 1) {
    const Vec4& s = c.ActorTransform().r[0];
    const sf d = (ny * s.y + nx * s.x) + nz * s.z;
    if (d > sf(0.5f) || !(d >= sf(-0.5f))) return false;
  }
  if (swing && th > F(0x3f666666) && !c.ValidateForSwing(P, N, v)) return false;
  const bool b0 = flags & 1;
  if (!b0) c.StampA40();
  const bool vol = c.VolumeAllows();
  if (!(in.f802 & 0x80) && !b0 && !skip && !vol) return false;
  if (flags >> 13 & 1) return false;

  if (crawl) return c.RequestCrawlToWallRun(P, N, handle, U);
  WallRunEntryRequest q;
  q.point = P, q.normal = N, q.handle = handle, q.up = U;
  q.anim = anim;
  q.no_b4 = !(flags >> 4 & 1), q.b5 = flags >> 5 & 1, q.b11 = flags >> 11 & 1;
  q.crawl = 0, q.swing = swing, q.wingsuit = wingsuit;
  if (fixed_anim) {
    q.anim = 0xe01a3c5e, q.min_speed = float(F(0x3ee66666));
  } else {
    q.min_speed = float(wingsuit && sf(in.g181c) > sf(in.f7d4) ? fmax_sse(minw, k1) : minw);
  }
  if (!c.RequestWallRun(q)) return false;
  if (!(flags >> 14 & 1) && !c.RequesterE38()) c.ConsumeJump();
  return true;
}

namespace {

// The length of (x, y, z) scaled by m = max(|x|, max(|z|, |y|)); NaN when m is 0.
sf ScaledLen(sf x, sf y, sf z, sf* m) {
  *m = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), fabs_bits(y)));
  const sf s = k1 / *m;
  const sf xs = s * x, ys = s * y, zs = s * z;
  return sqrt_ss((xs * xs + ys * ys) + zs * zs) * *m;
}

}  // namespace

bool ValidateWallRunPositionForSwing(const Vec3& hero, const Vec3& P, const Vec3& N, const Vec3& v,
                                     SwingWallCheckCalls& c) {
  Vec3 A;
  if (!c.SwingAnchor(&A)) return true;
  sf m1, m2;
  const sf rope = ScaledLen(sf(A.x) - hero.x, sf(A.y) - (sf(hero.y) + F(0x3f000000)), sf(A.z) - hero.z, &m1);
  const sf far = ScaledLen(sf(A.x) - (sf(N.x) + P.x), sf(A.y) - (sf(N.y) + P.y), sf(A.z) - (sf(N.z) + P.z), &m2);
  const sf wall = k0 < m2 ? far : k0;
  sf hx = v.x, hz = v.z;
  const sf hm = fmax_sse(fabs_bits(hx), fmax_sse(fabs_bits(hz), k0));
  if (hm > k0) {
    const sf s = k1 / hm;
    const sf zs = s * hz, xs = s * hx;
    const sf r = k1 / sqrt_ss(xs * xs + zs * zs);
    hx = r * xs, hz = r * zs;
  }
  const sf angle = AngleBetween(V(hx, k0, hz), -N);
  const sf turn = fmin_sse(fmax_sse(angle * F(0x4012ad5c) - F(0x3f4ccccc), k0), k1) * F(0x41c80000);
  const sf limit = k0 < m1 ? (turn + rope) + F(0x41a00000) : turn + F(0x41a00000);
  if (!(limit >= wall)) return false;
  if (!c.HasHunter()) return true;

  const sf dx = sf(P.x) - hero.x, dy = sf(P.y) - hero.y, dz = sf(P.z) - hero.z;
  const sf t = (sf(N.x) * dx + sf(N.y) * dy) + sf(N.z) * dz;
  const Vec3 spot = V((sf(P.x) - (dx - sf(N.x) * t)) + N.x, (sf(P.y) - (dy - sf(N.y) * t)) + N.y,
                      (sf(P.z) - (dz - sf(N.z) * t)) + N.z);
  wallprobe::LedgeQuery q = wallprobe::default_query();
  q.basis = BasisFromDirPos(spot, -N, {0.0f, 1.0f, 0.0f});
  q.include |= 1;
  q.maxAhead = 2.0f;
  q.maxBehind = 1.5f;
  q.maxLateral = 0.5f;
  q.maxDy = 3.5f;
  q.align0 = q.align1 = float(F(0x3f333333));
  q.keepT = 1;
  wallprobe::LedgeHit hit;
  if (!c.HunterQuery(q, &hit)) return true;
  ledge::Entry e;
  c.FromHit(e, hit);
  const Vec3 &p = e.point, &s = e.side;
  const sf top = sf(p.y) + k1;
  const Vec3 from = V(sf(p.x) + s.x, top + s.y, sf(p.z) + s.z);
  const Vec3 to = V(sf(p.x) - sf(s.x) * 8.0f, top - sf(s.y) * 8.0f, sf(p.z) - sf(s.z) * 8.0f);
  Vec3 h;
  if (!c.Sweep(from, to, 0.25f, &h)) return false;
  const sf behind = ((sf(h.y) - p.y) * s.y + (sf(h.x) - p.x) * s.x) + (sf(h.z) - p.z) * s.z;
  return behind >= F(0xc0400000);
}

}  // namespace msm2::wallrun
