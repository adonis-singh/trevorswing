// The web-line rope update 0xaafef0 with the far end 0xaad4c0, the captured frame 0xab52f0, the window 0xaad260,
// the sway spring 0xaaf1f0 (tuning 0xaabbf0, step 0x3114020) and the kill 0xaac940. Every product and sum is in the
// original's instruction order.
#include <cstdlib>

#include "msm2/camera.h"
#include "msm2/webline.h"

namespace msm2::webline {

namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

const sf kZero = 0.0f, kOne = 1.0f, kHalf = 0.5f;
const sf kEps = F(0x38d1b717);       // 1e-4
const sf kTiny = F(0x26901d7d);      // 1e-15
const sf kMilli = F(0x3a83126f);     // 0.001
const sf kPi = F(0x40490fdb);
const sf kTwoPi = F(0x40c90fdb);
const sf kHalfPi = F(0x3fc90fdb);

// ucomiss against 0 with jne only: a NaN component counts as zero.
bool Zero(const Vec3& v) { return !(v.x < 0 || v.x > 0) && !(v.y < 0 || v.y > 0) && !(v.z < 0 || v.z > 0); }

bool Finite(const Vec3& v) {
  const auto e = [](float f) { return (__builtin_bit_cast(uint32_t, f) & 0x7f800000u) != 0x7f800000u; };
  return e(v.x) && e(v.y) && e(v.z);
}

// The engine's x86 timer step: t - dt unless t <= dt with dt >= 0, then 0.
float Countdown(sf t, sf dt) { return float(t > dt || !(dt >= kZero) ? t - dt : kZero); }

void NoSpline(const Rope& r, RopeCalls& c) {
  if ((r.flags & 0x80) && c.OwnerKind() == 4) std::abort();  // parent spline 0x394bc0, not ported
}

// 0xaae450: returns at once unless the acquire flags have bit 4 (capture on release, not ported).
void CaptureOnRelease(const Rope& r) {
  if (r.user & 0x10) std::abort();
}

struct Tuning {
  sf a[13];
};

// 0xaabbf0: the sway block's 13 values.
Tuning Tune(const SwayBlock& b) {
  const auto neg_abs = [](float x) { return float(-sf(fabs_bits(x))); };
  Tuning t;
  t.a[0] = fmax_sse(b.f[0], 0.0f);
  t.a[1] = neg_abs(b.f[1]);
  t.a[2] = Sat(b.f[6]);
  t.a[3] = neg_abs(b.f[3]);
  t.a[4] = fmax_sse(b.f[4], 0.0f);
  t.a[5] = Sat(b.f[5]);
  t.a[6] = fmax_sse(b.f[6], 0.0f);
  t.a[7] = Sat(b.f[7]);
  t.a[8] = Sat(b.f[9]);
  t.a[9] = Sat(b.f[8]);
  t.a[10] = neg_abs(b.f[10]);
  t.a[11] = fmax_sse(b.f[11], 0.0f);
  t.a[12] = fmax_sse(b.f[12], 0.0f);
  return t;
}

// 0x3114020(a, b, maxDelta): a moved toward b by at most maxDelta.
Vec3 StepToward(const Vec3& a, const Vec3& b, sf maxd) {
  const sf dx = sf(b.x) - a.x, dy = sf(b.y) - a.y, dz = sf(b.z) - a.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
  const sf s = kOne / m;
  const sf xs = dx * s, ys = dy * s, zs = dz * s;
  const sf l0 = sqrt_ss((ys * ys + xs * xs) + zs * zs) * m;
  const sf l = kZero < m ? l0 : kZero;
  const sf k0 = fmin_sse(l, maxd) / l;
  const sf k = l != kZero ? k0 : kZero;
  return {float(dx * k + a.x), float(dy * k + a.y), float(dz * k + a.z)};
}

// The normalize scaled by max(max(|z|,|y|),|x|), (y² + x²) + z², the products v*s and k*v; v unchanged if max <= 0.
Vec3 NormZYX(sf x, sf y, sf z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (!(m > kZero)) return {float(x), float(y), float(z)};
  const sf s = kOne / m;
  y = y * s, z = z * s, x = x * s;
  const sf k = kOne / sqrt_ss((y * y + x * x) + z * z);
  return {float(k * x), float(k * y), float(k * z)};
}

}  // namespace

