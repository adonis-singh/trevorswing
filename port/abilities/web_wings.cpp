#include "msm2/abilities_web_wings.h"

#include "../math/sse.h"

#include <cstring>
#include <initializer_list>

namespace msm2::abilities {

namespace {

constexpr float F(uint32_t b) { return FloatFromBits(b); }

sf Lerp(sf a, sf b, sf t) { return (b - a) * t + a; }
sf RampS(sf x, sf a, sf b) { return sf(Ramp(float(x), float(a), float(b))); }

// Dive boost perk blend factor (0x143f7d0, 0x143a690): ramp of +0x824 through the perk's +0x8/+0xc/+0x10.
sf PerkBlend(const WingsuitGlideLocal& d, const WingsPerkData& p) {
  sf v = d.s(0x824);
  if (v < p.s(0xc)) return RampS(v, p.s(0x8), p.s(0xc)) * p.s(0x14);
  return RampS(v, p.s(0xc), p.s(0x10)) * (sf(1.0f) - p.s(0x14)) + p.s(0x14);
}

// 0x1439410(old, &v, g, transfer, h): moves the vertical energy lost to drag into horizontal speed.
void DragTransfer(const Vec3& old, WingsuitGlideLocal& d, uint32_t vOff, sf g, sf pct, sf h) {
  const sf L = sf(Len(old));
  sf e = L * sf(0.5f) * L;
  Vec3 v = d.v(vOff);
  sf dy = sf(v.y) * h - sf(old.y) * h;
  e = e - fabs_bits(g) * dy;
  const sf hl = LenXZ_MaxXZ(sf(v.x), sf(v.z));
  sf k = fmax_sse(e + e, sf(0.0f)) - sf(v.y) * sf(v.y);
  sf nh = (sqrt_ss(fmax_sse(k, sf(0.0f))) - hl) * pct + hl;
  nh = fmax_sse(nh, hl);
  sf q = sf(v.x) * sf(v.x) + sf(v.z) * sf(v.z);
  sf x, z;
  if (q < sf(F(0x26901d7d))) {
    x = nh;
    z = sf(0.0f);
  } else {
    sf s = nh / sqrt_ss(q);
    x = s * sf(v.x);
    z = s * sf(v.z);
  }
  d.setv(vOff, {float(x), v.y, float(z)});
}

}  // namespace

void WingsAeroDragScale(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float aero, WingsEnv& env) {
  const sf x = aero, mid = s.s(0x23c);
  sf r;
  if (x >= mid)
    r = Lerp(s.s(0x244), s.s(0x248), RampS(x, mid, s.s(0x240)));
  else
    r = Lerp(sf(1.0f), s.s(0x244), RampS(x, s.s(0x238), mid));
  d.setf(0x5c8, r);
  if (!env.HasPerk(kPerkWingsDiveBoost)) return;
  const WingsPerkData& p = env.PerkData(kPerkWingsDiveBoost);
  sf k = PerkBlend(d, p);
  d.setf(0x5c8, ((p.s(0x24) - sf(1.0f)) * k + sf(1.0f)) * d.s(0x5c8));
}

void WingsDiveBoost(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float hf, WingsEnv& env) {
  const sf h = hf;
  sf dur = s.s(0x224), accel = s.s(0x220), cap = s.s(0x228);
  if (env.HasPerk(kPerkWingsDiveBoost)) {
    const WingsPerkData& p = env.PerkData(kPerkWingsDiveBoost);
    sf t = PerkBlend(d, p);
    dur = dur + (p.s(0x18) - dur) * t;
    accel = accel + (p.s(0x1c) - accel) * t;
    cap = cap + (p.s(0x20) - cap) * t;
  }
  if (!(dur >= d.s(0x588))) return;
  const Vec3 v = d.v(0x530);
  const sf hs = LenXZ_MaxXZ(sf(v.x), sf(v.z));
  sf dv = fmin_sse((d.s(0x59c) * sf(0.75f) + sf(0.25f)) * (accel * h), fmax_sse(cap - hs, sf(0.0f)));
  Vec3 dir;
  if (hs > sf(F(0x3cf5c28f))) {
    XZ n = NormXZ_MaxZ0X(sf(v.x), sf(v.z));
    dir = {float(n.x), 0.0f, float(n.z)};
  } else {
    dir = d.v(0x7a4);
  }
  const sf ax = sf(dir.x) * dv, ay = sf(dir.y) * dv, az = dv * sf(dir.z);
  auto add = [&](uint32_t o, sf a) { d.setf(o, a + d.s(o)); };
  add(0x518, ax);
  add(0x51c, ay);
  add(0x520, az);
  add(0x534, ay);
  add(0x530, ax);
  add(0x524, ax);
  add(0x538, az);
  add(0x52c, az);
  add(0x528, ay);
  d.setv(0x53c, Norm(d.v(0x530)));
}

void WingsDeployDrag(WingsuitGlideLocal& d, const HeroWingsuitConfig& H, float hf) {
  const sf h = hf;
  const sf vy = d.s(0x534);
  const sf c = Lerp(H.s(0xbc), H.s(0xc0), RampS(fabs_bits(vy), H.s(0xc4), H.s(0xc8)));
  const sf t = RampS(d.s(0x588), H.s(0xb0), H.s(0xb4));
  const sf f = sf(1.0f) - sf(crt_powf(float(t), H.f(0xb8)));
  const sf dragV = c * f * vy * (vy * sf(-0.5f));
  const sf cy = d.s(0x51c);
  const sf dragC = c * f * cy * (cy * sf(-0.5f));
  const Vec3 carried = d.v(0x518), vel = d.v(0x530);
  d.setf(0x51c, (sf(0.0f) <= cy ? dragC : -dragC) * h + cy);
  d.setf(0x534, (sf(0.0f) <= vy ? dragV : -dragV) * h + vy);
  const sf pct = Lerp(H.s(0xcc), H.s(0xd0), RampS(fabs_bits(d.s(0x534)), H.s(0xd4), H.s(0xd8)));
  DragTransfer(carried, d, 0x518, d.s(0x578), pct, h);
  DragTransfer(vel, d, 0x530, d.s(0x578), pct, h);
  d.setv(0x548, Norm(d.v(0x530)));
}

void WingsAero(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, const HeroWingsuitConfig& H, float hf,
               WingsEnv& env) {
  const sf h = hf, one = 1.0f, zero = 0.0f;
  // Gravity, then the updraft push along +0x678.
  d.setf(0x534, h * d.s(0x578) + d.s(0x534));
  d.setv(0x548, Norm(d.v(0x530)));
  Vec3 v = d.v(0x530);
  const sf speed = sf(Len(v));
  const Vec3 p = d.v(0x678);
  const sf q = (sf(p.x) * p.x + sf(p.y) * p.y) + sf(p.z) * p.z;
  const sf dot = (sf(p.y) * v.y + sf(p.x) * v.x) + sf(p.z) * v.z;
  const sf k = sf(F(0x26901d7d)) < fabs_bits(q) ? dot / q : zero;
  const sf pl = sf(Len({float(sf(p.x) * k), float(sf(p.y) * k), float(sf(p.z) * k)}));
  const sf push = fmin_sse(fmax_sse(d.s(0x688) - pl, zero), h * d.s(0x684));
  d.setf(0x530, sf(p.x) * push + v.x);
  d.setf(0x534, sf(p.y) * push + d.s(0x534));
  d.setf(0x538, sf(p.z) * push + d.s(0x538));
  if (d.s(0x690) > d.s(0x68c)) {
    const sf t = RampS(d.s(0x690) - d.s(0x68c), d.s(0x69c), d.s(0x6a0));
    d.setf(0x534, d.s(0x534) - (one - t) * d.s(0x698) * h);
  }
  // Lift direction: side x dir, side = (dir.z, 0, -dir.x) or +0x784 near vertical.
  const Vec3 dir = d.v(0x548);
  Vec3 side;
  if (fabs_bits(sf(dir.y)) > sf(F(0x3f7f7cee)))
    side = d.v(0x784);
  else
    side = {dir.z, 0.0f, float(-sf(dir.x))};
  sf lx = sf(dir.y) * side.z - sf(side.y) * dir.z;
  const sf ly = sf(dir.z) * side.x - sf(side.z) * dir.x;
  sf lz = sf(side.y) * dir.x - sf(dir.y) * side.x;
  if (sf(dir.y) > zero) {
    const sf c = Sat((sf(dir.y) - sf(F(0x3e99999a))) * sf(F(0x3fd55556))) * sf(F(0x3e19999a));
    lx = (one - c * one) * lx;
    lz = (one - c * one) * lz;
  }
  const sf lim = d.s(0x6a0) * sf(1.25f);
  if (d.s(0x690) < lim) {
    const sf t = RampS(d.s(0x690), d.s(0x68c), lim);
    lz = lz - lz * (one - t);
    lx = lx - lx * (one - t);
  }
  // Zero-angle coefficients over time since deploy and horizontal speed.
  v = d.v(0x530);
  sf tb = RampS(d.s(0x588), s.s(0x54), s.s(0x58));
  tb = tb * tb;
  const sf tz = RampS(LenXZ_MaxXZ(sf(v.x), sf(v.z)), s.s(0x64), s.s(0x68));
  sf liftZ = Lerp(Lerp(s.s(0x78), s.s(0x80), tb), Lerp(s.s(0x7c), s.s(0x84), tb), tz);
  const sf dragZ = Lerp(Lerp(s.s(0xb0), s.s(0xb8), tb), Lerp(s.s(0xb4), s.s(0xbc), tb), tz);
  // Pitch in degrees (+0x5dc blends in by +0x5e8), dive amount and rise amount.
  sf pitch = sf(NegElev(d.v(0x548))) * sf(F(0x42652ee0));
  if (!(sf(F(0x38d1b717)) >= d.s(0x5e8))) {
    const sf p2 = sf(NegElev(d.v(0x5dc))) * sf(F(0x42652ee0));
    pitch = pitch + ((pitch - p2) - pitch) * d.s(0x5e8);
  }
  const sf rd = s.s(0x50);
  const sf dive = RampS(pitch, rd, sf(90.0f));
  const sf rise = (one - sf(Cos(float(RampS(pitch, zero, rd) * sf(F(0x40490fdb)))))) * sf(0.5f);
  sf drag;
  if (pitch > s.s(0x50)) {
    drag = dragZ + (s.s(0xc0) - dragZ) * dive;
  } else {
    sf r;
    if (d.s(0x590) >= s.s(0xd0))
      r = RampS(d.s(0x590), s.s(0xd0), s.s(0xd4)) * (s.s(0xc8) - s.s(0xc4)) + s.s(0xc4);
    else
      r = RampS(d.s(0x590), s.s(0xcc), s.s(0xd0)) * (s.s(0xc4) - dragZ) + dragZ;
    const sf m = fmax_sse(-d.s(0x574), zero);
    drag = dragZ + (((dragZ - r) * rise + r) - dragZ) * m;
  }
  if (d.s(0x574) < sf(F(0xb8d1b717))) {
    sf a, b, t;
    if (d.s(0x590) >= s.s(0x98)) {
      t = RampS(d.s(0x590), s.s(0x98), s.s(0x9c));
      a = s.s(0x8c);
      b = s.s(0x90);
    } else {
      a = s.s(0x88);
      t = RampS(d.s(0x590), s.s(0x94), s.s(0x98));
      b = s.s(0x8c);
    }
    const sf r = t * (b - a) + a;
    const sf w = fabs_bits(d.s(0x574)) * (one - d.s(0x584));
    liftZ = w * (((s.s(0xa0) - r) * rise + r) - liftZ) + liftZ;
  }
  const sf ts = RampS(speed, s.s(0xd8), s.s(0xdc));
  const sf drag2 = fmax_sse(ts * s.s(0xe0) * (one - dive) + drag, zero);
  // Perks and the penalty timer.
  sf dragF = one, liftF = one;
  if (s.u8(0x291)) dragF = H.s(env.HasPerk(kPerkWingsDrag) ? 0x124 : 0x120);
  if (s.u8(0x290)) liftF = H.s(env.HasPerk(kPerkWingsLift) ? 0x114 : 0x110);
  const sf dd = dragF * drag2 * d.s(0x5c8) * d.s(0x694);
  sf lift = liftZ * liftF;
  const sf tp = RampS(d.s(0x58c), s.s(0x110), s.s(0x114));
  const sf m = one - d.s(0x5c0);
  lift = lift + tp * s.s(0x108) / liftF * m;
  sf drag3 = fmax_sse(tp * s.s(0x10c) / dragF * m + dd - d.s(0x5c4), zero);
  // Ground lift near the ground when not climbing.
  if (!(sf(F(0x3dcccccd)) < d.s(0x574)) && (d.u8(0x830) & 0x20)) {
    const sf g = one - RampS(d.s(0x7b8) - d.s(0x800), s.s(0xf0), s.s(0xf4));
    const sf acc = g >= sf(F(0x38d1b717)) ? g * h + d.s(0x594) : zero;
    d.setf(0x594, acc);
    const sf bt = RampS(acc, s.s(0xfc), s.s(0x100));
    lift = lift + (one - bt) * s.s(0xf8) * (Sat(d.s(0x59c) * sf(2.0f)) * g);
  } else {
    d.setf(0x594, zero);
  }
  if (d.u8(0x700) == 3 && d.s(0x7f8) < d.s(0x778)) lift = zero;
  if (!(sf(env.TimeInState()) >= d.s(0x598))) {
    lift = lift * sf(F(0x3dcccccd));
    drag3 = drag3 * sf(F(0x3dcccccd));
  }
  // Forces and integration.
  const sf v2 = speed * speed;
  const sf L = v2 * lift * sf(F(0x3ba3d70a));
  d.setf(0x57c, L);
  const sf D = v2 * drag3 * sf(F(0x3ba3d70a));
  d.setf(0x580, D);
  v = d.v(0x530);
  const sf ay = L * ly - D * sf(dir.y);
  const sf az = L * lz - D * sf(dir.z);
  const sf vy = ay * h + sf(v.y);
  const sf ax = L * lx - D * sf(dir.x);
  sf nx, nz, ny0 = zero;
  if (sf(v.z) * az + sf(v.x) * ax >= zero) {
    nx = ax * h + sf(v.x);
    nz = az * h + sf(v.z);
  } else {
    const sf hs = LenXZ_MaxZ0X(sf(v.x), sf(v.z));
    const sf al = LenXZ_MaxZ0X(ax, az);
    sf nh = fmax_sse(hs - al * h, fmin_sse(hs, sf(F(0x3c23d70a))));
    if (nh >= sf(F(0x38d1b717))) {
      const sf q2 = sf(v.z) * sf(v.z) + sf(v.x) * sf(v.x);
      if (q2 < sf(F(0x26901d7d))) {
        nx = nh;
        nz = zero;
      } else {
        const sf r = nh / sqrt_ss(q2);
        nx = sf(v.x) * r;
        nz = sf(v.z) * r;
      }
    } else {
      nx = zero;
      nz = zero;
    }
  }
  d.setv(0x530, {float(nx), float(ny0 + vy), float(nz)});
  d.setv(0x548, Norm(d.v(0x530)));
}

void WingsUpdraft(WingsuitGlideLocal& d, WingsEnv& env) {
  d.set<uint64_t>(0x5f4, 0);
  d.set<uint64_t>(0x5fc, 0);
  if (env.UpdraftHandleLive(d.get<uint32_t>(0x5d0)) && d.get<uint32_t>(0x5d8) != 0) __builtin_trap();
  if (env.UpdraftVolumeAt(d.v(0x7b4))) __builtin_trap();
  d.set<uint64_t>(0x5cc, 0);
  d.set<uint32_t>(0x5d4, 0);
  env.ClearTrackerUpdraftBit();
  if (d.get<uint32_t>(0x5d8) != 0) __builtin_trap();  // 0x1441a30(this, 0, 1) leaving a volume
  d.b[0x830] &= ~1;
  d.set<uint32_t>(0x5f0, 0);
}

void WingsSteer(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float hf, WingsEnv& env) {
  const sf one = 1.0f, zero = 0.0f, half = 0.5f, h = hf, eps = F(0x38d1b717);
  const sf deg = F(0x42652ee0);
  sf p8 = one, pc = one, p10 = one;
  if (s.u8(0x292) && env.HasPerk(kPerkWingsSteer)) {
    const WingsPerkData& p = env.PerkData(kPerkWingsSteer);
    pc = p.s(0xc);
    p10 = p.s(0x10);
    p8 = p.s(0x8);
  }
  const sf sMax = p8 * s.s(0x1c8);
  const sf sMid = ((p8 - one) * half + one) * s.s(0x1cc);
  const sf aMin = s.s(0x1d0);
  const sf aMax = pc * s.s(0x1d8);
  const sf turnDec = p10 * s.s(0x1e0);
  const sf counterDec = fmax_sse(pc, p10) * s.s(0x1e4);
  const sf zeroDec = p10 * s.s(0x1e8);
  const sf aMid = ((pc - one) * half + one) * s.s(0x1d4);
  d.setf(0x5ec, h + d.s(0x5ec));

  const sf stick = d.s(0x7dc), as = fabs_bits(stick), midT = s.s(0x1dc);
  sf target, accel;
  if (as >= midT) {
    const sf t = RampS(as, midT, one);
    const sf r = (sMax - sMid) * t + sMid;
    target = zero <= stick ? r : -r;
    accel = (aMax - aMid) * t + aMid;
  } else {
    const sf t = RampS(as, zero, midT);
    const sf r = t * sMid;
    target = zero <= stick ? r : -r;
    accel = (aMid - aMin) * t + aMin;
  }

  const Vec3 v = d.v(0x530);
  const sf ya = (sf(v.y) * d.s(0x63c) + sf(v.x) * d.s(0x630)) + sf(v.z) * d.s(0x648);
  const sf xa = (sf(v.x) * d.s(0x638) + sf(v.y) * d.s(0x644)) + sf(v.z) * d.s(0x650);
  const sf yaw = sf(Atan2(float(ya), float(xa))) * deg;
  if (target > zero)
    target = target * (one - RampS(yaw, d.s(0x654), d.s(0x658)));
  else if (!(target >= zero))
    target = target * RampS(yaw, -d.s(0x658), -d.s(0x654));

  sf gate = as;
  if ((d.u8(0x830) & 4) && !(fabs_bits(target) >= eps) && fabs_bits(yaw) > d.s(0x66c)) {
    const sf ten = 10.0f;
    gate = RampS(fabs_bits(yaw), d.s(0x66c) - ten, d.s(0x66c) + ten);
    const sf push = zero <= yaw ? d.s(0x670) : -d.s(0x670);
    target = -(push * gate);
    accel = d.s(0x674);
    d.setf(0x7f0, 0.0f);
  }

  const sf roll = RampS(d.s(0x774), s.s(0x26c), s.s(0x270));
  const sf scale = (one - s.s(0x268)) * roll + s.s(0x268);
  const sf tgt = target * scale;
  const sf cur = d.s(0x560);
  sf dec;
  if (!(gate >= eps)) {
    dec = zeroDec;
  } else if ((zero <= cur ? one : -one) != (zero <= tgt ? one : -one)) {
    dec = counterDec;
  } else if (!(fabs_bits(tgt) >= fabs_bits(cur))) {
    dec = turnDec;
  } else {
    dec = scale * accel;
  }
  const sf newRate = MoveTowards(float(cur), float(tgt), float(dec), float(h));

  const sf w = Sat((d.s(0x7f0) - sf(F(0x3ea8f5c3))) * sf(F(0x3f5acdad)));
  const bool inUpdraft = !(eps >= d.s(0x5f0));
  sf alt = cur;
  if (w > eps) {
    const Vec3 base = d.v(inUpdraft ? 0x524 : 0x530);
    const Vec3 other = inUpdraft ? d.v(0x530) : env.CameraForward();
    const XZ a = NormXZ_MaxZ0X(sf(base.x), sf(base.z));
    const XZ b = NormXZ_MaxZ0X(sf(other.x), sf(other.z));
    const sf ang = AngleBetween({float(a.x), 0.0f, float(a.z)}, {float(b.x), 0.0f, float(b.z)});
    const sf cross = a.z * b.x - b.z * a.x;
    const sf off = cross < zero ? ang * deg : ang * sf(F(0xc2652ee0));
    if (inUpdraft) {
      alt = h > eps ? (sf(-1.0f) / h) * off : -off;
    } else {
      float vel = float(alt);
      ProfileStep(float(off), 0.0f, &vel, float((aMax - aMin) * w + aMin), float(turnDec), float(sMax), float(h),
                  0.0f, nullptr);
      alt = vel;
    }
  }
  const sf rate = (alt - newRate) * w + newRate;
  d.setf(0x560, rate);
  sf step = rate * h;
  if (step > zero)
    step = fmin_sse(fmax_sse(d.s(0x658) - yaw, zero), step);
  else if (!(step >= zero))
    step = fmax_sse(fmin_sse(-d.s(0x658) - yaw, zero), step);
  const sf invh = sf(F(0x2edbe6ff)) < fabs_bits(h) ? one / h : zero;
  d.setf(0x560, invh * step);
  const Quat q = AxisAngle({0.0f, 1.0f, 0.0f}, float(step * sf(F(0x3c8efa35))));
  d.setv(0x530, Rotate(d.v(0x530), q));
  d.setv(0x548, Norm(d.v(0x530)));
}

namespace {

// Stick remap shared by the dive and rise branches of 0x143a9e0 (StickMidInput, StickMidRemap).
sf PitchStick(sf ap, sf midIn, sf remap) {
  if (ap >= midIn) return RampS(ap, midIn, sf(F(0x3f7ae148))) * (sf(1.0f) - remap) + remap;
  return RampS(ap, sf(0.0f), midIn) * remap;
}

}  // namespace

void WingsPitch(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float hf) {
  const sf one = 1.0f, zero = 0.0f, h = hf;
  const sf stick = d.s(0x7e0);
  const sf t = RampS(fabs_bits(stick), s.s(0x158), one);
  const sf p = zero <= stick ? t : -t;
  const sf elev = sf(NegElev(d.v(0x548))) * sf(F(0x42652ee0));
  d.setf(0x574, p);
  d.setf(0x590, p >= sf(F(0xb8d1b717)) ? zero : h + d.s(0x590));
  if ((!(elev >= zero) && !(p >= zero)) || (elev > sf(85.0f) && p > zero)) {
    d.set<uint64_t>(0x56c, 0);
    return;
  }

  const Vec3 v = d.v(0x530);
  const sf A = (sf(v.y) * d.s(0x63c) + sf(v.x) * d.s(0x630)) + sf(v.z) * d.s(0x648);
  const sf B = (sf(v.x) * d.s(0x634) + sf(v.y) * d.s(0x640)) + sf(v.z) * d.s(0x64c);
  const sf C = (sf(v.x) * d.s(0x638) + sf(v.y) * d.s(0x644)) + sf(v.z) * d.s(0x650);
  const sf m = fmax_sse(fabs_bits(C), fabs_bits(A));
  const sf r = one / m, cs = C * r, as = A * r;
  const sf horiz = zero < m ? sqrt_ss(cs * cs + as * as) * m : zero;
  const sf pitch = sf(Atan2(float(B), float(horiz))) * sf(F(0xc2652ee0));

  const sf ap = fabs_bits(p), a35 = F(0x3eb33333);
  sf step, lo, hi;
  if (p > zero) {
    const sf k = one - RampS(pitch, d.s(0x65c), d.s(0x660));
    hi = s.s(0x19c);
    const sf b = crt_powf(float(RampS(elev, s.s(0x198), hi)), s.f(0x1a0));
    const sf spd = b * (s.s(0x1a8) - s.s(0x1a4)) + s.s(0x1a4);
    const sf sm = PitchStick(ap, s.s(0x1b4), s.s(0x1b8));
    const sf tgt = sm * spd * k;
    const sf acc = s.s(0x1ac), a = acc * a35;
    const sf nv = MoveTowards(d.f(0x56c), float(tgt), float((acc - a) * sm + a), float(h));
    const sf mv = fmin_sse(nv, tgt);
    d.setf(0x56c, mv);
    d.setf(0x570, 0.0f);
    step = mv * h;
    lo = zero;
  } else {
    const sf lim = p >= zero ? one : RampS(pitch, -d.s(0x660), -d.s(0x65c));
    const sf hgt = (d.u8(0x830) & 0x20) ? d.s(0x7b8) - d.s(0x800) : sf(2000.0f);
    const sf g = Sat((hgt - sf(5.0f)) * sf(F(0x3dcccccd)));
    const sf low = (one - g) * sf(0.25f) + one;
    lo = s.s(0x168);
    const sf b = crt_powf(float(one - RampS(elev, lo, s.s(0x16c))), s.f(0x170));
    const sf sMax = low * s.s(0x178), aMax = low * s.s(0x180);
    const sf spd = (s.s(0x174) - sMax) * b + sMax;
    const sf acc = (s.s(0x17c) - aMax) * b + aMax;
    const sf sm = PitchStick(ap, s.s(0x184), s.s(0x188));
    const sf tgt = sm * spd * lim;
    const sf a = acc * a35;
    const sf nv = MoveTowards(d.f(0x570), float(tgt), float((acc - a) * sm + a), float(h));
    const sf mv = fmin_sse(nv, tgt);
    d.setf(0x56c, 0.0f);
    d.setf(0x570, mv);
    step = -mv * h;
    hi = 85.0f;
  }

  const sf ne = step + elev;
  if (!(ne >= lo) && zero > d.s(0x574)) {
    step = elev >= lo ? elev - lo : zero;
  } else if (ne > hi) {
    step = elev > hi ? zero : hi - elev;
  }
  if (step > zero)
    step = fmin_sse(fmax_sse(d.s(0x660) - pitch, zero), step);
  else if (!(step >= zero))
    step = fmax_sse(fmin_sse(-d.s(0x660) - pitch, zero), step);

  const Vec3 axis = fabs_bits(d.s(0x54c)) > sf(F(0x3f7eb852)) ? d.v(0x784)
                                                               : Vec3{d.f(0x550), 0.0f, float(-d.s(0x548))};
  const Vec3 rv = Rotate(v, AxisAngle(axis, float(step * sf(F(0x3c8efa35)))));
  const sf L = Len(v);
  const sf e = L * sf(0.5f) * L;
  const sf dy = sf(rv.y) * h - h * sf(v.y);
  const sf e2 = e - fabs_bits(d.s(0x578)) * dy;
  const sf spd = sqrt_ss(fmax_sse(e2 + e2, zero));
  const sf q = (sf(rv.x) * sf(rv.x) + sf(rv.y) * sf(rv.y)) + sf(rv.z) * sf(rv.z);
  const sf k = spd / sqrt_ss(q);
  const bool tiny = q < sf(F(0x26901d7d));
  d.setv(0x530, {float(tiny ? spd : sf(rv.x) * k), float(tiny ? zero : k * sf(rv.y)), float(tiny ? zero : sf(rv.z) * k)});
  d.setv(0x548, Norm(d.v(0x530)));
}

void WingsImpact(WingsuitGlideLocal& d, const HeroWingsuitConfig& H, float dtf, bool contact, const Vec3& n) {
  const Vec3 v = d.v(0x530);
  if (contact) {
    const sf zero = 0.0f, dt = dtf, eps = F(0x26901d7d);
    const sf n0 = n.x, n1 = n.y, n2 = n.z, x = v.x, y = v.y, z = v.z;
    const sf nn = (n0 * n0 + n1 * n1) + n2 * n2;
    const sf dot = (n0 * x + n1 * y) + n2 * z;
    const sf k = eps < fabs_bits(nn) ? dot / nn : zero;
    const sf px = n0 * k, py = n1 * k, pz = n2 * k;
    const sf tx = x - px, ty = y - py, tz = z - pz;
    const sf Ln = Len({float(px), float(py), float(pz)});
    const sf pl = fmax_sse(Ln - Ln * H.s(0xa0) * dt, zero);
    const sf tl = fmax_sse(sf(Len({float(tx), float(ty), float(tz)})) - Ln * H.s(0xa4) * dt, zero);
    const sf q1 = (py * py + px * px) + pz * pz;
    const sf k1 = pl / sqrt_ss(q1);
    const sf q2 = (ty * ty + tx * tx) + tz * tz;
    const sf k2 = tl / sqrt_ss(q2);
    const bool t1 = q1 < eps, t2 = q2 < eps;
    d.setv(0x530, {float((t1 ? pl : px * k1) + (t2 ? tl : tx * k2)),
                   float((t1 ? zero : py * k1) + (t2 ? zero : ty * k2)),
                   float((t1 ? zero : k1 * pz) + (t2 ? zero : tz * k2))});
  }
  d.setv(0x548, Norm(d.v(0x530)));
}

void WingsStrafe(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float dtf) {
  const sf one = 1.0f, zero = 0.0f, dt = dtf;
  const sf stick = d.s(0x7dc);
  if (!(fabs_bits(stick) >= s.s(0x210))) {
    d.setf(0x564, 0.0f);
    d.setf(0x568, 0.0f);
    return;
  }
  const sf cur = d.s(0x568);
  if (fabs_bits(cur) > sf(F(0x3dcccccd)) && (zero <= cur ? one : -one) != (zero <= stick ? one : -one))
    d.set<uint64_t>(0x564, 0);
  const sf t = dt + d.s(0x564);
  d.setf(0x564, t);
  const sf amp = t >= s.s(0x1f8) ? (one - RampS(t, s.s(0x1f8), s.s(0x1fc))) * s.s(0x204)
                                  : (s.s(0x204) - s.s(0x200)) * RampS(t, zero, s.s(0x1f8)) + s.s(0x200);
  const Vec3 v = d.v(0x530);
  const sf k = RampS(LenXZ_MaxXZ(sf(v.x), sf(v.z)), s.s(0x208), s.s(0x20c));
  d.setf(0x568, stick * amp * k);
}

void WingsDiveMomentum(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float dt) {
  const sf a = RampS(sf(Len(d.v(0x530))), s.s(0x120), s.s(0x124));
  const sf b = RampS(sf(NegElev(d.v(0x548))) * sf(F(0x42652ee0)), s.s(0x128), s.s(0x12c));
  const sf ab = b * a;
  const bool on = ab >= sf(F(0x38d1b717));
  const sf rate = on ? ab / s.s(0x130) : sf(1.0f) / s.s(0x134);
  d.setf(0x5c0, MoveTowards(d.f(0x5c0), on ? 1.0f : 0.0f, float(rate), dt));
  d.setf(0x5c4, d.s(0x5c0) * s.s(0x138));
}

namespace {

// 0x3113e30 (cur, target, up, down, dt): moves toward target at `up` per second when moving away from zero
// (in the direction of the target's sign, the current value's sign when the target is 0) and `down` otherwise.
sf MoveTowardsUpDown(sf cur, sf tgt, sf up, sf down, sf dt) {
  const sf one = 1.0f, zero = 0.0f;
  const sf sc = zero <= cur ? one : -one;
  const sf st = zero < tgt ? one : tgt < zero ? -one : zero;
  const sf s = st == zero ? sc : st;
  const sf c = cur * s, t = tgt * s;
  const sf r = t > c ? fmin_sse(up * dt + c, t) : fmax_sse(c - down * dt, t);
  return r * s;
}

}  // namespace

void WingsLook(WingsuitGlideLocal& d, float dtf, WingsEnv& env) {
  const sf one = 1.0f, zero = 0.0f, five = 5.0f, ten = 10.0f, dt = dtf;
  const sf block = 38.0f, third = F(0x3eaaaaab), tenth = F(0x3dcccccd), mtenth = F(0xbdcccccd);
  auto G = [&](uint32_t i, uint32_t j) { return d.s(0x1c0 + (i * 7 + j) * 4); };
  bool blocked = false;
  sf R[7];
  for (uint32_t j = 0; j < 7; j++) {
    const sf a = G(0, j), b = G(1, j), c = G(2, j);
    blocked = blocked || !(a >= block) || !(b >= block) || !(c >= block);
    R[j] = ((b + (zero + a)) + c) * third;
  }
  sf s1 = zero, s2 = zero;
  for (uint32_t i = 0; i < 4; i++) {
    s1 = s1 + d.s(0x40c + i * 4);
    s2 = s2 + d.s(0x40c + (i + 4) * 4);
  }
  const sf k1 = F(0x3d124925), k2 = F(0x3edb6db8), k3 = F(0x3cea0ea1);
  const sf u1 = fmin_sse(fmax_sse(s1 * k1 - k2, zero), one);
  const sf l6 = five - u1 * five;
  const sf u2 = fmin_sse(fmax_sse(s2 * k1 - k2, zero), one);
  const sf l7 = five - u2 * five;
  sf p0 = 10.0f, p1 = 8.0f, p2 = 5.0f, q0 = 8.0f, q1 = 5.0f, q2 = 10.0f;
  if (blocked) {
    const sf sx = d.s(0x7dc);
    if (sx > tenth) {
      p0 = 5.0f;
      p1 = 4.0f;
      p2 = 2.5f;
    } else if (!(sx >= mtenth)) {
      q0 = 4.0f;
      q1 = 2.5f;
      q2 = 5.0f;
    }
  }
  const sf T[7] = {p0 + l6, p1 + l6, p2 + l6, zero, q1 + l7, q0 + l7, q2 + l7};
  sf W[7];
  for (uint32_t k = 0; k < 7; k++) {
    const sf v = fmin_sse(fmax_sse((R[k] - five) * k3, zero), one);
    W[k] = (ten - v * ten) + (T[k] + zero);
  }
  sf Fv[3];
  for (uint32_t i = 0; i < 3; i++) {
    const sf g0 = G(i, 0), g1 = G(i, 1), g2 = G(i, 2), g3 = G(i, 3), g4 = G(i, 4), g5 = G(i, 5), g6 = G(i, 6);
    Fv[i] = (((g6 + g5) + (g4 + g3)) + ((g1 + g2) + (g0 + zero))) * sf(F(0x3e124925));
  }
  sf e0 = five, e2 = five;
  if (blocked) {
    const sf sy = d.s(0x7e0);
    if (sy > tenth)
      e0 = 2.5f;
    else if (sy < mtenth)
      e2 = 2.5f;
  }
  auto clear = [&](sf f) { return ten - fmin_sse(fmax_sse((f - five) * k3, zero), one) * ten; };
  const sf B[3] = {clear(Fv[0]) + (zero + e0), zero + clear(Fv[1]), clear(Fv[2]) + (e2 + zero)};
  const sf X3[3] = {zero, ten, 20.0f};
  const sf X7[7] = {zero, ten, 20.0f, 30.0f, 40.0f, 50.0f, 60.0f};
  const sf slopeP = FitSlope(X3, B, 3, 3, 0);
  const sf slopeY = FitSlope(X7, W, 7, 7, 0);
  const sf lo = F(0x3c8efa35), hi = F(0x3eb2b8c2);
  const sf aY = crt_atanf(float(slopeY));
  const sf sgY = zero < aY ? one : -one;
  const sf mY = RampS(fabs_bits(aY), lo, hi) * ten * sgY;
  const sf sx = d.s(0x7dc);
  const sf qY = !(mY >= zero) ? (sx - sf(F(0x3c23d70a))) * sf(F(0x403c3c3c))
                              : (sx - sf(F(0xbc23d70a))) * sf(F(0xc03c3c3c));
  sf yaw = (one - fmin_sse(fmax_sse(qY, zero), one)) * mY;
  const sf aP = crt_atanf(float(slopeP));
  const sf sgP = zero < aP ? one : -one;
  const sf mP = RampS(fabs_bits(aP), lo, hi) * ten * sgP;
  const sf sy = d.s(0x7e0);
  const sf qP = !(mP >= zero) ? (sy - sf(F(0xbeb33333))) * sf(F(0xc0d55555))
                              : (sy - sf(F(0x3eb33333))) * sf(F(0x40d55555));
  sf pitch = (one - fmin_sse(fmax_sse(qP, zero), one)) * mP;
  sf len = zero;
  {
    const sf m = fmax_sse(fmax_sse(fabs_bits(pitch), zero), fabs_bits(yaw));
    if (m > zero) {
      const sf r = one / m;
      const sf ps = r * pitch, ys = r * yaw;
      const sf L = sqrt_ss(ps * ps + ys * ys);
      const sf inv = one / L;
      yaw = inv * ys;
      pitch = inv * ps;
      len = L * m;
    }
  }
  const sf mag = fmin_sse(fmax_sse(sf(env.TimeInState()) - one, zero), one) * len;
  const sf fwd = zero * mag;
  d.setf(0x5b0, MoveTowardsUpDown(d.s(0x5b0), yaw * mag, five, ten, dt));
  d.setf(0x5b4, MoveTowardsUpDown(d.s(0x5b4), pitch * mag, five, ten, dt));
  const Mat3 b = BasisFromDir(d.v(0x548), {0.0f, 1.0f, 0.0f});
  const sf ox = d.s(0x5b0), oy = d.s(0x5b4);
  const sf offx = (oy * sf(b.r[1].x) + ox * sf(b.r[0].x)) + fwd * sf(b.r[2].x);
  const sf offy = (oy * sf(b.r[1].y) + ox * sf(b.r[0].y)) + fwd * sf(b.r[2].y);
  const sf offz = (oy * sf(b.r[1].z) + ox * sf(b.r[0].z)) + fwd * sf(b.r[2].z);
  d.set<uint32_t>(0x5bc, (ox > one || !(ox >= -one)) ? 0x10000 : 0);
  sf held;
  if (!(offy < zero || offy > zero)) {
    d.setf(0x5b8, 0.0f);
    held = zero;
  } else {
    held = dt + d.s(0x5b8);
    d.setf(0x5b8, held);
  }
  const sf k = fmin_sse(fmax_sse(sf(2.0f) - held, zero), one);
  d.setf(0x5a4, offx * dt);
  d.setf(0x5a8, k * offy * dt);
  d.setf(0x5ac, offz * dt);
}

void WingsInput(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float dtf, WingsFrameEnv& env) {
  const sf one = 1.0f, zero = 0.0f, dt = dtf, eps = F(0x38d1b717), dz = F(0x3dcccccd);
  d.setf(0x7e0, env.Axis(0x73420c96, float(dz)));
  d.setf(0x7dc, env.Axis(0x4453c00, float(dz)));
  if (env.InputRampIn()) {
    const sf ty = fabs_bits(d.s(0x7e0)) > eps ? dt + d.s(0x7e8) : zero;
    const sf tx = fabs_bits(d.s(0x7dc)) > eps ? dt + d.s(0x7e4) : zero;
    const sf halfPi = F(0x3fc90fdb), five = 5.0f;
    d.setf(0x7e8, ty);
    const sf a = Sin(float((fmin_sse(ty * five, one) - one) * halfPi));
    d.setf(0x7e4, tx);
    const sf sy = a + one;
    const sf b = Sin(float((fmin_sse(tx * five, one) - one) * halfPi));
    d.setf(0x7dc, (b + one) * d.s(0x7dc));
    d.setf(0x7e0, sy * d.s(0x7e0));
  } else {
    d.set<uint64_t>(0x7e4, 0);
  }
  const sf x = d.s(0x7dc), y = d.s(0x7e0);
  d.setf(0x7d0, Atan2(float(x), float(y)));
  d.setf(0x7d4, fmin_sse(sqrt_ss(fmax_sse(x * x + y * y, zero)), one));
  d.setv(0x7c4, env.TmStickDir());
  d.setf(0x7d8, env.TmStickIdle());
  d.setf(0x7f0, d.s(0x7d8) >= eps ? zero : dt + d.s(0x7f0));
  const Mat4 m = env.ActorMatrix();
  std::memcpy(d.b + 0x784, &m, sizeof m);
  d.setf(0x7f8, env.TimeInPhase());
  uint8_t bit0;
  if (d.u8(0x831) & 1)
    bit0 = 1;
  else if (d.s(0x780) != zero)
    bit0 = 0;
  else
    bit0 = env.TmBit802_5() ? 0 : 1;
  d.set<uint8_t>(0x831, uint8_t((d.u8(0x831) & 0xfe) | bit0));
  if (!env.PitchInputNormal()) d.setf(0x7e0, -d.f(0x7e0));
  if (env.YawInputInverted()) d.setf(0x7dc, -d.f(0x7dc));
  if (one > d.s(0x7ec)) {
    const bool alt = d.u8(0x831) & 4;
    const sf lo = s.s(alt ? 0x150 : 0x148), hi = s.s(alt ? 0x154 : 0x14c);
    const sf t = RampS(fmax_sse(sf(env.TimeInState()) - d.s(0x598), zero), lo, hi);
    const sf h = d.s(0x7e0) * sf(-0.5f);
    d.setf(0x7e0, (d.s(0x7e0) - h) * t + h);
    d.setf(0x7ec, t);
  }
  d.setf(0x5a0, sf(F(0xb8d1b717)) > d.s(0x7e0) ? dt + d.s(0x5a0) : zero);
  Vec3 hit;
  if (env.FloorPoint(d.v(0x7b4), &hit)) {
    d.setv(0x7fc, hit);
    d.set<uint8_t>(0x830, d.u8(0x830) | 0x20);
  } else {
    d.set<uint8_t>(0x830, d.u8(0x830) & 0xdf);
  }
  if (env.DiveLocked() || (d.u8(0x831) & 2) || !(sf(env.TimeInState()) > sf(F(0x3e99999a))) || !env.DivePressed())
    return;
  d.set<uint8_t>(0x831, uint8_t((d.u8(0x831) & 0xfd) | (env.DivePressed() ? 2 : 0)));
}

void WingsUpdraftPush(WingsuitGlideLocal& d, float dt, WingsFrameEnv& env) {
  d.setf(0x690, sf(dt) + d.s(0x690));
  const bool was = d.u8(0x831) & 0x40;
  if (env.PushVolume()) __builtin_trap();
  const bool in = !(d.s(0x690) > d.s(0x68c));
  d.set<uint8_t>(0x831, uint8_t((d.u8(0x831) & 0xbf) | (in ? 0x40 : 0)));
  if (!in) {
    d.setf(0x684, 0.0f);
    d.setf(0x694, 1.0f);
    if (was) env.PostEvent(0xfe23525a);
  } else if (!was) {
    env.PostEvent(0x894ed693);
  }
}

void WingsViewBasis(WingsuitGlideLocal& d, WingsFrameEnv& env) {
  if (env.ViewVolume()) __builtin_trap();
  for (uint32_t o : {0x60cu, 0x630u}) {
    for (uint32_t i = 0; i < 9; i++) d.setf(o + 4 * i, i % 4 == 0 ? 1.0f : 0.0f);
  }
  d.set<uint8_t>(0x830, d.u8(0x830) & 0xf9);
  d.setf(0x654, 1000.0f);
  d.setf(0x658, 1001.0f);
  d.setf(0x65c, 1000.0f);
  d.setf(0x660, 1001.0f);
  d.set<uint64_t>(0x604, 0);
  d.setf(0x664, 1000.0f);
  d.setf(0x668, 1000.0f);
  d.setf(0x66c, 1000.0f);
  d.setf(0x670, 1.0f);
  d.setf(0x674, 1.0f);
}

void WingsSwingExit(WingsuitGlideLocal& d, float dtf, WingsFrameEnv& env) {
  const WingsSwingMomentumConfig& c = env.SwingMomentumConfig();
  auto C = [&](uint32_t off) { return c.s(off - 0xed8); };
  const sf one = 1.0f, dt = dtf;
  const sf L = Len(d.v(0x530));
  const sf pd = sf(NegElev(d.v(0x548))) * sf(F(0x42652ee0));
  const sf r1 = RampS(pd, C(0xed8), C(0xedc));
  const sf r2 = RampS(L, C(0xee0), C(0xee4));
  const sf k = r2 * r1;
  const sf base = k * C(0xee8);
  const sf b = (C(0xef0) - C(0xeec)) * k + C(0xeec);
  const sf r3 = RampS(L, C(0xf00), C(0xf04));
  const sf r4 = RampS(d.s(0x5a0), C(0xef8), C(0xefc));
  const sf a = (((one - r3) * r4) * C(0xf08) + base) * dt;
  const sf r5 = RampS(d.s(0x5f0), C(0xf0c), C(0xf10));
  const sf m3 = (C(0xf1c) - C(0xef4)) * r5 + C(0xef4);
  const sf m2 = (C(0xf18) - b) * r5 + b;
  const sf m1 = (dt * C(0xf14) - a) * r5 + a;
  env.FallMomentum(float(m1), float(m2), float(m3));
  if (r5 > sf(F(0x38d1b717))) env.FallMomentumBoost(float(r5 * C(0xf20) * dt), float(r5 * C(0xf24)), float(r5 * C(0xf28)));
}

void WingsRewards(WingsuitGlideLocal& d, float dtf, WingsFrameEnv& env) {
  const WingsRewardConfig& w = env.RewardConfig();
  const sf dt = dtf, eps = F(0x38d1b717);
  const sf t = RampS(sf(env.TimeInState()), w.s(0x0), w.s(0x4));
  const sf p = RampS(sf(NegElev(d.v(0x548))) * sf(F(0x42652ee0)), w.s(0x8), w.s(0xc));
  const sf a = ((w.s(0x14) - w.s(0x10)) * p + w.s(0x10)) * t;
  const sf b = ((w.s(0x1c) - w.s(0x18)) * p + w.s(0x18)) * t;
  if (a > eps) env.GlideReward(float(a * dt));
  if (b > eps) env.GlideMeter(float(-(b * dt)));
}


namespace {
constexpr uint32_t kColl = 0x140;

// Horizontal distance from the actor position (D7b4) to a hit, MaxZX scaled.
sf ProbeDistXZ(const WingsuitGlideLocal& d, const Vec3& hit) {
  const sf zero = 0.0f, one = 1.0f;
  const sf dx = sf(hit.x) - d.s(0x7b4), dz = sf(hit.z) - d.s(0x7bc);
  const sf m = fmax_sse(fabs_bits(dz), fabs_bits(dx));
  const sf inv = one / m;
  const sf zs = inv * dz, xs = inv * dx;
  const sf l = sqrt_ss(zs * zs + xs * xs) * m;
  return zero < m ? l : zero;
}
}  // namespace

void WingsIssueLookAhead(WingsuitGlideLocal& d, WingsProbeEnv& env) {
  const sf zero = 0.0f, one = 1.0f;
  sf hx = d.s(0x530), hz = d.s(0x538);
  {
    const sf m = fmax_sse(fabs_bits(hx), fmax_sse(fabs_bits(hz), zero));
    if (m > zero) {
      const sf inv = one / m;
      const sf zs = inv * hz, xs = inv * hx;
      const sf r = one / sqrt_ss(xs * xs + zs * zs);
      hz = zs * r;
      hx = xs * r;
    }
  }
  const Vec3 fwd = d.v(0x548);
  const sf nx = -hx;
  Vec3 side{float(hz), 0.0f, float(nx)};
  {
    const sf m = fmax_sse(fabs_bits(hz), fmax_sse(fabs_bits(nx), zero));
    if (m > zero) {
      const sf inv = one / m;
      const sf a = nx * inv, b = hz * inv;
      const sf r = one / sqrt_ss(b * b + a * a);
      side = {float(b * r), 0.0f, float(a * r)};
    }
  }
  const Vec3 up{0.0f, 1.0f, 0.0f};
  Vec3 row = Rotate(Rotate(fwd, AxisAngle(up, F(0x3e8efa35))), AxisAngle(side, F(0xbe32b8c2)));
  const Vec3 p = env.ActorPosition();
  const Vec3 o{p.x, float(one + sf(p.y)), p.z};
  d.setv(kColl + 0x3b8, o);
  const Quat stepYaw = AxisAngle(up, F(0xbdbea2f2)), stepPitch = AxisAngle(side, F(0x3e32b8c2));
  for (int i = 0; i < 3; i++) {
    Vec3 dir = row;
    for (int j = 0; j < 7; j++) {
      const int k = i * 7 + j;
      const sf R = d.s(kColl + 0x3c4);
      const Vec3 end{float(sf(dir.x) * R + sf(o.x)), float(sf(dir.y) * R + sf(o.y)), float(sf(dir.z) * R + sf(o.z))};
      d.set(kColl + 0x80 + k * 4, float(R));
      d.setv(kColl + 0xd4 + k * 12, end);
      d.setv(kColl + 0x1d0 + k * 12, Vec3{0.0f, 0.0f, 0.0f});
      d.set<uint32_t>(kColl + k * 4, env.IssueSweep(o, end, j == 3 ? F(0x3f266666) : F(0x3e4ccccd)));
      dir = Rotate(dir, stepYaw);
    }
    row = Rotate(row, stepPitch);
  }
  d.setv(kColl + 0x3ac, side);
  for (int k = 1; k <= 4; k++) {
    const sf f = float(k);
    const sf off = f + f;
    const Vec3 q{float(off * sf(fwd.x) + sf(o.x)), float(off * sf(fwd.y) + sf(o.y)), float(off * sf(fwd.z) + sf(o.z))};
    const sf R = d.s(kColl + 0x3c4);
    const sf sx = R * d.s(kColl + 0x3ac), sy = R * d.s(kColl + 0x3b0), sz = R * d.s(kColl + 0x3b4);
    const Vec3 right{float(sf(q.x) + sx), float(sy + sf(q.y)), float(sz + sf(q.z))};
    const Vec3 left{float(sf(q.x) - sx), float(sf(q.y) - sy), float(sf(q.z) - sz)};
    d.set<uint32_t>(kColl + 0x54 + (k - 1) * 4, env.IssueSweep(q, right, F(0x3e4ccccd)));
    d.set<uint32_t>(kColl + 0x64 + (k - 1) * 4, env.IssueSweep(q, left, F(0x3e4ccccd)));
  }
}

void WingsCollide(WingsuitGlideLocal& d, WingsFrameEnv& env) {
  // Coll_GetResult consumes the handle: it always leaves the invalid handle 0xffff in the slot.
  auto take = [&d](uint32_t o) {
    const uint32_t h = d.get<uint32_t>(o);
    d.set<uint32_t>(o, 0xffffu);
    return h;
  };
  Vec3 hit, n;
  for (int k = 0; k < 21; k++)
    if (env.ProbeResult(k, take(kColl + k * 4), &hit, &n)) {
      d.set(kColl + 0x80 + k * 4, float(ProbeDistXZ(d, hit)));
      d.setv(kColl + 0xd4 + k * 12, hit);
      d.setv(kColl + 0x1d0 + k * 12, n);
    }
  for (int k = 0; k < 4; k++)
    for (int s = 0; s < 2; s++) {
      const uint32_t dist = kColl + 0x2cc + s * 0x10 + k * 4, pos = kColl + 0x2ec + s * 0x30 + k * 12,
                     nrm = kColl + 0x34c + s * 0x30 + k * 12;
      d.set(dist, d.f(kColl + 0x3c4));
      d.setv(pos, Vec3{0.0f, 0.0f, 0.0f});
      d.setv(nrm, Vec3{0.0f, 0.0f, 0.0f});
      if (env.ProbeResult(21 + s * 4 + k, take(kColl + 0x54 + s * 0x10 + k * 4), &hit, &n)) {
        d.set(dist, float(ProbeDistXZ(d, hit)));
        d.setv(pos, hit);
        d.setv(nrm, n);
      }
    }
}

// 0x3676910 on this+0x700: state, previous state, flags, start time.
void StateClockSet(WingsuitGlideLocal& d, uint8_t state, WingsFrameEnv& env) {
  const float now = env.StateClockNow();
  if (d.u8(0x700) != state) d.set<uint8_t>(0x701, d.u8(0x700));
  d.set<uint8_t>(0x702, d.u8(0x702) | 1);
  d.set(0x704, now);
  d.set<uint8_t>(0x700, state);
}

// 0x143d2a0
const WingsFrameEnv::AnimClip* AnimRequest(WingsuitGlideLocal& d, uint32_t hash, float blend, WingsFrameEnv& env) {
  const WingsFrameEnv::AnimClip* c = env.AnimRequest(hash, blend);
  if (!c) return nullptr;
  d.set(0x7f8, float(sf(c->length) * sf(c->rate)));
  d.set(0x710, c->exit_phase < 0.0f ? F(0x7149f2ca) : c->exit_phase);
  d.set(0x820, c->range820);
  d.set<uint32_t>(0x70c, hash);
  if (c->vars) {
    d.set<uint32_t>(0x714, c->vars_id);
    d.set(0x718, c->vars_f);
    d.set(0x71c, 0.0f);
  } else {
    d.set<uint32_t>(0x714, 0xbf800000u);
  }
  return c;
}

// 0x143e450: roll anim right after a previous one.
bool AnimRollAgain(WingsuitGlideLocal& d, WingsFrameEnv& env) {
  if (!(sf(F(0x3d4ccccd)) > d.s(0x77c))) return false;
  AnimRequest(d, 0x238774ef, -1.0f, env);
  return true;
}

// 0x143e500
bool AnimDive(WingsuitGlideLocal& d, WingsFrameEnv& env) {
  if (!(sf(F(0x38d1b717)) > d.s(0x5f0))) return false;
  AnimRequest(d, 0xecdcf64e, -1.0f, env);
  StateClockSet(d, 8, env);
  return true;
}

// 0x143e550: push-volume anim.
bool AnimPush(WingsuitGlideLocal& d, WingsFrameEnv& env) {
  if (!(d.s(0x68c) > d.s(0x690))) return false;
  const WingsFrameEnv::AnimClip* c = AnimRequest(d, 0xbd1c2fc6, -1.0f, env);
  if (!c) return false;
  const sf zero = 0.0f;
  d.set(0x6a4, float(fmax_sse(sf(env.ClipRange(0x7adfbb7e)), zero)));
  const sf b = env.ClipRange(0x4a2d2047);
  d.set(0x6a8, d.s(0x6a4) >= zero ? float(b) : float(fmax_sse(sf(c->length) * sf(0.5f), d.s(0x6a4))));
  return true;
}

// 0x1438780
bool DodgeReady(WingsuitGlideLocal& d, WingsFrameEnv& env) {
  if (d.u8(0x830) & 1) return false;
  if (!(sf(F(0x38d1b717)) >= d.s(0x82c))) return false;
  return env.DodgeManagerFree();
}

// 0x143e020: barrel roll start.
bool AnimDodge(WingsuitGlideLocal& d, const WingsuitSetupConfig& S, WingsFrameEnv& env) {
  if (!env.TmCanDodge()) return false;
  if (sf(F(0x3e99999a)) > d.s(0x774)) return false;
  if (!env.ButtonPressed(0x5f911068, F(0x3e4ccccd))) return false;
  if (DodgeReady(d, env) && !(sf(F(0x3d4ccccd)) >= d.s(0x7d8))) {
    const sf dot = (d.s(0x7c8) * d.s(0x7a8) + d.s(0x7c4) * d.s(0x7a4)) + d.s(0x7cc) * d.s(0x7ac);
    if (!(dot >= sf(-0.75f))) return false;
  }
  const sf x = d.s(0x7dc);
  const bool right = x > sf(F(0x3c23d70a));
  const bool ahead = !(fabs_bits(x) >= sf(F(0x3e4ccccd)));
  d.set<uint32_t>(0x82c, 0x3ecccccdu);
  const uint32_t hash = ahead ? 0xbaa0f168 : right ? 0x8c30e62c : 0x763fdb4f;
  d.set<uint8_t>(0x770, ahead ? 3 : right ? 1 : 2);
  d.set(0x774, 0.0f);
  AnimRequest(d, hash, -1.0f, env);
  env.SetGraphSpeed(1.5f);
  env.PostEvent(0x1a0bbbd2);
  const Mat4 m = env.ActorMatrix();
  Vec3 dir{m.r[2].x, m.r[2].y, m.r[2].z};
  if (!ahead) {
    const Vec3 f = fabs_bits(d.s(0x54c)) > sf(F(0x3f7eb852)) ? d.v(0x784) : Norm({d.f(0x550), 0.0f, float(-d.s(0x548))});
    dir = right ? f : -f;
  }
  if (S.u8(0x264)) d.set(0x560, 0.0f);
  env.DodgeStart(dir);
  return true;
}

void WingsAnim(WingsuitGlideLocal& d, const HeroWingsuitConfig& H, const WingsuitSetupConfig& S, float dtf,
               WingsFrameEnv& env) {
  const sf eps = F(0x38d1b717), one = 1.0f, dt = dtf;
  d.set<uint64_t>(0x764, 0);
  d.set<uint32_t>(0x76c, 0);
  d.set(0x774, float(dt + d.s(0x774)));
  const sf ph = env.AnimGraphPhase();
  const int8_t state = int8_t(d.u8(0x700));
  auto toIdle = [&] {
    AnimRequest(d, 0x8cf29450, -1.0f, env);
    StateClockSet(d, 1, env);
  };
  auto toDiveIn = [&] {
    AnimRequest(d, 0xe484d370, -1.0f, env);
    StateClockSet(d, 6, env);
  };
  auto toDive = [&] {
    AnimRequest(d, 0x8643e3ab, -1.0f, env);
    StateClockSet(d, 7, env);
  };
  // States 0 and 8 after the roll checks (0x143e706).
  auto settle = [&](bool done, bool idle) {
    if (done && !(eps >= d.s(0x5f0))) toDiveIn();
    else if (idle) toIdle();
  };
  auto doneAt = [&](bool* idle) {
    *idle = true;
    if (env.GraphPending()) {
      *idle = env.GraphBlending();
      return *idle || ph >= d.s(0x710);
    }
    return true;
  };
  if (uint8_t(state) <= 8) switch (state) {
    case 0: {
      bool idle;
      const bool done = doneAt(&idle);
      if (AnimDodge(d, S, env)) StateClockSet(d, 2, env);
      else if (AnimPush(d, env)) StateClockSet(d, 5, env);
      else settle(done, idle);
      break;
    }
    case 1: {
      if (AnimRollAgain(d, env)) StateClockSet(d, 4, env);
      else if (AnimDodge(d, S, env)) StateClockSet(d, 2, env);
      else if (AnimPush(d, env)) StateClockSet(d, 5, env);
      else {
        bool climb = false;
        if (sf(F(0xbe99999a)) >= d.s(0x574) && sf(env.TimeInState()) >= one) {
          const sf vy = d.s(0x534);
          if (vy > H.s(0x90)) d.set<uint8_t>(0x830, d.u8(0x830) | 0x10);
          climb = (d.u8(0x830) & 0x10) && !(vy > H.s(0x94));
        } else {
          d.set<uint8_t>(0x830, d.u8(0x830) & 0xef);
        }
        if (climb) {
          d.set<uint8_t>(0x830, d.u8(0x830) & 0xef);
          if (AnimRequest(d, 0xef0d1a69, -1.0f, env)) {
            const float r = env.ClipRange(0x3889fb34);
            d.set(0x778, r < 0.0f ? F(0x7149f2ca) : r);
          }
          StateClockSet(d, 3, env);
        } else if (!(eps >= d.s(0x5f0))) {
          toDiveIn();
        }
      }
      break;
    }
    case 2: {
      const bool nearEnd = env.GraphNearEnd(F(0x3dcccccd));
      const bool done = nearEnd || ph >= d.s(0x710);
      if (AnimRollAgain(d, env)) StateClockSet(d, 4, env);
      else if (done && !(eps >= d.s(0x5f0))) toDive();
      else if (nearEnd) toIdle();
      else {
        const sf ls = RampS(d.s(0x774), S.s(0x25c), S.s(0x260));
        const sf mag = (one - ls) * S.s(0x258);
        const Vec3 side = Norm({d.f(0x538), 0.0f, float(-d.s(0x530))});
        Vec3 v{0.0f, 0.0f, 0.0f};
        if (d.u8(0x770) == 1) v = side;
        else if (d.u8(0x770) == 2) v = -side;
        d.set(0x764, float(sf(v.x) * mag * dt));
        d.set(0x768, float(sf(v.y) * mag * dt));
        d.set(0x76c, float(sf(v.z) * mag * dt));
      }
      if (d.u8(0x700) != 2) env.DodgeContinue();
      break;
    }
    case 3:
      if (AnimRollAgain(d, env)) StateClockSet(d, 4, env);
      else if (AnimDodge(d, S, env)) StateClockSet(d, 2, env);
      else if (AnimPush(d, env)) StateClockSet(d, 5, env);
      else if (!env.GraphPending() || env.GraphBlending()) toIdle();
      break;
    case 4:
      if (env.GraphPending() && !env.GraphBlending()) break;
      if (eps >= d.s(0x5f0)) toIdle();
      else toDive();
      break;
    case 5:
      if (AnimRollAgain(d, env)) StateClockSet(d, 4, env);
      else if (AnimDodge(d, S, env)) StateClockSet(d, 2, env);
      else if (!env.GraphPending() || env.GraphBlending()) toIdle();
      else {
        sf speed = one;
        const sf p = env.AnimGraphPhase();
        if (p >= d.s(0x6a4) && !(p > d.s(0x6a8)) && !env.AnimRateLocked()) {
          const sf r = (d.s(0x6a8) - p) / fmax_sse(d.s(0x68c) - d.s(0x690), sf(F(0x3a83126f)));
          speed = fmin_sse(fmax_sse(r, sf(F(0x3e99999a))), sf(F(0x3f99999a)));
        }
        env.SetGraphSpeed(float(speed));
      }
      break;
    case 6:
      if (AnimRollAgain(d, env)) StateClockSet(d, 4, env);
      else if (AnimDodge(d, S, env)) StateClockSet(d, 2, env);
      else if (AnimDive(d, env)) {
      } else if (!(env.GraphPending() && !env.GraphBlending())) toDive();
      break;
    case 7:
      if (AnimRollAgain(d, env)) StateClockSet(d, 4, env);
      else if (AnimDodge(d, S, env)) StateClockSet(d, 2, env);
      else AnimDive(d, env);
      break;
    case 8: {
      bool idle;
      const bool done = doneAt(&idle);
      if (AnimRollAgain(d, env)) StateClockSet(d, 4, env);
      else if (AnimDodge(d, S, env)) StateClockSet(d, 2, env);
      else settle(done, idle);
      break;
    }
  }
  d.set(0x77c, float(dt + d.s(0x77c)));
}

// 0x1438640: signed distance of the pose blend from its middle when the stick s pushes against it.
sf PoseCounter(sf s, sf x, sf lo, sf mid, sf hi) {
  const sf h = 0.5f, one = 1.0f, zero = 0.0f;
  const sf v = x >= mid ? (RampS(x, mid, hi) + one) * h : RampS(x, lo, mid) * h;
  const sf e = ((v - h) + v) - h;
  if (s > sf(F(0x3dcccccd))) return e >= zero ? zero : -e;
  if (!(s >= sf(F(0xbdcccccd))) && e > zero) return -e;
  return zero;
}

void WingsPose(WingsuitGlideLocal& d, float dtf, WingsFrameEnv& env) {
  const sf one = 1.0f, zero = 0.0f, h = 0.5f, eps = F(0x38d1b717), unset = F(0x7149f2ca);
  const sf a = d.s(0x560);
  const bool slow = !(fabs_bits(a) >= one);
  const sf yaw = Sat((a - sf(F(0xc2340000))) * sf(F(0x3c360b61)));
  if (d.s(0x720) == unset) d.set(0x720, float(yaw));
  d.set(0x720, SpringStep(float(d.s(0x720)), float(yaw), reinterpret_cast<float*>(d.b + 0x728),
                          slow ? F(0xbfc00000) : F(0xbfb5c28f), F(0xc1c00000), slow ? 1.0f : F(0x3fe66666), dtf));
  uint8_t f = d.u8(0x830);
  if (!(eps >= d.s(0x684)) && !(sf(F(0x3f333333)) >= d.s(0x67c))) {
    f |= 8;
    d.set<uint8_t>(0x830, f);
  } else if ((f & 8) && eps > d.s(0x54c)) {
    f &= 0xf7;
    d.set<uint8_t>(0x830, f);
  }
  Vec3 dir = d.v(0x548);
  if (f & 8) {
    const sf x = dir.x, z = dir.z;
    const sf m = fmax_sse(fmax_sse(fabs_bits(z), zero), fabs_bits(x));
    Vec3 flat{float(x), 0.0f, float(z)};
    if (m > zero) {
      const sf inv = one / m;
      const sf zs = inv * z, xs = inv * x;
      const sf r = one / sqrt_ss(zs * zs + xs * xs);
      flat = {float(r * xs), 0.0f, float(r * zs)};
    }
    const sf c = d.s(0x574);
    const sf t = c >= sf(F(0xb8d1b717)) ? zero : (fabs_bits(c) + one) * sf(F(0x3e4ccccd));
    dir = SlerpDir(flat, d.v(0x548), float(t));
  }
  {
    const sf x = dir.x, z = dir.z;
    const sf m = fmax_sse(fabs_bits(z), fabs_bits(x));
    const sf inv = one / m;
    const sf xs = inv * x, zs = z * inv;
    const sf l = sqrt_ss(zs * zs + xs * xs) * m;
    const sf ang = Atan2(dir.y, float(zero < m ? l : zero));
    const sf tgt = Sat(ang * sf(F(0xbea2f983)) - sf(F(0xbf000000)));
    if (!(d.s(0x72c) < unset || d.s(0x72c) > unset)) d.set(0x72c, float(fmax_sse(tgt, h)));
    const sf k = Sat((fmax_sse(sf(env.TimeInState()) - d.s(0x598), zero) - sf(F(0x3dcccccd))) * sf(4.0f));
    const sf kk = fmax_sse(k, sf(F(0x3d4ccccd)));
    d.set(0x72c, SpringStep(float(d.s(0x72c)), float(tgt), reinterpret_cast<float*>(d.b + 0x734), float(kk * sf(-25.0f)),
                            float(sf(-30.0f) / kk), float(k * sf(25.0f)), dtf));
  }
  if (sf(env.AnimGraphPhase()) >= d.s(0x714)) {
    const sf r = d.s(0x718) > eps ? one / d.s(0x718) : sf(1000.0f);
    d.set(0x71c, float(fmin_sse(r * sf(dtf) + d.s(0x71c), one)));
  }
  const sf g1 = PoseCounter(d.s(0x7e0), d.s(0x72c), sf(0.25f), sf(F(0x3f333333)), sf(F(0x3f59999a)));
  d.set(0x738, SpringStep(float(d.s(0x738)), float(g1), reinterpret_cast<float*>(d.b + 0x73c), F(0xbfaccccd), -15.0f,
                          50.0f, dtf));
  const sf g2 = PoseCounter(d.s(0x7dc), d.s(0x720), sf(F(0x3e99999a)), h, sf(F(0x3f333333)));
  d.set(0x740, SpringStep(float(d.s(0x740)), float(g2), reinterpret_cast<float*>(d.b + 0x744), -4.0f, -1.0f, 4.0f, dtf));
  const sf w = d.s(0x71c);
  d.set(0x724, float((d.s(0x720) - h) * w + h));
  d.set(0x730, float((d.s(0x72c) - h) * w + h));
  env.SetAnimParam(0x7f46ca87, float(w * d.s(0x738)));
  env.SetAnimParam(0x6339b085, float(w * d.s(0x740)));
  env.SetAnimParam(0xf8d44865, float(d.s(0x724)));
  env.SetAnimParam(0x9d1aea3d, float(d.s(0x730)));
}

void WingsIntensity(WingsuitGlideLocal& d, float dtf, WingsFrameEnv& env) {
  const sf one = 1.0f, zero = 0.0f, dt = dtf, eps = F(0x38d1b717);
  const Vec3 v = d.v(0x518);
  const sf ax = fabs_bits(v.x), ay = fabs_bits(v.y), az = fabs_bits(v.z);
  const sf m = fmax_sse(ax, fmax_sse(az, ay));
  const sf inv = one / m;
  const sf xs = inv * sf(v.x), ys = inv * sf(v.y), zs = inv * sf(v.z);
  const sf speed = zero < m ? sqrt_ss((xs * xs + ys * ys) + zs * zs) * m : zero;
  const sf pitch = NegElev(v);
  const sf r = Sat((speed - sf(20.0f)) * sf(F(0x3d4ccccd)));
  const sf p = Sat(pitch * sf(F(0x3ff47645)) - one);
  const sf target = p * r;
  d.set(0x74c, MoveTowards(float(d.s(0x74c)), float(target), target < d.s(0x74c) ? 0.5f : 2.0f, dtf));
  auto timer = [&](uint32_t off, sf level, uint32_t start, uint32_t stop) {
    const bool was = d.s(off) > eps;
    if (level > eps) {
      d.set(off, float(fmax_sse(d.s(off), zero) + dt));
      if (!was) env.PostEvent(start);
    } else {
      d.set(off, -1.0f);
      if (was) env.PostEvent(stop);
    }
  };
  timer(0x748, d.s(0x74c), 0x49e7c15e, 0xed583225);
  const sf a = Sat((fabs_bits(d.s(0x560)) - sf(25.0f)) * sf(F(0x3d23d70a)));
  const sf rate = a >= d.s(0x75c) ? (one - a) * sf(0.5f) + a : one;
  d.set(0x75c, MoveTowards(float(d.s(0x75c)), float(a), float(rate * sf(3.0f)), dtf));
  const sf s = Sat((d.s(0x75c) - sf(F(0x3eb33333))) * sf(F(0x3fc4ec4f))) * sf(F(0x3dcccccd));
  d.set(0x754, eps > d.s(0x758) ? float(p * d.s(0x74c)) : d.s(0x754));
  d.set(0x758, float(Sat((d.s(0x570) - sf(15.0f)) * sf(F(0x3d888889))) * d.s(0x754)));
  const sf sw = fmin_sse(d.s(0x758) + s, one);
  d.set(0x760, MoveTowards(float(d.s(0x760)), float(sw), sw < d.s(0x760) ? F(0x3ecccccd) : 1.5f, dtf));
  timer(0x750, d.s(0x760), 0x62229d5b, 0x9c5ea59f);
  const sf q = Sat((speed - sf(25.0f)) * sf(F(0x3d23d70a)));
  env.IntensityParams(float(sqrt_ss(d.s(0x760)) * d.s(0x760)), float(d.s(0x74c)), float(q * sf(F(0x3e199998)) + sf(F(0x3f59999a))),
                      float(sf(crt_powf(float(q), F(0x3f99999a))) * sf(F(0x3f333333)) + sf(F(0x3e99999a))));
}

void WingsWind(WingsuitGlideLocal& d, WingsFrameEnv& env) {
  d.set<uint64_t>(0x6ac, 0);
  if (env.WindActive()) __builtin_trap();
}

void WingsMove(WingsuitGlideLocal& d, float dtf, WingsFrameEnv& env) {
  const sf one = 1.0f, zero = 0.0f, half = 0.5f, dt = dtf;
  d.setv(0x518, env.Slipstream(d.v(0x518)));
  d.setv(0x530, env.Slipstream(d.v(0x530)));
  const Vec3 p = d.v(0x518), c = d.v(0x530);
  const sf px = p.x, py = p.y, pz = p.z;
  const sf mx = (px + sf(c.x)) * half, my = (py + sf(c.y)) * half, mz = (pz + sf(c.z)) * half;
  const sf py2 = py - dt * sf(10.0f);
  const sf t = (d.u8(0x831) & 8) ? one : fmin_sse(fmax_sse(sf(env.TimeInState()) * sf(F(0x40555555)), zero), one);
  const sf nx = (mx - px) * t + px, ny = (my - py2) * t + py2, nz = (mz - pz) * t + pz;
  if (!(t >= one)) {
    d.setv(0x530, {float(nx), float(ny), float(nz)});
    const sf m = fmax_sse(fmax_sse(fabs_bits(nz), fabs_bits(ny)), fabs_bits(nx));
    if (m > zero) {
      const sf r = one / m;
      const sf xs = r * nx, zs = r * nz, ys = r * ny;
      const sf inv = one / sqrt_ss((ys * ys + xs * xs) + zs * zs);
      d.setv(0x548, {float(inv * xs), float(inv * ys), float(inv * zs)});
    } else {
      d.setv(0x548, {float(nx), float(ny), float(nz)});
    }
  }
  Vec3 head;
  {
    const sf m = fmax_sse(fmax_sse(fabs_bits(nz), zero), fabs_bits(nx));
    if (m > zero) {
      const sf r = one / m;
      const sf zs = nz * r, xs = nx * r;
      const sf inv = one / sqrt_ss(zs * zs + xs * xs);
      head = {float(inv * xs), 0.0f, float(inv * zs)};
    } else {
      head = {float(nx), 0.0f, float(nz)};
    }
  }
  sf sa = -d.s(0x548), sb = d.s(0x550);
  {
    const sf m = fmax_sse(fmax_sse(fabs_bits(sa), zero), fabs_bits(sb));
    if (m > zero) {
      const sf r = one / m;
      const sf as = sa * r, bs = r * sb;
      const sf inv = one / sqrt_ss(as * as + bs * bs);
      sb = inv * bs;
      sa = inv * as;
    }
  }
  const sf st = d.s(0x568);
  sf dx = (((st * sb + nx) * dt + d.s(0x764)) + d.s(0x6f4)) + d.s(0x5a4);
  sf dy = ((ny * dt + d.s(0x768)) + d.s(0x6f8)) + d.s(0x5a8);
  sf dz = (((sa * st + nz) * dt + d.s(0x76c)) + d.s(0x6fc)) + d.s(0x5ac);
  if (!env.MoverDescends()) dy = fmax_sse(dy, zero);
  if (one > d.s(0x558)) {
    const Vec3 mv = env.MoverVelocity();
    const sf old = d.s(0x558);
    d.setf(0x558, MoveTowards(float(old), 1.0f, d.f(0x55c), dtf));
    const sf k = fmin_sse(fmax_sse((d.s(0x558) - old) / (one - old), zero), one);
    const sf mvx = mv.x, mvz = mv.z;
    const sf mxd = mvx * dt;
    dx = (dx - mxd) * k + mxd;
    const sf mzd = mvz * dt;
    dz = (dz - mzd) * k + mzd;
    Vec3 g;
    const sf m = fmax_sse(fmax_sse(fabs_bits(mvz), zero), fabs_bits(mvx));
    if (m > zero) {
      const sf r = one / m;
      const sf ys = r * zero, xs = mvx * r, zs = mvz * r;
      const sf inv = one / sqrt_ss((ys * ys + xs * xs) + zs * zs);
      g = {float(inv * xs), float(inv * ys), float(inv * zs)};
    } else {
      g = {float(mvx), 0.0f, float(mvz)};
    }
    head = Norm(SlerpDir(g, head, float(k)));
  }
  env.Move(env.Slipstream({float(dx), float(dy), float(dz)}), head);
}

namespace {

// 0x143f4b0 (tail of the update): smoothed camera heading +0x808 and its rate +0x814.
void CameraHeading(WingsuitGlideLocal& d, sf dt, WingsFrameEnv& env) {
  const sf one = 1.0f, zero = 0.0f, eps = F(0x38d1b717);
  uint8_t fl = d.u8(0x830);
  if (!(eps >= d.s(0x684))) {
    fl |= 0x80;
    d.b[0x830] = fl;
  } else if ((fl & 0x80) && eps > d.s(0x534)) {
    fl &= 0x7f;
    d.b[0x830] = fl;
  }
  const Vec3 v0 = d.v(0x530);
  const sf x = v0.x, z = v0.z, y = (fl & 0x80) ? zero : sf(v0.y);
  const sf s = Sat(fabs_bits(d.s(0x7dc)) * sf(F(0x3fb6db6e))) * sf(F(0x3f666666)) + sf(F(0x3dcccccd));
  sf cur = d.s(0x814);
  if (!(cur < sf(F(0x7149f2ca)) || cur > sf(F(0x7149f2ca)))) {
    d.setv(0x808, {float(x), float(y), float(z)});
    d.setf(0x814, s);
    cur = s;
  }
  const sf rate = MoveTowards(float(cur), float(s), s < cur ? 3.0f : 1.5f, float(dt));
  d.setf(0x814, rate);
  const Vec3 b = {float(x), float(y), float(z)};
  const sf L = Len(b);
  const Vec3 c = d.v(0x808);
  const sf q = (sf(c.x) * sf(c.x) + y * y) + sf(c.z) * sf(c.z);
  const sf k = L / sqrt_ss(q);
  const bool tiny = q < sf(F(0x26901d7d));
  const Vec3 a = {float(tiny ? L : sf(c.x) * k), float(tiny ? zero : k * y), float(tiny ? zero : sf(c.z) * k)};
  const sf ang = AngleBetweenUnnorm(a, b);
  sf t = one;
  if (!(ang < sf(F(0x3a83126f)))) t = Sat(fmin_sse(rate * sf(F(0x4016cbe4)) * dt, ang) / ang);
  const Vec3 r = Slerp(a, b, float(t));
  d.setv(0x808, r);
  env.CameraHeading(r);
}

}  // namespace

namespace {
// 0x143f3b0
void CameraEffectTimer(WingsuitGlideLocal& d, float dtf, WingsFrameEnv& env) {
  const sf zero = 0.0f, dt = dtf;
  if (!(d.s(0x81c) >= zero)) return;
  d.setf(0x81c, fmax_sse(d.s(0x81c) - dt, zero));
  if (d.s(0x81c) >= sf(F(0x38d1b717))) return;
  env.CameraEffectTimerDone(dtf);
  d.setf(0x81c, -1.0f);
}
}  // namespace

camera::CameraSettleDesc WingsLevelingSettle(const Mat4& camera) {
  const sf zero = 0.0f, one = 1.0f;
  const sf fx = camera.r[2].x, fz = camera.r[2].z;
  // Inlined (x, z) normalize; the raw components when both are 0.
  sf x = fx, z = fz;
  const sf m = fmax_sse(fmax_sse(fabs_bits(fz), zero), fabs_bits(fx));
  if (m > 0.0f) {
    const sf inv = one / m;
    const sf zs = inv * fz, xs = inv * fx;
    const sf k = one / sqrt_ss(zs * zs + xs * xs);
    x = k * xs;
    z = k * zs;
  }
  const Quat q = AxisAngle({camera.r[0].x, camera.r[0].y, camera.r[0].z}, F(0x3e0efa35));
  const Vec3 dir = Rotate({float(x), 0.0f, float(z)}, q);
  const Vec3 fwd{camera.r[2].x, camera.r[2].y, camera.r[2].z};
  const sf s = fmin_sse(fmax_sse(sf(AngleBetween(dir, fwd)) * sf(F(0x3f22f983)), sf(F(0x3dcccccd))), one);

  camera::CameraSettleDesc d{};
  d.dir = dir;
  d.acc = float(s * 1200.0f);
  d.dec = float(s * 225.0f);
  d.vmax = float(s * 400.0f);
  d.tolerance = 1.0f;
  d.yaw_off_max = d.pitch_off_max = d.off_rate = 0.0f;
  d.min_active = d.delay = d.timer = -1.0f;
  d.flags = 0xc;
  d.mode = 0;
  return d;
}

bool WingsDeployShake(const WingsuitGlideLocal& d, bool leveling, float* amplitude) {
  const sf zero = 0.0f, one = 1.0f;
  const sf lo = leveling ? -30.0f : -40.0f, hi = leveling ? -10.0f : -20.0f, vy = d.s(0x51c);
  if (vy > hi) return false;
  const sf t = fmin_sse(fmax_sse((vy - lo) / (hi - lo), zero), one);
  sf a = one - t;
  if (!leveling) a = a * sf(F(0x3f4ccccd));
  *amplitude = float(a);
  return true;
}

void WingsUpdate(WingsuitGlideLocal& d, const HeroWingsuitConfig& H, const WingsuitSetupConfig& s, float aero,
                 float dtf, WingsFrameEnv& env) {
  const sf one = 1.0f, zero = 0.0f, dt = dtf;
  WingsAeroDragScale(d, s, aero, env);
  if ((d.u8(0x830) & 0x40) && sf(env.TimeInState()) > sf(F(0x3e4ccccd))) {
    env.DeployLeveling();
    d.b[0x830] &= 0xbf;
  }
  CameraEffectTimer(d, dtf, env);

  const sf t = RampS(fmax_sse(sf(env.TimeInState()) - d.s(0x598), zero), zero, s.s(0x40));
  sf g = (s.s(0x3c) - s.s(0x38)) * t + s.s(0x38);
  if (d.u8(0x700) == 3 && d.s(0x778) > d.s(0x7f8)) g = s.s(0x44);
  d.setf(0x578, g);
  sf high = zero;
  if (env.HighAltitude()) {
    high = Sat((d.s(0x7b8) - sf(400.0f)) * sf(F(0x3c23d70a)));
    d.setf(0x578, d.s(0x578) - high * sf(20.0f));
  }
  d.setf(0x584, high);

  WingsCollide(d, env);
  WingsInput(d, s, float(dt), env);
  WingsUpdraftPush(d, float(dt), env);
  Vec3 n;
  const bool contact = env.MoverContact(&n);
  WingsImpact(d, H, float(dt), contact, n);
  WingsViewBasis(d, env);
  d.setv(0x518, d.v(0x530));
  d.setv(0x53c, d.v(0x548));
  if (d.s(0x780) > zero) {
    if (d.s(0x780) > dt || !(dt >= zero)) {
      d.setf(0x780, d.s(0x780) - dt);
    } else {
      d.setf(0x780, 0.0f);
      env.TransitionTimerDone();
    }
  }
  d.setf(0x82c, d.s(0x82c) > dt || !(dt >= zero) ? d.s(0x82c) - dt : zero);

  const sf h = dt * sf(0.25f);
  for (int i = 0; i < 4; i++) {
    d.setv(0x524, d.v(0x530));
    d.setf(0x588, h + d.s(0x588));
    d.setf(0x58c, h + d.s(0x58c));
    WingsDiveBoost(d, s, float(h), env);
    WingsDeployDrag(d, H, float(h));
    WingsAero(d, s, H, float(h), env);
    WingsUpdraft(d, env);
    WingsSteer(d, s, float(h), env);
    WingsPitch(d, s, float(h));
  }

  WingsLook(d, float(dt), env);
  WingsPose(d, float(dt), env);
  WingsStrafe(d, s, float(dt));
  WingsAnim(d, H, s, float(dt), env);
  WingsWind(d, env);
  WingsMove(d, float(dt), env);
  WingsSwingExit(d, float(dt), env);
  WingsRewards(d, float(dt), env);
  if (d.get<uint32_t>(0x818) == 0) d.set<uint32_t>(0x818, env.CreateGlideShake());
  env.GlideShake(d.get<uint32_t>(0x818),
                 float(Sat((sf(env.TimeInState()) - sf(F(0x3e99999a))) * sf(F(0x3fb6db6e)))));
  WingsIntensity(d, float(dt), env);
  WingsDiveMomentum(d, s, float(dt));
  const sf half = 0.5f, mone = -1.0f;
  const sf a = fmin_sse(fmax_sse(((d.s(0x724) - half) + d.s(0x724)) - half, mone), one);
  const sf b = fmin_sse(fmax_sse(((d.s(0x730) - half) + d.s(0x730)) - half, mone), one);
  env.AudioParams(float(a), float(b));
  CameraHeading(d, dt, env);
}

void WingsEnter(WingsuitGlideLocal& d, const WingsEnterData& a, const WingsuitSetupConfig& s, float aero,
                WingsFrameEnv& frame, WingsEnterEnv& env) {
  const sf one = 1.0f, zero = 0.0f;
  // 0x14367a0 -> 0x3678b70 StateDriverBase::OnEnter -> 0x3673ab0 State::OnEnter.
  d.b[0xe8] |= 4;
  d.b[0xe9] = a.u8(0x21);
  d.b[0x100] = a.u8(0x21);
  env.BaseEnterNotify();

  d.setv(0x518, a.v(0x28));
  d.setv(0x530, d.v(0x518));
  const Mat4 m = frame.ActorMatrix();
  std::memcpy(d.b + 0x784, &m, sizeof m);

  // 0x143cf00: 0x1442590 (view basis), then nothing more while +0x608 is 0.
  WingsViewBasis(d, frame);

  d.setf(0x59c, env.GameSetting(0x5b));
  d.setv(0x548, Norm(d.v(0x530)));
  d.setv(0x53c, d.v(0x548));
  d.set<uint32_t>(0x824, a.get<uint32_t>(0x3c));
  d.b[0x831] = (d.b[0x831] & 0x80) | (a.u8(0x41) & 1) << 2 | (a.u8(0x43) & 1) << 3;
  d.setf(0x598, (a.u8(0x43) & 1) ? F(0x3fc00000) : 0.0f);
  d.b[0x830] &= 0x06;
  d.setf(0x55c, a.f(0x38));
  d.setf(0x558, a.s(0x38) < sf(F(0x38d1b717)) ? one : zero);
  for (uint32_t o : {0x554u, 0x728u, 0x744u, 0x590u, 0x804u, 0x818u, 0x74cu, 0x5d8u, 0x5e8u, 0x678u, 0x76cu, 0x6fcu,
                     0x5e4u, 0x810u, 0x594u, 0x7f8u, 0x70cu, 0x584u, 0x684u})
    d.set<uint32_t>(o, 0);
  for (uint32_t o : {0x560u, 0x734u, 0x73cu, 0x7dcu, 0x7e4u, 0x7ecu, 0x570u, 0x588u, 0x568u, 0x7fcu, 0x754u, 0x75cu,
                     0x5a8u, 0x5c0u, 0x764u, 0x6f4u, 0x5dcu, 0x808u, 0x7d0u, 0x5a0u, 0x5b0u, 0x5b8u, 0x828u, 0x57cu,
                     0x698u, 0x5d0u})
    d.set<uint64_t>(o, 0);
  for (uint32_t o : {0x720u, 0x72cu, 0x67cu, 0x5ecu, 0x5c8u, 0x688u, 0x6a0u})
    d.set<uint64_t>(o, 0);
  d.setf(0x720, 0.5f);
  for (uint32_t o : {0x72cu, 0x778u, 0x710u, 0x690u, 0x6a8u, 0x814u}) d.setf(o, F(0x7149f2ca));
  for (uint32_t o : {0x67cu, 0x5ecu, 0x5c8u, 0x688u, 0x6a0u, 0x718u, 0x71cu}) d.setf(o, 1.0f);
  for (uint32_t o : {0x748u, 0x750u, 0x81cu, 0x714u}) d.setf(o, -1.0f);
  d.b[0x770] = 0;
  d.setf(0x774, 100.0f);
  d.setf(0x77c, 100.0f);
  d.setf(0x780, a.f(0x34));

  const bool inGlide = env.GraphInGlide();
  const float blend = (d.u8(0x831) & 8) ? 0.0f : 1.0f;
  if (!a.u8(0x42) && !inGlide && (env.ForceEnterAnim() || a.u8(0x40))) {
    StateClockSet(d, 0, frame);
    env.GraphReset();
    if (!a.u8(0x40)) {
      const uint32_t h = a.get<uint32_t>(0x24);
      if ((h && AnimRequest(d, h, blend, frame)) || AnimRequest(d, 0xe959fe1e, blend, frame))
        env.AnimRequestBool(0xcf48f8a7, true);
    }
  } else {
    StateClockSet(d, 1, frame);
    if (!inGlide) {
      env.GraphReset();
      AnimRequest(d, 0x8cf29450, blend, frame);
    } else {
      d.setf(0x738, env.AnimParam(0x7f46ca87));
      d.setf(0x740, env.AnimParam(0x6339b085));
      d.setf(0x720, env.AnimParam(0xf8d44865));
      d.setf(0x72c, env.AnimParam(0x9d1aea3d));
    }
  }

  // 0x146ca40 collider init (probe length 40).
  d.set<uint64_t>(kColl + 0x3b8, 0);
  d.set<uint32_t>(kColl + 0x3c0, 0);
  d.setf(kColl + 0x3c4, 40.0f);
  WingsAeroDragScale(d, s, aero, frame);
  WingsPose(d, 0.0f, frame);

  const uint32_t mode = env.SwingMode();
  env.SwingEnd();
  float ca, cb, rate;
  env.SwingCarry(&ca, &cb, &rate);
  d.setf(0x5c0, fmax_sse(fmax_sse(sf(ca), sf(cb)) - sf(2.0f), zero) / fmax_sse(sf(rate), one));

  if (!a.u8(0x41) && !(sf(mode == 2 ? -15.0f : -40.0f) > d.s(0x51c))) {
    if (!(d.u8(0x831) & 8)) {
      env.DeployCameraShake();
      d.b[0x830] &= 0xbf;
    }
  } else {
    env.FastEntryEffect(F(0x3eb33333));
    d.b[0x830] |= 0x40;
    d.setf(0x81c, F(0x3eb33333));
  }
  env.EnterNotify(d.u8(0x830) & 0x40);
}

void WingsStateEnter(WingsStateEnv& env) {
  env.MoverFlags(true);
  env.WingsMesh(true, F(0x3e99999a));  // 0.3
}

void WingsStateExit(WingsNext next, uint32_t zipKind, WingsStateEnv& env) {
  env.MoverFlags(false);
  float delay = next == WingsNext::Jump ? 0.25f : 0.0f;
  if (next == WingsNext::CombatChoreo) delay = F(0x3c23d70a);  // 0.01
  if (next == WingsNext::WebZip) {
    if (zipKind == 4) delay = 0.25f;
    env.ZipExitHide();
  }
  if (next != WingsNext::Wingsuit) env.WingsMesh(false, delay);
  if (!(delay >= F(0x38d1b717))) env.Timer308(F(0x3dcccccd));  // 1e-4, 0.1
}

bool WingsZipHide(bool intoSwingJump, WingsStateEnv& env) {
  env.WingsMesh(false, intoSwingJump ? 0.25f : 0.0f);
  return intoSwingJump;
}

void WingsSwingJumpHide(bool intoGlide, WingsStateEnv& env) { env.WingsMesh(false, intoGlide ? 0.25f : 0.0f); }

void WingsExit(WingsuitGlideLocal& d, WingsFrameEnv& frame, WingsExitEnv& env) {
  const sf eps = F(0x38d1b717);
  env.BaseExit();
  env.StopGlideShake(d.get<uint32_t>(0x818), 0.5f);
  CameraEffectTimer(d, 100.0f, frame);
  env.ExitNotify();
  if (d.u8(0x700) == 2) {
    frame.DodgeContinue();
    frame.SetGraphSpeed(F(0x3c23d70a));
  }
  env.SwingHandoff(d.f(0x828), d.u8(0x831) & 0x20);
  if (!(d.u8(0x831) & 0x10)) env.ConsumeButton(0x5f911068);
  if (!(eps >= d.s(0x750))) frame.PostEvent(0x9c5ea59f);
  if (!(eps >= d.s(0x748))) frame.PostEvent(0xed583225);
  // 0x1441a30(driver, 0, 1): updraft phase change, nothing while the phase +0x5d8 is 0 (no updraft volumes).
  if (d.get<uint32_t>(0x5d8) != 0) __builtin_trap();
  if (d.u8(0x831) & 0x40) frame.PostEvent(0xfe23525a);
}

namespace {
// 0x143d9d0: landing at the end of the glide.
bool GlideLand(WingsuitGlideLocal& d, WingsCheckEnv& env) {
  const sf zero = 0.0f, one = 1.0f;
  bool idle = false;
  if (env.LandingEnabled()) {
    const float t = float(d.s(0x5c0) * sf(5.0f));
    idle = env.LandingIdle(t, F(0x7149f2ca));
    env.LandingPredict(t, F(0x7149f2ca));
  }
  const sf vz = d.s(0x538), vx = d.s(0x530), az = fabs_bits(vz), ax = fabs_bits(vx);
  const sf m = fmax_sse(fmax_sse(az, zero), ax);
  Vec3 dir{float(vx), 0.0f, float(vz)};
  if (m > zero) {
    const sf inv = one / m, z = inv * vz, x = inv * vx;
    const sf r = one / sqrt_ss(z * z + x * x);
    dir = {float(r * x), 0.0f, float(r * z)};
  }
  const sf h = fmax_sse(az, ax), ih = one / h, nx = vx * ih, nz = vz * ih, vy = d.s(0x534);
  if (idle) return env.RequestLandIdle({float(vy), 50.0f, 0x1fc77309u, true, uint8_t(env.Tm1138820() + 1)});
  if (sf(F(0x3dcccccd)) > d.s(0x7d8))
    return env.RequestLandIdle({-1.0f, 50.0f, 0xe2b1d3adu, false, uint8_t(env.Tm1138820() + 1)});
  const sf hs = sqrt_ss(nx * nx + nz * nz) * h;
  const uint8_t f45 = uint8_t(env.Tm1138820() + 1);
  return env.RequestLand({100.0f, float(vy), zero < h ? float(hs) : 0.0f, 0xb, f45, dir, F(0x3eb33333), 0xe2b1d3adu});
}
}  // namespace

bool WingsCheckTransitions(WingsuitGlideLocal& d, WingsFrameEnv& frame, WingsCheckEnv& env) {
  const sf zero = 0.0f;
  const uint8_t anim = d.u8(0x700);
  const bool lock = !(zero >= d.s(0x780));
  bool hold = true;
  if (!lock && !frame.TmCanDodge()) {
    d.setf(0x554, sf(float(env.FrameDt())) + d.s(0x554));
    hold = false;
  } else {
    d.setf(0x554, 0.0f);
  }
  const bool quick = (env.AssistMode() ? sf(F(0x38d1b717)) : sf(0.25f)) > d.s(0x554);
  const bool f7c4 = !lock && env.TmF7c4Bit30();
  if (env.Tm7a0()) return true;
  if (d.u8(0x831) & 1) {
    if (anim != 4) {
      env.AssistMode();
      if (env.Swing()) {
        d.setf(0x828, sf(frame.TimeInState()) < sf(0.75f) ? F(0x3f4ccccd) : 0.5f);
        return true;
      }
      if (frame.DodgeManagerFree() && env.WingsuitStop()) return true;
    }
  }
  // 0x143d5e0: push volume at the handle +0x6b0 (none in Los Santos).
  if (frame.UpdraftHandleLive(d.get<uint32_t>(0x6b0))) __builtin_trap();
  if (anim != 4) {
    if (env.WebZipEarly(uint32_t(hold) << 15)) {
      d.b[0x831] |= 0x20;
      if (hold) env.Tm113a610();
      return true;
    }
    if (env.WebLineFire()) return true;
  }
  const bool rollEarly = d.u8(0x700) == 2 && !(sf(env.StateClockSince()) >= sf(F(0x3e4ccccd)));
  if (anim != 4 && env.SwingCorner(rollEarly ? 0xa9062fe5u : 0u)) {
    d.b[0x831] |= 0x10;
    return true;
  }
  if (sf(frame.TimeInPhase()) >= d.s(0x820) && anim != 4 && sf(frame.TimeInState()) >= sf(F(0x3d4ccccd))) {
    const sf m6e0 = env.MoverF6e0();
    if (m6e0 >= sf(4.0f) &&
        (d.s(0x534) >= sf(F(0xbdcccccd)) || m6e0 / fabs_bits(d.s(0x534)) >= sf(0.75f)) &&
        env.AirTrick(env.HeroGravity()))
      return true;
  }
  if (!hold && env.Jump()) return true;
  if (env.Drag()) return true;
  if (env.LedgeGrab()) return true;
  const bool assist = env.AssistMode();
  if (env.WallRun((uint32_t(assist) + 0x8000u) | d.get<uint32_t>(0x5bc), assist ? 1.0f : 0.0f)) return true;
  if (env.Swim()) return true;
  if (env.Pickup()) return true;
  if (env.WebYank()) return true;
  if (env.Tm668()) return true;
  if (env.PowerJump()) return true;
  if (env.VenomDash()) return true;
  if (env.Tm668()) return true;
  if (!frame.MoverDescends()) {
    const sf b8 = d.s(0x5b8);
    if ((!(sf(0.25f) >= d.s(0x5c0)) || !(b8 < zero || b8 > zero) || !(sf(F(0x3e4ccccd)) >= sf(env.MoverF6dc()))) &&
        GlideLand(d, env))
      return true;
  }
  if (anim == 4) return false;
  if (quick && !(d.u8(0x831) & 2) && !f7c4) return false;
  const uint32_t h = sf(8.0f) > sf(env.MoverF6e0()) ? 0x55e71c34u : 0x26a5e4ccu;
  const bool b1 = d.u8(0x831) & 2;
  if (!env.Fall(d.v(0x530), b1 ? 0u : h, b1 ? 0xb75a633du : 0u, b1)) return false;
  if (b1) env.Tm113a520();
  return true;
}

namespace {

using state::TmGet;
using state::TmSet;

float MoverF(const uint8_t* m, uint32_t o) {
  float v;
  std::memcpy(&v, m + o, 4);
  return v;
}

// 0x1048c50 on [[tm+0x658]+0x128]: entry k has flags bit 1 and state 0x1e or 0x25.
bool AbilityBusy(const uint8_t* tab, uint32_t k) {
  const uint8_t* e = tab + k * 0x34;
  if (!(e[0x14] & 2)) return false;
  uint32_t st;
  std::memcpy(&st, e, 4);
  return st == 0x1e || st == 0x25;
}

bool AbilitiesFree(WingsTransitionEnv& env) {
  const uint8_t* t = env.Abilities();
  const bool b13 = AbilityBusy(t, 0x13), be = AbilityBusy(t, 0xe), b6 = AbilityBusy(t, 6), b4 = AbilityBusy(t, 4),
             b7 = AbilityBusy(t, 7);
  return !b13 && !be && !b6 && !b4 && !b7;
}

// 0xf415c0 StickTurnDirection: the stick, bent away from reversing against the camera/travel blend.
Vec3 StickTurn(const Vec3& camFwd, const Vec3& velDir, const Vec3& stick, uint8_t* reversed) {
  using detail::fneg_bits;
  const Vec3 mid = SlerpDir(camFwd, velDir, Sat(AngleBetween(camFwd, velDir) * F(0x3ff47645) - 1.0f));
  const float ang = AngleBetween(stick, mid) * F(0x42652ee0);
  *reversed = 0;
  if (!(ang > 90.0f)) return stick;
  if (ang >= 135.0f) {
    const Vec3 neg = {fneg_bits(mid.x), fneg_bits(mid.y), fneg_bits(mid.z)};
    *reversed = 1;
    return SlerpDir(stick, neg, Sat((ang - 135.0f) * F(0x3cea0ea1)) * F(0x3f266666) + F(0x3eb33333));
  }
  const float d = (stick.x * mid.x + stick.y * mid.y) + stick.z * mid.z;
  return Norm({stick.x - d * mid.x, stick.y - d * mid.y, stick.z - d * mid.z});
}

}  // namespace

bool WingsDropoffNear(const dropoff::DropoffHunter& D, const Vec3& hero, float a, float b) {
  auto nonzero = [](float v) { return v < 0.0f || v > 0.0f; };
  for (int i = 0; i < dropoff::kMaxProbes; i++) {
    const sf dx = sf(D.issuedStart[i].x) - sf(hero.x), dz = sf(D.issuedStart[i].z) - sf(hero.z);
    const sf m = fmax_sse(fabs_bits(dz), fabs_bits(dx));
    const sf r = sf(1.0f) / m;
    const sf z = dz * r, x = dx * r;
    const sf dist = sf(0.0f) < m ? sqrt_ss(z * z + x * x) * m : sf(0.0f);
    if (dist > sf(a) || dist > sf(D.aheadDist)) return false;
    const Vec3& p = D.point[i];
    if (!nonzero(p.x) && !nonzero(p.y) && !nonzero(p.z)) return true;
    if (sf(hero.y) - sf(p.y) > sf(b)) return true;
  }
  return false;
}

bool WingsInputTest(const state::TransitionManager& tm, bool buffered, WingsTransitionEnv& env) {
  if (TmGet<uint32_t>(tm, 0xae0) != 0 && buffered) return true;
  const float win = F(0x3e4ccccd);
  bool press;
  if (env.GameSetting(0x5a) == 1) {
    press = env.InputMode() == 1 ? env.ButtonTap(0xa8f5e0e4, win) : env.ButtonPressed(0xa8f5e0e4, win);
  } else {
    const bool held = env.ButtonHeld(0xcd07a28);
    const bool glide = env.InputMode() == 1 ? env.ButtonTap(0xa8f5e0e4, win) : env.ButtonHeld(0xa8f5e0e4);
    press = held && glide;
  }
  if (TmGet<uint8_t>(tm, 0xb01)) return press && AbilitiesFree(env);
  if (!press) return false;
  bool ok = false;
  const int st = env.AirState();
  if (st != 0) {
    const uint8_t f801 = TmGet<uint8_t>(tm, 0x801);
    const float f7ec = TmGet<float>(tm, 0x7ec);
    if ((tm.f802 & 1) && F(0x41f00000) >= f7ec) {
      ok = false;
    } else if (st == 1) {
      if (!(tm.f802 & 2)) {
        const uint8_t* m = env.Mover();
        const float speed = MoverF(m, 0x6e0);
        const float height = m[0x278] ? MoverF(m, 0x444) : F(0x7149f2ca);
        const bool late = (f801 & 0x40) && !(F(0x41800000) >= f7ec);
        ok = fmin_sse(height, speed) > (late ? F(0x41c00000) : F(0x41400000));
      }
    } else {
      sf need = sf(F(0x3fa00000));
      if (!(f801 & 0x40)) {
        const float speed = MoverF(env.Mover(), 0x6e0);
        const sf k = env.NearGround(F(0x41000000), F(0x41000000))
                         ? sf(0.0f)
                         : sf(1.0f) - sf(Ramp(speed, F(0x40000000), F(0x41000000)));
        need = k * sf(F(0x3eb33333)) + sf(F(0x3ecccccd));
      }
      const float t = env.AirStateTime();
      const float v = env.AirStateAirTime();
      ok = t > F(0x3dcccccd) && sf(v) > need;
    }
  }
  if (env.PushVolume()) ok = true;
  if (env.UpdraftVolume()) return AbilitiesFree(env);
  return ok && AbilitiesFree(env);
}

void WingsDeployVelocity(const state::TransitionManager& tm, Vec3* vel, float* blend) {
  const sf vx = sf(tm.heroVel.x), vz = sf(tm.heroVel.z);
  sf cx = sf(TmGet<float>(tm, 0x740)), cz = sf(TmGet<float>(tm, 0x748));
  const sf ax = fabs_bits(vx), az = fabs_bits(vz);
  const sf m = fmax_sse(ax, az);
  sf hs;
  {
    const sf r = sf(1.0f) / m;
    const sf z = r * vz, x = r * vx;
    const sf l = sqrt_ss(z * z + x * x) * m;
    hs = sf(0.0f) < m ? l : sf(0.0f);
  }
  const sf cm = fmax_sse(fmax_sse(fabs_bits(cz), sf(0.0f)), fabs_bits(cx));
  if (cm > sf(0.0f)) {
    const sf r = sf(1.0f) / cm;
    const sf z = r * cz, x = r * cx;
    const sf il = sf(1.0f) / sqrt_ss(z * z + x * x);
    cx = il * x;
    cz = il * z;
  }
  const Vec3 cam = {float(cx), 0.0f, float(cz)};
  Vec3 dir;
  Vec3 stick = tm.swingDirScale;
  if (!(hs >= sf(F(0x3a83126f)))) {
    dir = cam;
  } else {
    const sf dm = fmax_sse(fmax_sse(az, sf(0.0f)), ax);
    if (dm > sf(0.0f)) {
      const sf r = sf(1.0f) / dm;
      const sf z = r * vz, x = r * vx;
      const sf il = sf(1.0f) / sqrt_ss(z * z + x * x);
      dir = {float(il * x), 0.0f, float(il * z)};
    } else {
      dir = {float(vx), 0.0f, float(vz)};
    }
    if (hs > sf(1.0f)) {
      const sf sx = sf(stick.x), sz = sf(stick.z);
      if (!(sz * vz + sx * vx >= sf(F(0x3f333333)))) {
        const sf d = sz * cz + sx * cx;
        if (!(d >= sf(0.0f))) {
          const sf q = cz * cz + cx * cx;
          const sf k = sf(F(0x26901d7d)) < fabs_bits(q) ? d / q : sf(0.0f);
          const sf k2 = k + k;
          stick.x = float(sx - k2 * cx);
          stick.z = float(sz - k2 * cz);
        }
      }
    }
  }
  uint8_t rev;
  const Vec3 out = StickTurn(cam, dir, stick, &rev);
  const sf t1 = Sat(sf(AngleBetween(cam, out)) * sf(F(0x4012ad5c)) - sf(F(0x3f4ccccc)));
  const sf t2 = Sat(sf(AngleBetween(cam, dir)) * sf(F(0x4012ad5c)) - sf(F(0x3f4ccccc)));
  const sf t = t2 * (sf(1.0f) - t1);
  const Vec3 r = SlerpDir(dir, out, float(t));
  const sf s = fmax_sse(hs, sf(0.5f));
  *vel = {float(s * sf(r.x)), float(s * sf(r.y) + sf(tm.heroVel.y)), float(s * sf(r.z))};
  *blend = t < sf(F(0x38d1b717)) ? 0.0f : 2.0f;
}

bool WingsTransition(state::TransitionManager& tm, uint32_t flags, const Vec3* vel, const float* arg, uint32_t anim,
                     WingsTransitionEnv& env) {
  const bool forced = arg && !(0.0f >= *arg);
  auto fail = [&tm] {
    TmSet<uint32_t>(tm, 0xae0, 0);
    TmSet<uint8_t>(tm, 0xae4, 0);
    return false;
  };
  if (!forced) {
    if ((TmGet<uint32_t>(tm, 0x7c4) >> 30) & 1) return fail();
    if (TmGet<uint8_t>(tm, 0xb1d)) return fail();
    if ((tm.f7ff & 4) && !(tm.f7ff & 8)) return fail();
  }
  const uint8_t b2 = (flags >> 2) & 1, b3 = (flags >> 3) & 1;
  const bool queued = TmGet<uint8_t>(tm, 0xae5) && !(flags & 0x10);
  if (!forced && !WingsInputTest(tm, (flags >> 1) & 1, env) && !queued) return fail();
  if (!(fabs_bits(MoverF(env.Mover(), 0x440)) >= F(0x3f400000)) && !forced) return fail();
  Vec3 v;
  float blend = 0.0f;
  if (vel) {
    v = *vel;
  } else {
    v = env.MoverVelocity();
    if (!b3) WingsDeployVelocity(tm, &v, &blend);
  }
  WingsEnterData a{};
  a.set<uint8_t>(4, 0x44);
  a.set<uint8_t>(0x23, (tm.f7d0 >> 28) & 1);
  uint32_t h = 0;
  if (flags & 0x20) h = 0xecdcf64e;
  if (anim) h = anim;
  a.set<uint32_t>(0x24, h);
  a.setv(0x28, v);
  a.setf(0x34, arg ? *arg : 0.0f);
  a.setf(0x38, blend);
  if (b2) a.setf(0x3c, env.SwingTracker3f8());
  a.set<uint8_t>(0x40, flags & 1);
  a.set<uint8_t>(0x41, b2);
  a.set<uint8_t>(0x42, b3);
  if (!env.RequestGlide(a)) return false;
  if (env.GameSetting(0x5a) == 1) {
    TmSet<uint8_t>(tm, 0xae6, 1);
    TmSet<uint32_t>(tm, 0xaec, 0x3f333333u);
  }
  env.ConsumeButton(0x5f911068);
  env.ConsumeButton(0xa8f5e0e4);
  return true;
}

}  // namespace msm2::abilities
