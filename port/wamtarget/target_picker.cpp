// HeroWAMTargetPicker target acquisition (docs/re/wam-targets.md). Each function names its RVA; operand orders
// follow the instructions (sf arithmetic, vmaxss / vminss as fmax_sse / fmin_sse with their NaN behaviour).
#include <stdexcept>
#include <string>

#include "msm2/wam_target.h"

namespace msm2::wamtarget {
namespace {

[[noreturn]] void NotPorted(const char* what) { throw std::runtime_error(std::string("wamtarget: not ported: ") + what); }

// 0x378800 / Driver_ActorPosition 0x29ba760: [a]+0x30, the static (-1048576, -1048576, -1048576) without a transform.
Vec3 PositionOf(Actor a, World& w) {
  const Transform* t = w.TransformOf(a);
  if (!t) return {-1048576.0f, -1048576.0f, -1048576.0f};
  return {t->m.r[3].x, t->m.r[3].y, t->m.r[3].z};
}

// HeroMeleeRangeData copy 0x1f47470 into a filter range, then the no-input rule of every selection function.
void SetRange(Filter& f, const Range& r, const Picker& p) {
  f.ranges[0] = r;
  if (!(p.flags & 1) && r.ignoreSnapNoInput) {
    f.ranges[0].snapMin = 180.0f;
    f.ranges[0].snapMax = 180.0f;
  }
}

// The filter ctor 0xfacd70: one default range, lead 0.4, no candidates.
Filter NewFilter() {
  Filter f{};
  f.leadTime = FloatFromBits(0x3ecccccd);
  f.rangeCount = 1;
  f.key = -1;
  return f;
}

// 0xfb5080: the next ring slot, its generation advanced (28 bits, never 0), emptied.
Slot& OpenSlot(Picker& p) {
  Slot& s = p.slots[p.ring];
  uint32_t g = (s.gen + 1) & 0x0fffffffu;
  if (g == 0) g = 1;
  s.gen = g;
  p.resultId = g << 4 | p.ring;
  s.count = 0;
  s.best = 0x20;
  s.bestScore = -1.0f;
  p.ring = (p.ring + 1) & 0xf;
  return s;
}

// 0xfb55c0: WAMTargetOnGround's vf 0x50; else not on the ground when MoverStandard +0x6dc <= 0; else the WAMTarget
// kOnGround bit; else on the ground.
bool OnGround(const TargetInfo& t) {
  if (t.hasOnGround) return t.onGround;
  if (t.hasMover && t.moverGround <= 0.0f) return false;
  if (t.hasWamTarget) return (t.wamFlags >> 13) & 1;
  return true;
}

// 0xfdd860 / the default of 0xfdde70: the prius DefaultNearGroundHeight, [0x99c9b40] 1.0 when negative.
float NearGroundHeight(const TargetInfo& t) { return t.nearGroundHeight < 0.0f ? 1.0f : t.nearGroundHeight; }

}  // namespace

// 0xfb5510(a, x) with 0xfdde70: near the ground within x (x < 0: the near-ground height).
bool NearGround(Actor a, const TargetInfo& t, float x, World& w) {
  if (t.hasWamTarget) {
    if (x < 0.0f) x = NearGroundHeight(t);
    if (t.hasGroundProvider) return w.GroundProvider(a, x);
    return t.hasWtMover && t.wtMoverHeight <= x;
  }
  if (t.hasMover) return t.moverHeight <= 1.0f;
  return true;
}

namespace {

// 0xfb51d0: whether a candidate may be picked.
bool Valid(const Picker& p, const Filter& f, Actor a, bool awareness, World& w) {
  if (!a) return true;
  if (w.HandleOf(a) == p.excluded) return false;
  TargetInfo t{};
  w.Info(a, &t);
  if (t.hasHealth && (t.dead || ((t.healthFlags >> 1) & 1))) return false;
  if (t.hasTargetData && t.targetable == 0) return false;
  if (t.hasExclude && !((t.excludeFinishers && (f.flags & 0x40)) || (t.excludeCounters && (f.flags & 0x400))))
    return false;
  if (awareness && t.hasAwareness && !w.Visible(a)) return false;
  if ((f.flags & 1) && !OnGround(t)) {
    if (!(f.flags & 0x200)) return false;
    if (!NearGround(a, t, -1.0f, w)) return false;
  }
  if (f.flags & 2) {
    // An active knock-up (BotStateKnockUpCommunicator +0x5c) passes with flag 0x80.
    if (!((f.flags & 0x80) && t.hasKnockUp && t.knockUpActive) && OnGround(t)) {
      if (!(f.flags & 0x800)) return false;
      if (!t.hasWamTarget) return false;
      if (!((t.wamFlags >> 26) & 1)) return false;
    }
  }
  if ((f.flags & 0x40) && w.HasUser()) {
    const uint32_t level = w.FinisherLevel();
    if (!t.hasFinisherTracker) return false;
    return w.FinisherAllowed(a, level);
  }
  return true;
}

// The hero transform's row r scaled by k = 1/length (length at +0x70 + 4r; k = 0 unless the length is > 0, NaN
// included: vcomiss / jbe); `none` without a transform.
Vec3 HeroRow(World& w, int r, Vec3 none) {
  const Transform* t = w.TransformOf(w.Hero());
  if (!t) return none;
  const float len = r == 1 ? t->scale.y : t->scale.z;
  const sf k = 0.0f < len ? sf(1.0f) / len : sf(0.0f);
  return {float(k * t->m.r[r].x), float(k * t->m.r[r].y), float(k * t->m.r[r].z)};
}

// vucomiss 0, x / jne: x counts as non-zero only when ordered and != 0 (a NaN component is a zero).
bool NonZero(float x) { return x < 0.0f || x > 0.0f; }
bool NonZero(const Vec3& v) { return NonZero(v.x) || NonZero(v.y) || NonZero(v.z); }

// 0xfb57e0: scores candidate c along d into out; false when it is out of range or angle.
bool Score(const Filter& f, Entry& out, const Cand& c, const Vec3& d, bool hasInput, const MeleeConfig& cfg,
           World& w) {
  const Actor a = c.actor;
  if (!a) return false;
  TargetInfo t{};
  w.Info(a, &t);
  const Range& R = f.ranges[c.rangeIndex];
  const Vec3 up = HeroRow(w, 1, {0.0f, 1.0f, 0.0f});
  const sf ux = up.x, uy = up.y, uz = up.z;
  Vec3 P = c.point;
  Vec3 T = PositionOf(a, w);
  bool scoreOn = true, useVel = true;
  if ((f.flags & 0x80) && t.hasKnockUp && t.knockUpActive) {
    P = T = t.knockUpPoint;
    useVel = false;
  }
  sf az = sf(P.z) - f.origin.z, ay = sf(P.y) - f.origin.y, ax = sf(P.x) - f.origin.x;
  sf bz = sf(T.z) - f.evalOrigin.z, by = sf(T.y) - f.evalOrigin.y, bx = sf(T.x) - f.evalOrigin.x;
  sf h = (ax * ux + ay * uy) + az * uz;
  const sf bd = sf(w.BoundsCenterY(a)) - w.BoundsCenterY(w.Hero());
  az = az - h * uz;
  ay = ay - h * uy;
  ax = ax - h * ux;
  const sf hb = (ux * bx + uy * by) + uz * bz;
  bz = bz - hb * uz;
  by = by - hb * uy;
  bx = bx - hb * ux;
  // The direction to the point (ua) and its distance, robust normalize m = max(max(|z|,|y|),|x|).
  sf dist = 0.0f;
  {
    const sf m = fmax_sse(fmax_sse(fabs_bits(az), fabs_bits(ay)), fabs_bits(ax));
    if (sf(0.0f) < m) {
      sf s = sf(1.0f) / m;
      az = s * az;
      ay = s * ay;
      const sf x = s * ax;
      const sf l = sqrt_ss((x * x + ay * ay) + az * az);
      dist = m * l;
      s = sf(1.0f) / l;
      az = s * az;
      ay = s * ay;
      ax = s * x;
    }
  }
  sf tt;
  {
    const sf e = fmax_sse(sf(R.maxXZ), sf(4.0f)) - sf(2.0f);
    if (!(fabs_bits(e) > sf(0.0001f)))
      tt = sf(2.0f) <= dist ? (sf(2.0f) < dist ? sf(1.0f) : sf(0.5f)) : sf(0.0f);
    else
      tt = fmin_sse(fmax_sse((dist - sf(2.0f)) / e, sf(0.0f)), sf(1.0f));
  }
  {
    const sf m = fmax_sse(fabs_bits(bx), fmax_sse(fabs_bits(bz), fabs_bits(by)));
    if (sf(0.0f) < m) {
      sf s = sf(1.0f) / m;
      bz = s * bz;
      by = s * by;
      bx = bx * s;
      const sf l = sqrt_ss((bx * bx + by * by) + bz * bz);
      s = sf(1.0f) / l;
      bz = s * bz;
      by = s * by;
      bx = s * bx;
    }
  }
  sf ang = 0.0f;
  if (NonZero(d) && NonZero(Vec3{float(bx), float(by), float(bz)}))
    ang = AngleBetween(d, Vec3{float(bx), float(by), float(bz)});
  if (!hasInput && f.aimActor == a) {
    ang = 0.0f;
    dist = 0.0f;
    scoreOn = false;
  }
  sf vxz = 0.0f, vy = 0.0f;
  if (useVel && (f.flags & 0x38)) {
    if (t.hasMoverManager) {
      Vec3 u{};
      const sf speed = w.Velocity(a, &u);
      const sf rx = ((sf(u.y) * ay + sf(u.x) * ax) + sf(u.z) * az) * speed * f.leadTime;
      if (f.flags & 8) {
        if (sf(0.0f) < rx)
          vxz = fmax_sse(rx - sf(2.0f), sf(0.0f));
        else
          vxz = fmin_sse(fmax_sse(rx, sf(-2.0f)), sf(0.0f));
      }
      const sf ry = ((sf(u.x) * ux + sf(u.y) * uy) + sf(u.z) * uz) * speed * f.leadTime;
      vy = ry;
      if ((f.flags & 0x10) || sf(0.0f) <= ry) {
        if (!(f.flags & 0x20)) vy = fmin_sse(ry, sf(0.0f));
      } else {
        vy = 0.0f;
      }
    }
  }
  sf xz = R.maxXZ;
  const sf bot = R.maxBottom;
  sf top = R.maxTop;
  if ((f.flags & 0x200) && t.hasWamTarget) top = fmax_sse(sf(NearGroundHeight(t)), top);
  if ((f.flags & 0x2000) && w.HandleOf(a) == w.MeleeTarget()) xz = fmax_sse(xz * sf(0.5f), xz - sf(3.0f));
  const sf de = vxz + dist;
  const sf hh = vy + h;
  // In range: above the bottom (vcomiss / jbe) and not at or over the top (jb, NaN passes), else the ground reach
  // test when the filter has it.
  const bool band = (hh > bot && !(hh >= top)) || (bd > bot && !(bd >= top));
  const bool heightOk = band || (f.reachTest && ReachTest(f, a, w));
  const bool ok = heightOk && !(de >= xz);
  const sf snap = sf(0.017453292f) * (((sf(R.snapMax) - R.snapMin) * tt + R.snapMin));
  const bool angleOk = !(ang > snap) || !(dist > sf(R.ignoreAngle));
  if (!ok || (f.fallbackActor != a && !angleOk)) return false;
  sf mulD = 1.0f, mulA = 1.0f, addD = 0.0f, addA = 0.0f;
  if (!(f.flags & 0x100) || f.suggested != a) {
    if (scoreOn) {
      // A filter key with a WAMTarget: below 0.95 of HeroRangedTargetProcessor's value, the WAMTarget's bias block of
      // the key (0xfdd820: keys 0..2) replaces the scale and adds.
      bool block = false;
      // (MSM2 asks the processor for any nonzero key; its answer only matters for keys 0..2.)
      if (uint32_t(f.key) <= 2 && f.key != 0 && t.hasWamTarget && !(sf(w.RangedValue(w.HandleOf(a))) >= sf(0.95f))) {
        const float* b = t.bias[f.key];
        mulD = b[2];
        addD = b[0];
        mulA = b[3];
        addA = sf(b[1]) * sf(0.017453292f);
        block = true;
      }
      if (!block && (!t.hasTargetData || (t.targetTypes & 3) == 0)) {
        mulD = mulD * sf(1.333f);
        mulA = mulA * sf(1.333f);
      }
    }
  } else {
    ang = 0.0f;
    dist = 0.0f;
    h = 0.0f;
  }
  const sf dS = fmax_sse(mulD * dist + addD, sf(0.0f));
  sf dX = dS - dist;
  const sf aS = fmax_sse(mulA * ang + addA, sf(0.0f));
  sf aX = aS - ang;
  sf k;
  {
    const sf near = cfg.distNear;
    const sf den = sf(cfg.distFar) - near;
    if (!(fabs_bits(den) > sf(0.0001f)))
      k = near <= dS ? (near < dS ? sf(1.0f) : sf(0.5f)) : sf(0.0f);
    else
      k = fmin_sse(fmax_sse((dS - near) / den, sf(0.0f)), sf(1.0f));
  }
  const sf inner = ((sf(0.1f) + cfg.innerFar) - cfg.innerNear) * k + cfg.innerNear;
  sf wgt = 1.0f;
  if (hasInput) {
    const sf outer = ((sf(0.1f) + cfg.outerFar) - cfg.outerNear) * k + cfg.outerNear;
    wgt = Ramp(float(aS * sf(57.295776f)), float(outer), float(inner));
  }
  if (!(dX >= sf(0.0f))) dX = dX * wgt;
  if (!(aX >= sf(0.0f))) aX = aX * wgt;
  const sf D = fmax_sse(dX + dist, sf(0.0f));
  sf ae = fmin_sse(fmax_sse(aX + ang, sf(0.0f)), sf(FloatFromBits(0x40490fdb)));
  ae = fmax_sse(ae - inner * sf(0.017453292f), sf(0.0f));
  ae = fmax_sse(sf(1.5707964f) - ae, sf(0.0f));
  const sf cosT = fmax_sse(sf(Cos(float(ae))), sf(0.0f));
  const sf distT = fmin_sse(fmax_sse(D / fmax_sse(D, xz), sf(0.0f)), sf(1.0f));
  sf hT = 1.0f;
  if (f.flags & 0x4000) hT = sf(1.0f) - fmin_sse(fmax_sse(fabs_bits(h / fmax_sse(xz, h)), sf(0.0f)), sf(1.0f));
  out.score = float(((sf(1.0f) - distT) + (sf(1.0f) - cosT)) + hT * sf(1.6f));
  out.handle = w.HandleOf(a);
  out.point = P;
  out.flags = c.flags;
  return true;
}

// 0xfb6260: scores every candidate into the slot; the strictly higher score wins.
bool ScoreAll(Slot& s, const Filter& f, const Vec3& d, bool hasInput, const MeleeConfig& cfg, World& w) {
  float best = s.bestScore;
  for (uint32_t i = 0; i < f.count; i++) {
    Entry& e = s.entries[s.count];
    if (Score(f, e, f.cands[i], d, hasInput, cfg, w)) {
      if (best < e.score) {
        s.best = s.count;
        s.bestScore = e.score;
        best = e.score;
      }
      s.count++;
    }
  }
  return s.best < 0x20;
}

// 0xfb4910: the direction to score along: the given one or the stick (with input), else by the aim mode.
bool PickDir(const Picker& p, Slot& s, Filter& f, const Vec3& dir, const MeleeConfig& cfg, World& w) {
  Vec3 d = dir;
  if (!NonZero(dir)) d = (p.flags & 1) ? p.stickDir : Vec3{0.0f, 0.0f, 0.0f};
  if (NonZero(d)) return ScoreAll(s, f, d, true, cfg, w);
  Vec3 fwd = HeroRow(w, 2, {0.0f, 0.0f, 1.0f});
  if (f.flags & 4) {
    if (p.aimMode == 5) {
      f.aimActor = w.ActorOf(p.aimActor);
      if (f.aimActor) {
        const Vec3 hp = PositionOf(w.Hero(), w);
        const Vec3 tp = PositionOf(f.aimActor, w);
        fwd = Norm(Vec3{float(sf(tp.x) - hp.x), 0.0f, float(sf(tp.z) - hp.z)});
      }
      if (ScoreAll(s, f, fwd, false, cfg, w)) return true;
    }
    if (p.aimMode - 2u < 2u) {
      const Vec3 m = w.MoveDirection();
      sf x = m.x, y = 0.0f, z = m.z;
      const sf mm = fmax_sse(fmax_sse(fabs_bits(y), fabs_bits(z)), fabs_bits(x));
      if (!(mm > sf(0.0f))) {
        y = 0.0f;
      } else {
        sf k = sf(1.0f) / mm;
        y = k * y;
        z = k * z;
        x = k * x;
        const sf l = sqrt_ss((y * y + x * x) + z * z);
        k = sf(1.0f) / l;
        x = k * x;
        y = k * y;
        z = k * z;
      }
      fwd = {float(x), float(y), float(z)};
      if (ScoreAll(s, f, fwd, false, cfg, w)) return true;
    }
    if (p.aimMode == 4) {
      if (ScoreAll(s, f, p.aimDir, false, cfg, w)) return true;
    }
    if (((p.aimMode - 1u) & 0xfffffffdu) != 0) return false;
    fwd = HeroRow(w, 2, {0.0f, 0.0f, 1.0f});
  }
  return ScoreAll(s, f, fwd, false, cfg, w);
}

}  // namespace

void PickerActivate(Picker& p) {
  p.flags &= 0xf9;
  p.resultId = 0;
  p.ring = 0;
  for (Slot& s : p.slots) s.gen = 1;
  p.aimDir = {0.0f, 0.0f, 0.0f};
  p.aimMode = 1;
  p.fallback = 0;
}

void UpdateStick(Picker& p, float magnitude, const Vec3& dir) {
  p.flags = uint8_t((0.0f < magnitude ? 1 : 0) | (p.flags & 0xfe));
  p.stickDir = dir;
}

void Fill(Filter& f, int halo, uint32_t mask, uint8_t rangeIndex, World& w) {
  sf xz = 0.0f, tb = 0.0f;
  for (int i = 0; i < f.rangeCount; i++) {
    const Range& r = f.ranges[i];
    xz = fmax_sse(sf(r.maxXZ), xz);
    tb = fmax_sse(fmax_sse(fabs_bits(sf(r.maxBottom)), fabs_bits(sf(r.maxTop))), tb);
  }
  const sf reach = fmax_sse(tb, xz);
  HaloHit hits[64]{};
  const uint32_t n = w.Halo(halo, float(reach * sf(1.415f) + sf(3.0f)), true, false, hits, 0x20);
  if (n == 0) return;
  uint32_t k = f.count;
  for (uint32_t j = 0; j < n; j++) {
    if (k > 0x1f) break;
    const Actor a = hits[j].actor;
    TargetInfo t{};
    w.Info(a, &t);
    if (mask != 0 && t.hasTargetData && (t.targetTypes & mask) == 0) continue;
    Cand& c = f.cands[k];
    c.flags |= 1;
    c.actor = a;
    c.rangeIndex = rangeIndex;
    c.point = PositionOf(a, w);
    k++;
    if (t.hasWamTarget) {
      for (uint32_t i = 0; i < t.subLocations; i++) {
        if (k > 0x1f) NotPorted("more sub-location candidates than the filter holds (MSM2 writes past it)");
        Cand& e = f.cands[k];
        e.flags |= 1;
        e.actor = hits[i].actor;  // MSM2 takes the i-th halo hit, not the sub-locations' actor (0xfad7b0)
        e.rangeIndex = rangeIndex;
        e.point = w.SubLocation(a, i);
        k++;
      }
    }
  }
  f.count = k;
}

Slot* Pick(Picker& p, Filter& f, const Vec3& dir, const MeleeConfig& cfg, World& w) {
  if (f.count == 0) return nullptr;
  Slot& s = OpenSlot(p);
  const Vec3 o = PositionOf(w.Hero(), w);
  f.evalOrigin = o;
  f.origin = o;
  const bool awareness = w.HeroAwareness();
  if (f.flags & 0x1100) {
    uint32_t h;
    if (w.SuggestedTarget(&h)) f.suggested = w.ActorOf(h);
  }
  for (uint32_t i = 0; i < f.count; i++)
    if (!Valid(p, f, f.cands[i].actor, awareness, w)) f.cands[i].actor = 0;
  if (!PickDir(p, s, f, dir, cfg, w) && (f.flags & 4)) {
    if (p.fallback == 1 && w.ActorOf(p.fallbackActor)) {
      f.fallbackActor = w.ActorOf(p.fallbackActor);
      PickDir(p, s, f, dir, cfg, w);
    } else if (p.fallback == 2 &&
               (p.fallbackPoint.x != 0.0f || p.fallbackPoint.y != 0.0f || p.fallbackPoint.z != 0.0f)) {
      sf x = sf(p.fallbackPoint.x) - o.x, z = sf(p.fallbackPoint.z) - o.z, y = sf(p.fallbackPoint.y) - o.y;
      const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
      if (sf(0.0f) < m) {
        sf k = sf(1.0f) / m;
        x = k * x;
        y = k * y;
        const sf kz = k * z;
        const sf l = sqrt_ss((y * y + x * x) + kz * kz);
        k = sf(1.0f) / l;
        const sf d = l * m;
        x = k * x;
        y = k * y;
        z = k * kz;
        if (sf(0.0f) < d) {
          const sf dm = fmin_sse(d, sf(2.0f));
          for (uint32_t i = 0;;) {
            // (int)(int64)(dm + dm) + 1u <= i: vcvttss2si with a 64-bit destination.
            if (uint32_t(int32_t(simd::cvttss_si64(simd::set_ss(float(dm + dm))))) + 1u <= i) break;
            i++;
            const sf t = fmin_sse(sf(float(i)) * sf(0.5f), dm);
            f.evalOrigin = {float(x * t + o.x), float(y * t + o.y), float(z * t + o.z)};
            if (PickDir(p, s, f, dir, cfg, w)) break;
          }
        }
      }
    }
  }
  if (s.best < 0x20) {
    for (uint32_t j = 0; j < s.count; j++)
      if (s.entries[s.best].handle == s.entries[j].handle) s.entries[s.best].flags |= s.entries[j].flags;
    return &s;
  }
  return nullptr;
}

Slot* PickGiven(Picker& p, Filter& f, Actor a, const Vec3& dir, bool bypass, const MeleeConfig& cfg, World& w) {
  if (!bypass) {
    if (!Valid(p, f, a, w.HeroAwareness(), w)) return nullptr;
    Slot& s = OpenSlot(p);
    s.count = 1;
    s.best = 0;
    s.entries[0].flags = 8;
    s.entries[0].score = 1.0f;
    s.entries[0].handle = w.HandleOf(a);
    s.entries[0].point = PositionOf(a, w);
    return &s;
  }
  f.count = 1;
  f.cands[0].actor = a;
  f.cands[0].point = PositionOf(a, w);
  return Pick(p, f, dir, cfg, w);
}

// 0xfb1d00 (type 2: the collider's type 2, entry flags 0x20), 0xfb2590 (type 3: type 1, 0x10), 0xfafee0 (type 9: type 3,
// 0x40): the given target, else the HeroRangedTargetCollider's, as the slot's only entry (score 1, flags | 8 given).
Slot* SelectRanged(Picker& p, Actor target, uint32_t collType, uint8_t flags, World& w) {
  const Actor a = target ? target : w.CollTarget(collType);
  if (!a) return nullptr;
  Slot& s = OpenSlot(p);
  s.best = 0;
  s.count = 1;
  Entry& e = s.entries[0];
  e.flags = flags;
  e.score = 1.0f;
  e.handle = w.HandleOf(a);
  e.point = PositionOf(a, w);
  if (target) e.flags |= 8;
  return &s;
}

Slot* SelectAir(Picker& p, const Vec3& dir, Actor lock, bool bypass, const MeleeConfig& c, World& w) {
  Filter f = NewFilter();
  f.flags |= 0x2806;
  SetRange(f, c.airMelee, p);
  if (!(p.flags & 1)) f.flags |= 0x100;
  if (lock) return PickGiven(p, f, lock, dir, bypass, c, w);
  Fill(f, 0, 0, 0, w);
  if (Slot* s = Pick(p, f, dir, c, w)) return s;
  Filter g = NewFilter();
  g.flags |= 0x215;
  SetRange(g, c.airToGround, p);
  if (!(p.flags & 1)) g.flags |= 0x100;
  Fill(g, 0, 0, 0, w);
  return Pick(p, g, dir, c, w);
}

Slot* SelectSwingKick(Picker& p, const Vec3& dir, Actor lock, bool bypass, const MeleeConfig& c, World& w) {
  Filter f = NewFilter();
  f.flags |= 0x104;
  SetRange(f, c.swingKick, p);
  if (lock) return PickGiven(p, f, lock, dir, bypass, c, w);
  Fill(f, 0, 0, 0, w);
  return Pick(p, f, dir, c, w);
}

Slot* SelectPerch(Picker& p, const Vec3& dir, Actor lock, bool bypass, const MeleeConfig& c, World& w) {
  Filter f = NewFilter();
  f.flags |= 0x205;
  SetRange(f, c.perch, p);
  if (lock) return PickGiven(p, f, lock, dir, bypass, c, w);
  Fill(f, 0, 0, 0, w);
  Fill(f, 1, 0x4000, 0, w);  // [0x99c9b48]: TargetData kMeleeTarget
  return Pick(p, f, dir, c, w);
}

// 0xfb7de0: a ground-to-air pick is kept when the WAMUser says so (0xfba4d0), without a best entry, or for a target
// that is knocked up (WAMTarget flag 8), or hovering (flag 0x20000000) for 3 s, unless it is not the suggested target,
// the suggested target is another, or the attack picker's lock is another, and the melee manager does not list it.
bool KeepGroundToAir(const Picker&, const Slot* s, World& w) {
  if (!s) return false;
  if (w.UserFba4d0()) return true;
  if (s->best >= 0x20) return true;
  const Entry& e = s->entries[s->best];
  bool notSuggested = true;
  uint32_t lockTarget = 0;
  bool skipFirst = false;
  if (const Actor a = w.ActorOf(e.handle)) {
    TargetInfo t{};
    w.Info(a, &t);
    if (t.hasWamTarget) {
      if (t.wamFlags & 8) {
        skipFirst = true;
      } else {
        if (!((t.wamFlags >> 29) & 1)) return false;
        if (!(t.hoverTime >= 3.0f)) return false;
      }
    }
  }
  lockTarget = w.AttackPickerTarget();
  if (skipFirst) {
    notSuggested = false;
  } else {
    uint32_t h;
    notSuggested = !(w.SuggestedTarget(&h) && e.handle == h);
  }
  uint32_t h2;
  const bool otherSuggested = w.SuggestedTarget(&h2) && e.handle != h2;
  const bool otherLock = lockTarget != 0 && e.handle != lockTarget;
  if (!notSuggested && !otherSuggested && !otherLock) return true;
  return w.MeleeManagerHas(e.handle);
}

// 0xfb0580: GroundToAirMeleeRange, flags 0xa6, lead 0.2; its result must pass 0xfb7de0.
Slot* SelectGroundToAir(Picker& p, const Vec3& dir, Actor lock, bool bypass, const MeleeConfig& c, World& w) {
  Filter f = NewFilter();
  f.flags |= 0xa6;
  f.leadTime = FloatFromBits(0x3e4ccccd);
  SetRange(f, c.groundToAir, p);
  Slot* s;
  if (lock) {
    s = PickGiven(p, f, lock, dir, bypass, c, w);
  } else {
    Fill(f, 0, 0, 0, w);
    s = Pick(p, f, dir, c, w);
  }
  return KeepGroundToAir(p, s, w) ? s : nullptr;
}

// 0xfb0020: DefaultMeleeRange (flags 0x120d, the reach test, plus the rage / venom range bonus vectors), halo A and
// halo B (kMeleeTarget), VaultMeleeRange as a second range, the free run's target as a candidate of that range.
Slot* SelectGround(Picker& p, const Vec3& dir, Actor lock, bool bypass, const MeleeConfig& c, World& w) {
  Filter f = NewFilter();
  f.flags |= 0x120d;
  SetRange(f, c.defaultMelee, p);
  if (!(p.flags & 1)) f.flags |= 0x100;
  f.reachTest = true;
  Range& r = f.ranges[0];
  if (p.flags & 2) {
    r.maxXZ = float(sf(r.maxXZ) + sf(c.rageBonus.x));
    r.maxTop = float(sf(r.maxTop) + sf(c.rageBonus.y));
    r.maxBottom = float(sf(r.maxBottom) + sf(c.rageBonus.z));
  }
  if (p.flags & 4) {
    r.maxXZ = float(sf(r.maxXZ) + sf(c.venomBonus.x));
    r.maxTop = float(sf(r.maxTop) + sf(c.venomBonus.y));
    r.maxBottom = float(sf(r.maxBottom) + sf(c.venomBonus.z));
  }
  if (lock) return PickGiven(p, f, lock, dir, bypass, c, w);
  Fill(f, 0, 0, 0, w);
  Fill(f, 1, 0x4000, 0, w);  // [0x99c9b48]: TargetData kMeleeTarget
  Filter v = NewFilter();
  SetRange(v, c.vault, p);
  if (f.rangeCount < 3) f.ranges[f.rangeCount++] = v.ranges[0];
  if (f.count < 0x1f) {
    uint32_t h;
    if (w.FreeRunTarget(&h)) {
      if (const Actor a = w.ActorOf(h)) {
        Cand& e = f.cands[f.count];
        e.actor = a;
        e.flags |= 2;
        e.rangeIndex = 1;
        e.point = PositionOf(a, w);
        f.count++;
      }
    }
  }
  return Pick(p, f, dir, c, w);
}

Slot* SelectGroundHold(Picker& p, const Vec3& dir, Actor lock, bool bypass, const MeleeConfig& c, World& w) {
  Filter f = NewFilter();
  f.flags |= 0x120d;
  SetRange(f, c.defaultMelee, p);
  if (!(p.flags & 1)) f.flags |= 0x100;
  f.reachTest = true;
  Range& r = f.ranges[0];
  if (p.flags & 2) {
    r.maxXZ = float(sf(r.maxXZ) + sf(c.rageBonus.x));
    r.maxTop = float(sf(r.maxTop) + sf(c.rageBonus.y));
    r.maxBottom = float(sf(r.maxBottom) + sf(c.rageBonus.z));
  }
  if (p.flags & 4) {
    r.maxXZ = float(sf(r.maxXZ) + sf(c.venomBonus.x));
    r.maxTop = float(sf(r.maxTop) + sf(c.venomBonus.y));
    r.maxBottom = float(sf(r.maxBottom) + sf(c.venomBonus.z));
  }
  if (lock) return PickGiven(p, f, lock, dir, bypass, c, w);
  Fill(f, 0, 0, 0, w);
  Fill(f, 1, 0x4000, 0, w);  // [0x99c9b48]: TargetData kMeleeTarget
  return Pick(p, f, dir, c, w);
}

Slot* SelectFinisher(Picker& p, const Vec3& dir, Actor lock, bool bypass, bool inAir, bool venom, const MeleeConfig& c,
                     World& w) {
  Filter f = NewFilter();
  if (venom) {
    f.flags |= 0x345;
    f.reachTest = true;
    SetRange(f, c.finisherVenom, p);
  } else if (inAir) {
    f.flags |= 0x946;
    SetRange(f, c.finisherAir, p);
  } else {
    f.flags |= 0x345;
    f.reachTest = true;
    SetRange(f, c.finisher, p);
  }
  f.key = 2;
  if (lock) {
    if (Slot* s = PickGiven(p, f, lock, dir, bypass, c, w)) return s;
  } else {
    Fill(f, 0, 0, 0, w);
    if (Slot* s = Pick(p, f, dir, c, w)) return s;
  }
  Filter g = NewFilter();
  if (inAir) {
    g.flags |= 0x345;
    SetRange(g, c.finisherAirToGround, p);
    g.key = 2;
  } else {
    g.flags |= 0xa2;
    g.leadTime = FloatFromBits(0x3e4ccccd);
    SetRange(g, c.jumpToAir, p);
    g.flags |= 0x40;
  }
  if (lock) return PickGiven(p, g, lock, dir, bypass, c, w);
  Fill(g, 0, 0, 0, w);
  return Pick(p, g, dir, c, w);
}

Slot* RefreshSlot(Picker& p, const uint32_t* handles, int32_t count, uint32_t id) {
  Slot& s = p.slots[id & 0xf];
  if (s.gen != id >> 4) return nullptr;
  for (uint32_t i = 0; i < s.count; i++) {
    bool found = false;
    for (int32_t k = 0; k < count; k++)
      if (s.entries[i].handle == handles[k]) {
        found = true;
        break;
      }
    if (found) continue;
    s.entries[i] = s.entries[s.count - 1];
    s.count--;
    i--;
  }
  s.best = 0x20;
  s.bestScore = -1.0f;
  sf best = -1.0f;
  for (uint32_t j = 0; j < s.count; j++)
    if (sf(s.entries[j].score) > best) {
      s.bestScore = s.entries[j].score;
      s.best = j;
      best = s.entries[j].score;
    }
  return &s;
}

bool ReachTest(const Filter& f, Actor a, World& w) {
  TargetInfo t{};
  w.Info(a, &t);
  if (!NearGround(a, t, -1.0f, w)) return false;
  const Vec3 T = PositionOf(a, w);
  const sf zero = 0.0f, one = 1.0f;
  const sf dx = sf(T.x) - f.origin.x, dy = sf(T.y) - f.origin.y, dz = sf(T.z) - f.origin.z;
  const sf az = fabs_bits(dz), ax = fabs_bits(dx);
  sf nx = dx, ny = dy, nz = dz;
  {
    const sf m = fmax_sse(fmax_sse(fabs_bits(dy), az), ax);
    if (m > zero) {
      const sf k = one / m;
      const sf y = k * dy, x = k * dx, z = k * dz;
      const sf inv = one / sqrt_ss((y * y + x * x) + z * z);
      ny = inv * y;
      nz = inv * z;
      nx = inv * x;
    }
  }
  sf hlen;
  {
    const sf m = fmax_sse(az, ax);
    const sf k = one / m;
    const sf z = k * dz, x = k * dx;
    const sf l = sqrt_ss(z * z + x * x) * m;
    hlen = zero < m ? l : zero;
  }
  if (fabs_bits(sf(Atan2(float(dy), float(hlen)))) > sf(0.785398f)) return false;
  for (uint32_t i = 0; i < 5; i++) {
    NavPoint rec{};
    if (!w.NavPointAt(i, &rec)) continue;
    Vec3 p;
    if (!w.NavPosition(i, &p)) continue;
    const sf vx = sf(p.x) - f.origin.x, vy = sf(p.y) - f.origin.y;
    sf vz = sf(p.z) - f.origin.z;
    if ((vy * vy + vx * vx) + vz * vz > one) continue;
    const sf proj = (vy * ny + vx * nx) + vz * nz;
    const sf wy = vy - proj * ny, wx = vx - nx * proj, wz = vz - proj * nz;
    sf len;
    {
      const sf m = fmax_sse(fmax_sse(fabs_bits(wz), fabs_bits(wy)), fabs_bits(wx));
      const sf k = one / m;
      const sf y = k * wy, z = k * wz, x = k * wx;
      const sf l = sqrt_ss((y * y + x * x) + z * z) * m;
      len = zero < m ? l : zero;
    }
    const sf c = fmin_sse(fmax_sse(len, zero), one) / len;
    const sf sc = zero < len ? c : zero;
    const Vec3 end{float(sc * wx + sf(T.x)), float(sc * wy + sf(T.y)), float(sc * wz + sf(T.z))};
    Vec3 hit;
    if (!w.NavRay(rec, p, end, &hit)) return true;
    const sf ex = sf(hit.x) - end.x, ey = sf(hit.y) - end.y, ez = sf(hit.z) - end.z;
    if (!((ey * ey + ex * ex) + ez * ez >= sf(0.5625f))) return true;
  }
  return false;
}

VaultResult VaultPick(Picker& p, const MeleeConfig& c, World& w) {
  p.vaultRan = 1;
  Filter f = NewFilter();
  f.flags |= 0x205;
  SetRange(f, c.vault, p);
  uint32_t handles[0x80]{};
  const uint32_t n = w.RangedTargets(handles, 0x80);
  for (uint32_t i = 0; i < n; ++i) {
    if (f.count > 0x1f) break;
    const Actor a = w.ActorOf(handles[i]);
    if (!a) continue;
    f.cands[f.count].actor = a;
    f.cands[f.count].point = PositionOf(a, w);
    f.count++;
  }
  VaultResult r{};
  if (const Slot* s = Pick(p, f, Vec3{0.0f, 0.0f, 0.0f}, c, w)) {
    r.hasTarget = true;
    r.handle = s->entries[s->best].handle;
    return r;
  }
  r.dir = (p.flags & 1) ? p.stickDir : HeroRow(w, 2, {0.0f, 0.0f, 1.0f});
  return r;
}

namespace {

// 0xfc8320's direction toward an actor: (x, 0, z) of its position minus the hero's, robust-normalized with
// m = vmaxss(|x|, vmaxss(|z|, 0)); the lock-target site scales z*s, the given-target site s*z.
Vec3 TowardXZ(const Vec3& from, const Vec3& to, bool sFirst) {
  sf x = sf(to.x) - from.x, z = sf(to.z) - from.z;
  const sf m = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), sf(0.0f)));
  if (sf(0.0f) < m) {
    const sf s = sf(1.0f) / m;
    z = sFirst ? s * z : z * s;
    x = s * x;
    const sf k = sf(1.0f) / sqrt_ss(x * x + z * z);
    z = z * k;
    x = x * k;
  }
  return {float(x), 0.0f, float(z)};
}

}  // namespace