float LenVS(const Vec3& v) {
  const sf x = v.x, y = v.y, z = v.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  const sf s = kOne / m;
  const sf xs = x * s, ys = y * s, zs = z * s;
  const sf l = sqrt_ss((ys * ys + xs * xs) + zs * zs) * m;
  return float(kZero < m ? l : kZero);
}

Vec3 Slot(RopeManager& m, const Vec3 (&arr)[11], int32_t slot, RopeCalls& c) {
  if (uint32_t(slot) > 10) return {0, 0, 0};
  if (c.FrameClock() > m.stamp + 1) c.RefreshSlots(m);
  return arr[slot];
}

float Window(float x_, float a_, float b_, float in_, float out_) {
  const sf x = x_, a = a_, b = b_;
  if (a > b || !(x >= a) || x > b) return 0.0f;
  sf in = in_, out = out_;
  const sf sum = in + out;
  if (sum > kOne) {
    const sf k = kOne / sum;
    in = in * k;
    out = out * k;
  }
  const sf r = Ramp(x_, a_, b_);
  if (!(r >= in)) return !(in >= kMilli) ? 1.0f : float(r / in);
  if (r > kOne - out) return out > sf(F(0x3f7fbe77)) ? 0.0f : float((kOne - r) / out);
  return 1.0f;
}

Vec3 FarEnd(const Rope& r, RopeCalls& c) {
  if (r.captured && (r.user & 0x11) == 1) return r.cap_world;
  Vec3 p = r.far_local;
  if (r.far_entity != 0) {
    EntityRef e;
    if (!c.Entity(r.far_entity, &e)) {
      p = r.captured ? r.cap_world : r.far_world;
    } else {
      if (e.present && e.kind == 0 && r.far_joint != 0) std::abort();  // joint far end 0x2b16f60, not ported
      const Mat4& M = e.world;
      const sf lx = r.far_local.x, ly = r.far_local.y, lz = r.far_local.z;
      p.x = float((lz * M.r[2].x + lx * M.r[0].x) + (ly * M.r[1].x + e.pos.x));
      p.y = float((lz * M.r[2].y + lx * M.r[0].y) + (ly * M.r[1].y + e.pos.y));
      p.z = float((lz * M.r[2].z + lx * M.r[0].z) + (ly * M.r[1].z + e.pos.z));
    }
  }
  if (Finite(p)) return p;
  if (Finite(r.far_local)) return r.far_local;
  return {0, 0, 0};
}

void CaptureFrame(Rope& r, RopeCalls& c) {
  EntityRef e;
  if (r.captured && c.Entity(r.entity, &e)) {
    if (e.present && e.kind == 0 && r.cap_joint >= 0) std::abort();  // joint capture 0x31151c0, not ported
    const Mat4& M = e.world;
    const sf nx = r.cap_nlocal.x, ny = r.cap_nlocal.y, nz = r.cap_nlocal.z;
    r.cap_normal.x = float((nx * M.r[0].x + ny * M.r[1].x) + nz * M.r[2].x);
    r.cap_normal.y = float((nx * M.r[0].y + ny * M.r[1].y) + nz * M.r[2].y);
    r.cap_normal.z = float((nx * M.r[0].z + ny * M.r[1].z) + nz * M.r[2].z);
    const sf px = r.cap_local.x, py = r.cap_local.y, pz = r.cap_local.z;
    r.cap_world.x = float((py * M.r[1].x + px * M.r[0].x) + (pz * M.r[2].x + M.r[3].x));
    r.cap_world.y = float((py * M.r[1].y + px * M.r[0].y) + (pz * M.r[2].y + M.r[3].y));
    r.cap_world.z = float((py * M.r[1].z + px * M.r[0].z) + (pz * M.r[2].z + M.r[3].z));
  }
  r.far_world = FarEnd(r, c);
}

void KillRope(RopeManager& m, Rope& r, RopeCalls& c) {
  if (!(r.flags & 1)) return;
  m.live--;
  r.flags &= 0xfe;
  r.kind = 0;
  c.FreeInstances(r, c.Record(m, r.index));
  r.sound = 0;
  for (uint32_t& ray : r.rays) ray = 0xffff;
  r.cb = 0;
  r.cb_a00 = 0;
  r.cb_a08 = 0;
  r.fa10 = -1;
}

void Sway(RopeManager& m, Rope& r, float dt_, const Vec3& near, int first, RopeCalls& c) {
  const sf dt = dt_;
  if (!c.SwayOn()) {
    r.sway = {0, 0, 0};
    r.sway_vel = {0, 0, 0};
    return;
  }
  Tuning t;
  if (const SwayBlock* g = c.SwayGlobal()) {
    t = Tune(*g);
  } else {
    const RopeConfig& cfg = c.Config(r.cfg);
    uint32_t type;
    if (!c.SwayAssetType(cfg, &type)) return;
    if (type == 0xc5c00b23) {
      t = Tune(c.SwayDefault());
      t.a[11] = c.SwayAsset(cfg).f[0];
      t.a[12] = c.SwayAsset(cfg).f[1];
    } else if (type == 0xbe72fe4f) {
      t = Tune(c.SwayAsset(cfg));
    } else {
      return;
    }
    if (sf(r.sway_k) > kZero) t.a[11] = r.sway_k;
    if (sf(r.sway_damp) > kZero) t.a[12] = r.sway_damp;
  }
  sf* A = t.a;
  sf a3 = A[3], a6 = A[6];
  if (A[11] > kZero) {
    a3 = A[11] * A[3];
    const sf inv = kOne / A[11];
    a6 = sqrt_ss(fmax_sse(inv * A[6], kZero));
    A[6] = a6;
    A[3] = a3;
    A[8] = A[8] > kZero ? sf(crt_powf(float(A[8]), float(inv))) : kZero;
  }
  if (A[12] > kZero) {
    const sf k = A[12] > kOne ? fmin_sse(-(A[12] - kOne), A[12] * A[10]) : A[12] * A[10];
    A[10] = -(k * k);
    A[6] = sqrt_ss(fmax_sse(a6 / A[12], kZero));
  }

  const sf dx = sf(r.far_end.x) - near.x, dy = sf(r.far_end.y) - near.y, dz = sf(r.far_end.z) - near.z;
  sf len = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
  sf ux = dx, uy = dy, uz = dz;
  if (len > kZero) {
    const sf s = kOne / len;
    const sf ys = s * dy, zs = s * dz, xs = s * dx;
    const sf q = sqrt_ss((ys * ys + xs * xs) + zs * zs);
    const sf e = kOne / q;
    len = q * len;
    ux = xs * e, uz = zs * e, uy = ys * e;
  } else {
    len = kZero;
  }
  const sf span = fmax_sse(len, sf(F(0x3dcccccd)));
  const sf stiff = span * A[0];
  const sf rate = stiff > kZero ? a3 / sqrt_ss(fmax_sse(stiff, kZero)) : sf(F(0xc47a0000));
  const sf decay = ExpDecay(0.0f, 1.0f, float(rate), dt_);

  sf follow = A[4];
  if (A[8] >= kZero && A[8] < kOne) {
    const sf ls = Len(r.sway);
    const sf ramp = Ramp(float(ls), 0.0f, float(span * A[9]));
    const sf p = ramp > kZero ? sf(crt_powf(float(ramp), float(kOne - A[8]))) : kZero;
    follow = Sat(p) * A[4];
  }

  sf fx = kZero, fy = kZero, fz = kZero, maxd = kZero;
  if (!(kOne > sf(r.travel)) && !(r.flags & 2) && !(r.flags & 0x20) && !Zero(r.prev_near) && !Zero(r.prev_far)) {
    Vec3 v{0, 0, 0};
    c.Velocity(&v);
    const sf a6b = A[6];
    const Vec3& P = r.pts[first - 1];
    const sf ey = (sf(P.y) - r.prev_near.y) - v.y;
    const sf ex = (sf(P.x) - r.prev_near.x) - v.x;
    const sf ez = (sf(P.z) - r.prev_near.z) - v.z;
    fx = -(ex * a6b);
    fy = -(ey * a6b);
    fz = -(ez * a6b);
    if (r.sway_far) {
      const sf gx = (sf(r.far_end.x) - r.prev_far.x) - v.x;
      const sf gy = (sf(r.far_end.y) - r.prev_far.y) - v.y;
      const sf gz = (sf(r.far_end.z) - r.prev_far.z) - v.z;
      const Vec3 n = Norm({float(gx), float(gy), float(gz)});
      const sf d = fmax_sse(((gy - ey) * n.y + (gx - ex) * n.x) + (gz - ez) * n.z, kZero);
      fx = (d * n.x) * a6b + fx;
      fy = (d * n.y) * a6b + fy;
      fz = (d * n.z) * a6b + fz;
    }
    const sf dot = (fx * ux + uy * fy) + fz * uz;
    fy = fy - uy * dot;
    fx = fx - ux * dot;
    fz = fz - uz * dot;
    const Vec3 nf = Norm({float(fx), float(fy), float(fz)});
    const sf up = (sf(m.up.y) * nf.y + sf(m.up.x) * nf.x) + sf(m.up.z) * nf.z;
    if (up > kZero) fy = ((fy * A[2]) - fy) * up + fy;
    const sf dprev = Dist(r.prev_far, r.prev_near);
    const sf l2 = LenVS({float(sf(P.x) - r.far_end.x), float(sf(P.y) - r.far_end.y), float(sf(P.z) - r.far_end.z)});
    if (l2 > dprev) {
      const sf k = (dt * F(0x41f0009d)) * A[5];
      maxd = fmin_sse(sf(Len(r.sway)) * k, ((l2 - dprev) * kHalf) * k);
    }
  }

  if (!Zero(r.prev_near) && !Zero(r.prev_far)) {
    const Vec3 a = NormZYX(sf(r.prev_far.x) - r.prev_near.x, sf(r.prev_far.y) - r.prev_near.y,
                           sf(r.prev_far.z) - r.prev_near.z);
    const sf qa = (sf(a.y) * a.y + sf(a.x) * a.x) + sf(a.z) * a.z;
    const sf qu = (uy * uy + ux * ux) + uz * uz;
    const sf tol = F(0x3951b717);
    if (!(sf(fabs_bits(kOne - qa)) > tol) && !(sf(fabs_bits(kOne - qu)) > tol)) {
      const Quat q = QuatFromTo(a, {float(ux), float(uy), float(uz)});
      r.sway = Rotate(r.sway, q);
      r.sway_vel = Rotate(r.sway_vel, q);
    }
  }

  const Vec3 pv = r.sway_vel;
  if (!(kOne > sf(r.travel)) && !(r.flags & 0x20)) {
    r.sway_vel.x = float(((A[1] * m.up.x) * dt) + r.sway_vel.x);
    r.sway_vel.y = float(((A[1] * m.up.y) * dt) + r.sway_vel.y);
    r.sway_vel.z = float(((A[1] * m.up.z) * dt) + r.sway_vel.z);
  }
  const Vec3 old = r.sway;
  r.sway = {float(fx + r.sway.x), float(fy + r.sway.y), float(fz + r.sway.z)};
  r.sway = StepToward(r.sway, {0, 0, 0}, maxd);
  sf sx = sf(r.sway.x) - decay * r.sway.x;
  sf sy = sf(r.sway.y) - decay * r.sway.y;
  sf sz = sf(r.sway.z) - decay * r.sway.z;
  sx = (((sf(pv.x) + r.sway_vel.x) * kHalf) * dt) * follow + sx;
  sy = (((sf(r.sway_vel.y) + pv.y) * kHalf) * dt) * follow + sy;
  sz = (((sf(pv.z) + r.sway_vel.z) * kHalf) * dt) * follow + sz;
  const sf lim = span * A[7];
  const sf q = (sy * sy + sx * sx) + sz * sz;
  if (q > lim * lim) {
    const sf k = lim / sqrt_ss(q);
    const bool tiny = q < kTiny;
    sy = tiny ? kZero : sy * k;
    sz = tiny ? kZero : sz * k;
    sx = tiny ? lim : sx * k;
  }
  r.sway = {float(sx), float(sy), float(sz)};

  if (!(dt > kZero)) return;
  if (r.flags & 0x22) {
    r.sway_vel.y = float(sf(r.sway_vel.y) - decay * r.sway_vel.y);
    r.sway_vel.z = float(sf(r.sway_vel.z) - decay * r.sway_vel.z);
    r.sway_vel.x = float(sf(r.sway_vel.x) - decay * r.sway_vel.x);
    return;
  }
  const sf k = kOne / dt;
  r.sway_vel.y = float(((sy - old.y) - fy) * k);
  r.sway_vel.z = float(((sz - old.z) - fz) * k);
  r.sway_vel.x = float(((sx - old.x) - fx) * k);
  if (!(A[10] >= kZero)) r.sway_vel = ExpLerpV(r.sway_vel, {0, 0, 0}, float(A[10]), dt_);
}