PickResult TargetPick(const AttackPickerView& amp, Picker& p, const Query& q, Actor override, const MeleeConfig& c,
                      World& w) {
  PickResult r{};
  const bool bypass = (q.flags >> 12) & 1;
  Actor target = override;
  Vec3 dir{0.0f, 0.0f, 0.0f};
  bool fromQuery = true;
  if (override == 0) {
    for (int i = 0; i < amp.lockCount; i++) {
      if (amp.locks[i].type == q.type && amp.locks[i].kind == q.kind) {
        target = w.ActorOf(amp.locks[i].handle);
        fromQuery = target == 0;
        break;
      }
    }
  } else {
    fromQuery = false;
  }
  if (!fromQuery) {
    const Vec3 hero = PositionOf(w.Hero(), w);
    dir = TowardXZ(hero, PositionOf(target, w), true);
  } else if (fabs_bits(q.dir.x) > 0.0001f || fabs_bits(q.dir.y) > 0.0001f || fabs_bits(q.dir.z) > 0.0001f) {
    dir = q.dir;
  } else if (const Actor la = w.ActorOf(amp.lockHandle)) {
    const Vec3 hero = PositionOf(w.Hero(), w);
    dir = TowardXZ(hero, PositionOf(la, w), false);
  }
  w.TraversalAdjust(&dir);
  Slot* s = nullptr;
  Actor result = 0;
  uint32_t id = 0;
  // Kind 6 (the active finisher) of types 0 and 1: the WAMUser's lock list refreshes its earlier result (without a
  // best entry its first handle is the target), else 0xfaded0.
  auto finisher = [&] {
    if (!target && amp.userLockCount > 0 && !(q.flags & 4)) {
      result = w.ActorOf(amp.userLocks[0]);
      id = amp.userLockId;
      s = RefreshSlot(p, amp.userLocks, amp.userLockCount, id);
      return;
    }
    s = SelectFinisher(p, dir, target, bypass, amp.userFlags & 4, amp.userFlags & 0x20000, c, w);
    id = p.resultId;
  };
  switch (q.type) {
    case 1:
      if (q.kind == 6) {
        finisher();
        break;
      }
      s = q.kind == 3 ? SelectSwingKick(p, dir, target, bypass, c, w) : SelectAir(p, dir, target, bypass, c, w);
      id = p.resultId;
      break;
    case 5:
      s = SelectPerch(p, dir, target, bypass, c, w);
      id = p.resultId;
      break;
    case 8:
      result = target;
      break;
    case 2:
      s = SelectRanged(p, target, 2, 0x20, w);
      id = p.resultId;
      break;
    case 3:
      s = SelectRanged(p, target, 1, 0x10, w);
      id = p.resultId;
      break;
    case 9:
      s = SelectRanged(p, target, 3, 0x40, w);
      id = p.resultId;
      break;
    case 4: case 6: case 7: case 10: case 11: case 12: case 13: case 14: case 15: case 16:
      NotPorted("targeting types 4, 6, 7, 10-16");
    default:
      if (q.kind == 3) {
        s = SelectGroundHold(p, dir, target, bypass, c, w);
        id = p.resultId;
        break;
      }
      if (q.kind == 6) {
        finisher();
        break;
      }
      if (amp.userFlags & 4) {
        s = SelectAir(p, dir, target, bypass, c, w);
      } else {
        s = SelectGroundToAir(p, dir, target, bypass, c, w);
        if (!s || s->best > 0x1f) s = SelectGround(p, dir, target, bypass, c, w);
      }
      id = p.resultId;
      break;
  }
  if (s && s->best < 0x20) {
    const Entry& e = s->entries[s->best];
    result = w.ActorOf(e.handle);
    r.flags = e.flags;
    r.hasPoint = true;
    r.point = e.point;
  }
  r.dir = dir;
  r.resultId = id;
  r.handle = result ? w.HandleOf(result) : 0;
  return r;
}

}  // namespace msm2::wamtarget