void UpdateRope(RopeManager& m, Rope& r, float dt_, RopeCalls& c) {
  const sf dt = dt_;
  CaptureFrame(r, c);
  const RopeConfig& cfg = c.Config(r.cfg);

  Vec3 near{0, 0, 0}, aim{0, 0, 0};
  if (uint32_t(r.slot) <= 10) {
    near = Slot(m, m.web_start, r.slot, c);
    aim = Slot(m, m.gun_attach, r.slot, c);
  }
  NoSpline(r, c);

  const sf age = dt + r.age;
  r.age = float(age);
  const bool early1 = !(age >= sf(cfg.age_wave1));
  const bool early2 = !(age >= sf(cfg.age_wave2));
  const int n = cfg.points < 128 ? cfg.points : 128;
  const sf shape = Sat(sf(cfg.shape)) + kOne;
  const sf w0 = Sat((sf(cfg.window[0]) - -1.0f) * kHalf);
  const sf w1 = Sat((sf(cfg.window[1]) - -1.0f) * kHalf);
  const sf w2 = Sat((sf(cfg.window[2]) - -1.0f) * kHalf);
  const sf w3 = kOne - Sat((sf(cfg.window[3]) - -1.0f) * kHalf);

  r.amp = 0;
  sf decay = kOne;
  const sf rise2 = fmin_sse(sf(cfg.amp_rise2), sf(cfg.amp_end));
  const sf rise = fmin_sse(sf(cfg.amp_rise), rise2);
  const sf fall = fmax_sse(sf(cfg.amp_decay), kOne);
  if (!(age >= rise)) {
    sf u;
    if (sf(fabs_bits(rise)) > kEps) u = Sat(age / rise);
    else if (!(age >= kZero)) u = kZero;
    else u = kZero < age ? kOne : kHalf;
    r.amp = float((kOne - cfg.amp_start) * u + cfg.amp_start);
  } else if (!(age >= sf(cfg.amp_end))) {
    const sf a = kOne - Ramp(float(age), float(rise2), cfg.amp_end);
    r.amp = float(a);
    decay = (kOne - fall) * crt_powf(float(a), F(0x3f28f5c3)) + fall;
  } else if (sf(r.amp_hold) > kEps) {
    r.amp = r.amp_hold;
  }
  sf ripple = kZero, ripple_t = kZero;
  if (sf(cfg.ripple_len) > kEps && age > sf(cfg.amp_end)) {
    ripple_t = age - cfg.amp_end;
    ripple = kOne - Ramp(float(ripple_t), float(fmin_sse(sf(cfg.ripple_from), sf(cfg.ripple_len))), cfg.ripple_len);
  }

  uint8_t fl = r.flags;
  if (fl & 2) {
    const sf rel = dt + r.released;
    r.released = float(rel);
    if (rel > sf(cfg.release_time)) return KillRope(m, r, c);
    if (fl & 4) {
      CaptureOnRelease(r);
      r.flags &= 0xfb;
      fl = r.flags;
    }
    const sf g = sf(cfg.release_blend) > kEps ? sf(Ramp(r.released, 0.0f, cfg.release_blend)) : kOne;
    const sf s = dt * cfg.gravity;
    const sf tz = sf(r.pts[0].z) - s * m.up.z;
    const sf ty = sf(r.pts[0].y) - s * m.up.y;
    const sf dist = Dist(r.pts[0], r.far_end);
    const sf vz = ((tz - near.z) * g + near.z) - r.far_end.z;
    const sf vy = ((ty - near.y) * g + near.y) - r.far_end.y;
    const sf tx = sf(r.pts[0].x) - s * m.up.x;
    const sf vx = ((tx - near.x) * g + near.x) - r.far_end.x;
    const sf q = (vx * vx + vy * vy) + vz * vz;
    const sf k = dist / sqrt_ss(q);
    const bool tiny = q < kTiny;
    near.z = float((tiny ? kZero : vz * k) + r.far_end.z);
    near.y = float((tiny ? kZero : vy * k) + r.far_end.y);
    near.x = float((tiny ? dist : k * vx) + r.far_end.x);
    r.amp = 0;
    r.amp = Ramp(r.released, cfg.release_amp_from,
                 float(fmax_sse(sf(cfg.release_amp_to), sf(cfg.release_amp_from) + 0.25f)));
    decay = kOne;
  }
  if (fl & 0x20) {
    const sf rel = dt + r.released;
    r.released = float(rel);
    if (rel > sf(cfg.release_time)) return KillRope(m, r, c);
    if (fl & 4) {
      CaptureOnRelease(r);
      r.flags &= 0xfb;
    }
  }

  const Vec3 far = FarEnd(r, c);
  if (r.splat_state <= 2 && !(r.flags & 0x10)) r.far_end = far;
  int first = 1;
  r.pts[0] = near;
  if ((!(r.flags & 2) || (r.flags & 0x20)) && !Zero(aim) && Finite(aim)) {
    r.pts[1] = aim;
    near = aim;
    first = 2;
  }
  HandCurve(m, r, dt_, &first, c);

  const sf dz = sf(far.z) - near.z, dy = sf(far.y) - near.y, dx = sf(far.x) - near.x;
  const sf mx = fmax_sse(sf(fabs_bits(dx)), fmax_sse(fabs_bits(dz), fabs_bits(dy)));
  const sf s = kOne / mx;
  const sf zs = s * dz, ys = s * dy, xs = s * dx;
  const sf len0 = sqrt_ss((xs * xs + ys * ys) + zs * zs) * mx;
  const sf len = kZero < mx ? len0 : kZero;
  const Vec3 dir = len > kMilli ? Norm({float(dx), float(dy), float(dz)}) : Vec3{0, 0, 1};
  sf inv_len;
  if (Zero(r.frame_dir) || !(len >= sf(F(0x3dcccccd)))) {
    r.frame_dir = dir;
    inv_len = len > kEps ? kOne / len : kZero;
  } else {
    r.frame_dir = Rotate(r.frame_dir, m.up_turn);
    inv_len = kOne / len;
  }
  const sf ripple_k = inv_len * cfg.ripple_k;
  const Mat3 R = camera::MulMat3(BasisFromDir(r.frame_dir, m.up), QuatToMat(QuatFromTo(r.frame_dir, dir)));
  const Vec3 side = R.r[0], upv = R.r[1];

  r.phase1 = float(sf(early1 ? cfg.wave1_speed_early : cfg.wave1_speed) * dt + r.phase1);
  r.phase2 = float(sf(early2 ? cfg.wave2_speed_early : cfg.wave2_speed) * dt + r.phase2);
  const sf phase2_off = kPi * cfg.wave2_phase;
  const sf phase1_off = kPi * cfg.wave1_phase;
  const sf amp_len = sf(cfg.amp_len) > kEps ? Sat(len / cfg.amp_len) : kOne;

  sf u;
  const sf span = sf(cfg.travel_to) - cfg.travel_from;
  if (sf(fabs_bits(span)) > kEps) u = Sat((sf(r.age) - cfg.travel_from) / span);
  else if (!(sf(r.age) >= sf(cfg.travel_from))) u = kZero;
  else u = sf(cfg.travel_from) < sf(r.age) ? kOne : kHalf;
  const sf pw = crt_powf(float(u), float(sf(cfg.travel_exp) + kOne));
  const sf speed = ((sf(cfg.travel_fast) - cfg.travel_slow) * pw + cfg.travel_slow) * inv_len;
  r.travel = MoveTowards(r.travel, (r.flags & 0x20) == 0 ? 1.0f : 0.0f, float(speed), dt_);
  const uint8_t fl2 = r.flags;
  if ((fl2 & 0x20) && !(sf(r.travel) > kZero)) return KillRope(m, r, c);

  const int lead = first - 1;
  const int rem = n - lead;
  const int shot = simd::cvttss_si32(simd::set_ss(float(sf(float(rem)) * r.travel)));
  const int k = shot > 2 ? shot : 2;
  const int total = (k < rem ? k : rem) + lead;
  r.flags = (fl2 & 0xf7) | (sf(r.travel) >= kOne ? 0 : 8);
  c.Splat(m, r, dt_);
  if ((fl2 & 8) && !(r.flags & 8) && !(r.flags2 & 2)) c.Arrived(r);

  int count = total;
  if (r.fixed_count == 0) {
    Sway(m, r, dt_, near, first, c);
    NoSpline(r, c);
    const sf fe_x = r.far_end.x, fe_y = r.far_end.y, fe_z = r.far_end.z;
    for (int i = first; i < total - 1; i++) {
      const sf t = sf(float(i - lead)) / sf(float(rem - 1));
      sf p = crt_powf(float(t), float(shape));
      const sf pl = p * len;
      const sf f = Sat(pl * inv_len);
      const sf bx = (fe_x - near.x) * f + near.x;
      const sf by = (fe_y - near.y) * f + near.y;
      const sf bz = (fe_z - near.z) * f + near.z;
      sf h = f > kHalf ? (kOne - f) + (kOne - f) : f + f;
      h = h * (sf(2.0f) - h);
      sf px = h * r.sway.x + bx;
      sf py = by + h * r.sway.y;
      sf pz = bz + h * r.sway.z;
      const uint8_t fi = r.flags;
      if (!(kEps >= sf(r.amp)) && (!(fi & 2) || (fi & 0x20))) {
        sf k1 = sf(cfg.wave1_len) == kZero || cfg.wave1_len != cfg.wave1_len ? kHalf : kOne / cfg.wave1_len;
        sf k2 = sf(cfg.wave2_len) == kZero || cfg.wave2_len != cfg.wave2_len ? kHalf : kOne / cfg.wave2_len;
        const sf id = kOne / decay;
        k2 = k2 * id;
        k1 = k1 * id;
        if (sf(cfg.stretch) > kOne && pl > sf(cfg.stretch_from)) {
          const sf w = sf(cfg.stretch_to) - cfg.stretch_from;
          const sf st = sf(fabs_bits(w)) > kEps ? Sat((pl - cfg.stretch_from) / w) : kOne;
          const sf mul = kOne / ((sf(cfg.stretch) - kOne) * st + kOne);
          k1 = k1 * mul;
          k2 = k2 * mul;
        }
        const sf ph1 = kTwoPi * r.phase1 + phase1_off;
        const sf ph2 = (kTwoPi * r.phase2 + phase2_off) - kHalfPi;
        if (fi & 0x20) p = kOne - p;
        const sf win = Window(float(Sat((p * len) * inv_len)), float(w0), float(w1), float(w2), float(w3));
        const sf a1 = ((sf(r.wave_scale) * cfg.wave1_amp) * win) * amp_len;
        const sf a2 = ((sf(r.wave_scale) * cfg.wave2_amp) * win) * amp_len;
        const sf arg1 = ((k1 * kTwoPi) * pl) - ph1;
        const sf arg2 = ((k2 * kTwoPi) * pl) - ph2;
        const sf u1 = (sf(Sin(float(arg1))) * r.amp) * a1;
        const sf u2 = (sf(Sin(float(arg2))) * r.amp) * a2;
        px = u1 * upv.x + px;
        py = u1 * upv.y + py;
        pz = u1 * upv.z + pz;
        px = u2 * side.x + px;
        py = py + u2 * side.y;
        pz = pz + u2 * side.z;
      } else if (ripple > kEps) {
        const sf x7 = (kTwoPi * ripple_t) * cfg.ripple_freq;
        const sf x6 = x7 - kHalfPi;
        const sf win = Window(float(f), float(w0), float(w1), float(w2), float(w3));
        const sf a = (win * cfg.ripple_amp) * ripple;
        const sf x3 = (kTwoPi * ripple_k) * pl;
        const sf u1 = sf(Sin(float(x3 - x6))) * a;
        const sf u2 = sf(Sin(float(x3 - x7))) * a;
        px = u1 * upv.x + px;
        py = u1 * upv.y + py;
        pz = u1 * upv.z + pz;
        px = u2 * side.x + px;
        py = py + u2 * side.y;
        pz = pz + u2 * side.z;
      } else if (fi & 2) {
        const sf x8 = (kTwoPi * ripple_t) * cfg.release_wave_freq;
        const sf x6 = x8 - kHalfPi;
        const sf win = Window(float(f), -1.0f, 1.0f, F(0xbf666666), F(0x3f666666));
        const sf a = win * cfg.release_wave_amp;
        const sf x2 = (kTwoPi / cfg.release_wave_len) * pl;
        const sf u1 = sf(Sin(float(x2 - x6))) * a;
        const sf u2 = sf(Sin(float(x2 - x8))) * a;
        const sf am = r.amp;
        px = ((u1 * upv.x) * am) + px;
        py = am * (u1 * upv.y) + py;
        pz = am * (u1 * upv.z) + pz;
        px = ((u2 * side.x) * am) + px;
        py = py + am * (u2 * side.y);
        pz = pz + am * (u2 * side.z);
        const sf e = kOne - Sat(sf(fabs_bits(kHalf - f)) + fabs_bits(kHalf - f));
        const sf hump = (sf(3.0f) - (e + e)) * (e * e);
        const sf sag = hump * ((sf(r.released) * r.amp) * cfg.sag);
        px = px - sag * m.up.x;
        py = py - sag * m.up.y;
        pz = pz - sag * m.up.z;
      }
      r.pts[i] = {float(px), float(py), float(pz)};
      if (!Finite(r.pts[i])) r.pts[i] = i == 0 ? c.ActorPosition() : r.pts[i - 1];
    }
    const sf e = crt_powf(r.travel, float(shape));
    r.pts[total - 1] = {float((fe_x - near.x) * e + near.x), float((fe_y - near.y) * e + near.y),
                        float((fe_z - near.z) * e + near.z)};
  } else {
    for (uint32_t j = 0; j < r.fixed_count; j++) r.pts[j + first] = r.fixed[j];
    count = int(r.fixed_count) + first + 1;
    r.pts[r.fixed_count + first] = r.far_end;
  }
  r.count = count;
  r.prev_near = r.pts[first - 1];
  r.prev_far = r.far_end;
  Strands(m, r, first, upv, side, c);

  if (r.inst[2] != 0) r.timer8 = Countdown(r.timer8, dt);
  if (r.inst[3] != 0) {
    r.timer_c = Countdown(r.timer_c, dt);
    r.effect_index = 0;
  }
  if (r.inst[4] != 0) {
    if (c.Instance(r.inst[4]) && r.count != 0) {
      c.PlaceEffect(r);
      if (!(r.timer10 < 0 || r.timer10 > 0)) r.effect_pin = 0;
    }
    r.timer10 = Countdown(r.timer10, dt);
  }
  c.Effects(r);
  r.flags &= 0xbf;
}

}  // namespace msm2::webline
