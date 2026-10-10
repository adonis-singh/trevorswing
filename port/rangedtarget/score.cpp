// The ranged target score callbacks (docs/re/ranged-target.md "Pick machinery"): 0x10e0190 (ScoreGeneral) and its aim-mode
// wrapper 0x10e0c40. Both are pure over the processor image, the query record, the pick record and the config; branch polarity
// follows the instructions (vcomiss ja / jae are ordered, jb / jbe also take the unordered case).
#include "msm2/ranged_target.h"

namespace msm2::rt {
namespace {
sf Abs(sf x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) & 0x7fffffffu); }
sf C(uint32_t bits) { return FloatFromBits(bits); }
// vucomiss / jne not taken: equal or unordered.
bool Same(sf x, sf y) { return !(x < y || x > y); }

const uint8_t* InstanceType(const uint8_t* cfg, uint32_t index) {  // 0x1f6bab0(cfg + 0xd8, index)
  return DynArrayData(cfg + 0xd8 + 0x3e0) + size_t(index) * 0x50;
}
}  // namespace

void ScoreGeneral(uint8_t* p, ScoreOut* out, const uint8_t* q, const uint8_t* record) {
  const sf zero(0.0f), one(1.0f);
  const uint8_t* r = record;
  const uint8_t index = q[1];
  const size_t cand = off::kCandidates + size_t(index) * kCandidateStride;
  const uint32_t candHandle = rd<uint32_t>(p, cand + 0x24);
  const uint16_t candFlags = rd<uint16_t>(p, cand + 0x2e);
  const bool bit4 = (uint8_t(candFlags) >> 4) & 1;
  const uint8_t flags = r[0xd8];
  const uint32_t forcedHandle = rd<uint32_t>(r, 8);
  bool onTarget;
  const int32_t forcedSub = rd<int32_t>(r, 0xc);
  if (candHandle == forcedHandle && (forcedSub == -1 || forcedSub == int32_t(rd<int16_t>(q, 2)))) {
    onTarget = true;
  } else {
    if (forcedHandle != 0) {
      out->score = rd<float>(p, 0x10024);
      return;
    }
    onTarget = false;
    if (candHandle != rd<uint32_t>(p, 0x9fa4) && (((candFlags >> 3) & 1) || ((flags & 2) && !bit4))) {
      out->score = rd<float>(p, 0x10018);
      return;
    }
  }

  const uint8_t* cfg = rd<const uint8_t*>(p, off::kSelection);
  const uint8_t* e = InstanceType(cfg, r[0x7b]);
  const sf qx = rdf(q, 8), qy = rdf(q, 0xc), qz = rdf(q, 0x10);
  const sf dx0 = qx - rdf(r, 0x38), dy0 = qy - rdf(r, 0x3c), dz0 = qz - rdf(r, 0x40);
  const sf dx1 = qx - rdf(r, 0x44), dy1 = qy - rdf(r, 0x48), dz1 = qz - rdf(r, 0x4c);
  // distance to the aim point: robust length over (y, z, x), and over (z, x)
  const sf m3 = fmax_sse(fmax_sse(Abs(dy1), Abs(dz1)), Abs(dx1));
  sf dist3;
  {
    const sf s = one / m3;
    const sf ny = s * dy1, nz = s * dz1, nx = s * dx1;
    const sf l = sqrt_ss((ny * ny + nx * nx) + nz * nz);
    dist3 = zero < m3 ? l * m3 : zero;
  }
  sf distXZ;
  {
    const sf m2 = fmax_sse(Abs(dz1), Abs(dx1));
    const sf s = one / m2;
    const sf nz = s * dz1, nx = s * dx1;
    const sf l = sqrt_ss(nz * nz + nx * nx);
    distXZ = zero < m2 ? l * m2 : zero;
  }
  const sf xz2 = distXZ * distXZ, dy1sq = dy1 * dy1;
  const sf lim8c = rdf(r, 0x8c);
  if ((rdf(r, 0xa0) > zero && xz2 > rdf(r, 0xa0)) || (rdf(r, 0xa4) > zero && dy1sq > rdf(r, 0xa4)) ||
      (lim8c > zero && !(dist3 >= lim8c))) {
    out->score = rd<float>(p, 0x10010);
    return;
  }
  if ((rdf(r, 0x98) > zero && xz2 > rdf(r, 0x98)) || (rdf(r, 0x9c) > zero && dy1sq > rdf(r, 0x9c))) out->flags |= 1;

  // the candidate's yaw and pitch from the hero point, against the aim yaw / pitch
  sf yaw, pitch;
  if (dist3 > C(0x3c23d70a)) {
    yaw = Atan2(dx0.v, dz0.v);
    const sf m = fmax_sse(Abs(dx0), Abs(dz0));
    const sf s = one / m;
    const sf nz = dz0 * s, nx = dx0 * s;
    const sf l = sqrt_ss(nz * nz + nx * nx);
    const sf lenXZ = zero < m ? l * m : zero;
    pitch = -sf(Atan2(dy0.v, lenXZ.v));
  } else {
    yaw = zero;
    pitch = zero;
  }
  const sf deg = C(0x42652ee0);
  const sf yawDeg = Abs(sf(WrapPi((yaw - rdf(r, 0x7c)).v))) * deg;
  const sf pitchDeg = Abs(sf(WrapPi((pitch - rdf(r, 0x80)).v))) * deg;

  // the candidate's rating from the previous picks (+0x22b0): a, b, c, d
  sf extra = zero, a = zero, b = zero, c = one, d = one;
  bool nearRating = false, rated = false;
  if (flags & 1) {
    const uint8_t* t = p + 0x22b0 + size_t(index) * 0xd0 + size_t(rd<uint16_t>(r, 0x78)) * 0x10;
    a = rdf(t, 0);
    b = rdf(t, 4);
    const sf cRaw = rdf(t, 8), dRaw = rdf(t, 0xc);
    c = zero < cRaw ? cRaw : one;
    d = zero < dRaw ? dRaw : one;
    const sf lowGate = C(0x3c23d70a);
    const bool low = (!(c > lowGate) && !(d > lowGate)) || (!(a > C(0xc1a00000)) && !(b > C(0xc2b40000)));
    rated = Same(c, one) && Same(d, one) && Same(a, zero) && Same(b, zero);
    nearRating = low;
    if (!low && !rated && (r[0xd9] & 1)) {
      const sf m0 = a > zero ? rdf(cfg, 0x5b0) : rdf(cfg, 0x5c8);
      const sf m1 = c > zero ? rdf(cfg, 0x5b4) : rdf(cfg, 0x5cc);
      const sf m2 = a > zero ? rdf(cfg, 0x5b8) : rdf(cfg, 0x5d0);
      const sf m3b = c > zero ? rdf(cfg, 0x5bc) : rdf(cfg, 0x5d4);
      a = a * m0;
      c = c * m1;
      b = b * m2;
      d = d * m3b;
    }
  }
  if (!(flags & 1) || !nearRating) {
    const uint8_t* occlusion = rd<const uint8_t*>(r, 0x30);
    if (occlusion) {
      const sf occ = rdf(p, off::kOcclusionAmounts + (size_t(r[0xbd]) + size_t(index) * 2) * 4);
      if (occ > zero) {
        if (occ >= rdf(occlusion, 0xc)) {  // jb takes the unordered case
          out->score = rd<float>(p, 0x1003c);
          return;
        }
        if (occ >= rdf(occlusion, 8)) {
          a = zero;
          c = one;
          b = zero;
          d = one;
        }
      }
    }
  }

  const sf yawAdj = d * yawDeg + b;
  const sf pitchAdj = d * pitchDeg + b;
  const sf along = rdf(r, 0x64) * dz0 + dx0 * rdf(r, 0x5c);
  const sf yawAdjPos = fmax_sse(yawAdj, zero);
  const sf pitchAdjPos = fmax_sse(pitchAdj, zero);
  const sf perpZ = dz0 - rdf(r, 0x64) * along, perpX = dx0 - along * rdf(r, 0x5c);
  const sf perp2 = perpZ * perpZ + perpX * perpX;
  const bool nearAxis = along > zero && !(perp2 > rdf(r, 0xb0));
  if (!onTarget) {
    const sf yawMin = fmin_sse(yawAdjPos, yawDeg), pitchMin = fmin_sse(pitchAdjPos, pitchDeg);
    bool block = true;
    if (yawMin > rdf(r, 0x88) && !nearAxis) {
      if (!(bit4 && (flags & 0x10))) {
        out->score = rd<float>(p, 0x1002c);
        return;
      }
      block = false;
    }
    if (block && !bit4 && !((candFlags >> 11) & 1) && rd<uint32_t>(p, 0xffc0 + size_t(rd<uint16_t>(r, 0x78)) * 4) != 0 &&
        pitchMin > rdf(cfg, 0x158)) {
      out->score = rd<float>(p, 0x10030);
      return;
    }
  }

  sf angleTerm;
  const sf excess = yawAdjPos - yawDeg;
  if (excess > zero) {
    angleTerm = fmax_sse(yawDeg - rdf(r, 0x84), zero) + excess;
  } else {
    angleTerm = fmax_sse(yawAdjPos - rdf(r, 0x84), zero);
  }
  const uint32_t selfHandle = rd<uint32_t>(p, 0x9fa0);
  const sf angleClamped = fmin_sse(rdf(e, 0x34), angleTerm);
  bool jumpOver = false;
  if (!(flags & 8) && selfHandle != candHandle)
    jumpOver = !(distXZ >= rdf(cfg, 0x104)) && !(dy0 >= -rdf(cfg, 0x108));
  bool inner = false;
  if (bit4 && !jumpOver) {
    const sf innerR = rdf(e, 0x20);
    if (!(perp2 >= innerR * innerR)) {
      const sf dot = (dy0 * rdf(r, 0x54) + dx0 * rdf(r, 0x50)) + dz0 * rdf(r, 0x58);
      inner = dot >= zero;  // jb takes the unordered case
    }
  }
  const sf e24 = rdf(e, 0x24), e28 = rdf(e, 0x28);
  const sf span = e28 - e24;
  sf tt;
  if (Abs(span) > C(0x38d1b717)) {
    tt = fmin_sse(fmax_sse((distXZ - e24) / span, zero), one);
  } else if (distXZ >= e24) {
    tt = e24 < distXZ ? one : sf(0.5f);
  } else {
    tt = zero;
  }
  const sf ramp = inner ? sf(Ramp(distXZ.v, rd<float>(e, 0x18), rd<float>(e, 0x1c))) : one;
  const sf u = tt * ramp;
  const sf biasXZ = (rdf(e, 0x30) - rdf(e, 0x2c)) * u + rdf(e, 0x2c);
  const sf rad = angleClamped > zero ? fmin_sse(angleClamped * C(0x3c8efa35), C(0x3fc90fdb)) : zero;
  sf cube = rad * (rad * rad);
  const sf confidence = (rdf(e, 0x3c) - rdf(e, 0x38)) * rdf(r, 0xb8) + rdf(e, 0x38);
  const sf angleScore = (confidence * ((cube + one) * biasXZ)) * angleClamped;

  sf h12 = zero, h13 = one, h14 = zero;
  if (selfHandle != candHandle) {
    if (flags & 0x40) {
      const size_t base = 0xcc00 + size_t(q[0]) * 0x18;
      h12 = rdf(p, base);
      h13 = one + rdf(p, base + 4);
      h14 = rdf(p, base + 8);
    }
    if (int8_t(flags) < 0) {
      const sf lo = Abs(rdf(q, 0x20) - rdf(q, 0x30)), hi = Abs(rdf(q, 0x20) + rdf(q, 0x30));
      const sf f7 = !(zero >= rdf(q, 0x28)) ? fmin_sse(hi, lo) : one;
      const bool belowGate = !(f7 >= rdf(cfg, 0x4a0));
      cube = (one - cube) * fmin_sse(fmax_sse((dist3 - C(0x40b00000)) * C(0x3e638e39), zero), one) + cube;
      if (!belowGate && fmax_sse(hi, lo) >= one) cube = fmax_sse(cube, one);
      const sf step = sf(Ramp(f7.v, rd<float>(cfg, 0x498), rd<float>(cfg, 0x49c))) * cube;
      extra = step * rdf(cfg, 0x4b0);
      c = c + step * rdf(cfg, 0x4b4);
    }
  }
  sf sum = ((Abs(dy1) * h14 + (c * dist3) * h13) + a) + (h12 + extra);
  sum = sum + (jumpOver ? rdf(cfg, 0x10c) : zero);
  const sf mult = (!bit4 && sum > zero) ? rdf(cfg, 0x154) : one;
  sf v = sum * mult;
  if (v > one) v = sf(crt_powf(v.v, rd<float>(e, 0x40)));
  if (v > zero) {
    v = v + C(0x3e800000);
  } else {
    const sf k = C(0x3e800000);
    v = k - fmin_sse(fmax_sse((v - dist3) * C(0xba83126f), zero), one) * k;
  }
  out->score = (v + angleScore).v;
}

void ScoreAimView(uint8_t* p, ScoreOut* out, const uint8_t* q, uint8_t* r, bool blendMode) {
  const sf zero(0.0f), one(1.0f);
  const uint8_t index = q[1];
  const size_t cand = off::kCandidates + size_t(index) * kCandidateStride;
  const uint16_t candFlags = rd<uint16_t>(p, cand + 0x2e);
  const bool forceView = ((candFlags >> 7) & 1) && !((candFlags >> 3) & 1);  // r9b: also the 4th argument of ViewLine
  if (zero >= rdf(q, 0x28) && !forceView) {
    out->score = rd<float>(p, 0x1001c);
    return;
  }
  const sf qu = rdf(q, 0x20), qv = rdf(q, 0x24);
  const bool inU = qu >= rdf(r, 0x68) && !(qu > rdf(r, 0x70));
  const bool inV = qv >= rdf(r, 0x6c) && !(qv > rdf(r, 0x74));
  bool inView = inU && inV;  // bl
  const uint8_t flags = r[0xd8];
  if ((flags & 4) && ((candFlags >> 2) & 1)) {
    inView = true;
  } else if (!inView && !forceView) {
    out->score = rd<float>(p, 0x10018);
    return;
  }
  if (!ViewLine(p, q, r, forceView)) {
    out->score = rd<float>(p, 0x1001c);
    return;
  }
  const uint32_t forced = rd<uint32_t>(r, 8);
  const int32_t forcedSub = rd<int32_t>(r, 0xc);
  const bool onTarget = rd<uint32_t>(p, cand + 0x24) == forced && (forcedSub == -1 || forcedSub == int32_t(rd<int16_t>(q, 2)));
  if (forced != 0 && !onTarget) {
    out->score = rd<float>(p, 0x10024);
    return;
  }
  // everything below reads the record after ViewLine rewrote its view line (+0x38 .. +0x64)
  const sf qx = rdf(q, 0x14), qy = rdf(q, 0x18), qz = rdf(q, 0x1c);
  const sf dx1 = qx - rdf(r, 0x44), dy1 = qy - rdf(r, 0x48), dz1 = qz - rdf(r, 0x4c);  // from the aim point
  const sf xz2 = dz1 * dz1 + dx1 * dx1;
  const sf m3 = fmax_sse(fmax_sse(Abs(dz1), Abs(dy1)), Abs(dx1));
  const sf dy1sq = dy1 * dy1;
  sf ux = dx1, uy = dy1, uz = dz1, dist3 = zero;  // the unit direction from the aim point and the distance
  if (m3 > zero) {
    const sf s = one / m3;
    const sf ny = s * dy1, nz = s * dz1, nx = s * dx1;
    const sf l = sqrt_ss((ny * ny + nx * nx) + nz * nz);
    const sf k = one / l;
    uy = ny * k;
    uz = nz * k;
    dist3 = l * m3;
    ux = nx * k;
  }
  if ((rdf(r, 0xa0) > zero && xz2 > rdf(r, 0xa0)) || (rdf(r, 0xa4) > zero && dy1sq > rdf(r, 0xa4)) ||
      (rdf(r, 0x8c) > zero && !(dist3 >= rdf(r, 0x8c)))) {
    out->score = rd<float>(p, 0x10010);
    return;
  }
  if ((rdf(r, 0x98) > zero && xz2 > rdf(r, 0x98)) || (rdf(r, 0x9c) > zero && dy1sq > rdf(r, 0x9c))) out->flags |= 1;
  const bool rated = flags & 1;
  const uint8_t* rating = p + 0x22b0 + size_t(index) * 0xd0 + size_t(rd<uint16_t>(r, 0x78)) * 0x10;
  if (rated) {
    const sf c = rdf(rating, 8);
    dist3 = fmax_sse((zero < c ? c : one) * dist3 + rdf(rating, 0), zero);
  }
  // the hero point to the query point
  const sf dx0 = qx - rdf(r, 0x38), dy0 = qy - rdf(r, 0x3c), dz0 = qz - rdf(r, 0x40);
  const sf m = fmax_sse(fmax_sse(Abs(dz0), Abs(dy0)), Abs(dx0));
  sf vx = dx0, vy = dy0, vz = dz0;
  if (m > zero) {
    const sf s = one / m;
    const sf ny = s * dy0, nz = s * dz0, nx = s * dx0;
    const sf k = one / sqrt_ss((ny * ny + nx * nx) + nz * nz);
    vx = k * nx;
    vy = k * ny;
    vz = k * nz;
  }
  const sf dot = (vy * rdf(r, 0x54) + vx * rdf(r, 0x50)) + rdf(r, 0x58) * vz;
  const sf deg = sf(crt_acosf(fmin_sse(fmax_sse(dot, C(0xbf800000)), one).v)) * C(0x42652ee0);
  const sf dotAim = (uy * vy + ux * vx) + uz * vz;
  sf angle = dotAim < zero ? deg + C(0x42340000) : deg;
  if (rated) {
    const sf d = rdf(rating, 0xc);
    angle = fmax_sse(angle * (zero < d ? d : one) + rdf(rating, 4), zero);
  }
  const sf outer = rdf(r, 0x88);
  const bool within = !(fmin_sse(angle, deg) > outer) || (inView && (flags & 0x10));
  if (!onTarget && !within) {
    out->score = rd<float>(p, 0x10014);
    return;
  }
  sf score;
  if (blendMode) {
    const uint8_t* cfg = rd<const uint8_t*>(p, off::kSelection);
    const sf lo = rdf(cfg, 0x4f0);
    const sf mix = sf(Ramp(dist3.v, rd<float>(cfg, 0x4e8), rd<float>(cfg, 0x4ec))) * (rdf(cfg, 0x4f4) - lo) + lo;
    score = mix * angle + dist3;
  } else {
    const sf a = sf(Ramp(angle.v, rd<float>(r, 0x84), rd<float>(r, 0x88))) * C(0x3f666666);
    score = a + sf(Ramp(dist3.v, 0.0f, 100.0f)) * C(0x3dcccccd);
  }
  if (rd<uint32_t>(r, 0x10) == rd<uint32_t>(p, cand + 0x24)) score = score * rdf(r, 0xb4);
  out->score = score.v;
}

void ScoreAimMode(uint8_t* p, ScoreOut* out, const uint8_t* q, const uint8_t* record) {
  const uint8_t* r = record;
  const sf zero(0.0f), one(1.0f);
  const Vec3 d = {(sf(rd<float>(q, 8)) - rdf(r, 0x38)).v, (sf(rd<float>(q, 0xc)) - rdf(r, 0x3c)).v,
                  (sf(rd<float>(q, 0x10)) - rdf(r, 0x40)).v};
  const Vec3 view = rd<Vec3>(p, 0xe54c);
  if (sf(AngleBetweenXZ(d, view)) * C(0x42652ee0) > rdf(p, 0xe578)) {
    out->score = rd<float>(p, 0x10014);
    return;
  }
  if (!(zero >= rdf(p, 0xe588))) {
    const sf dx(d.x), dz(d.z);
    const sf m = fmax_sse(Abs(dz), Abs(dx));
    const sf s = one / m;
    const sf nx = s * dx, nz = s * dz;
    const sf l = sqrt_ss(nz * nz + nx * nx);
    const sf lenXZ = zero < m ? l * m : zero;
    if (Abs(sf(Atan2(d.y, lenXZ.v)) * C(0xc2652ee0)) > rdf(p, 0xe588)) {
      out->score = rd<float>(p, 0x10014);
      return;
    }
  }
  ScoreGeneral(p, out, q, record);
}

bool RunScoreCallback(uint64_t id, uint8_t* p, ScoreOut* out, const uint8_t* q, uint8_t* r, const PickGlobals& g) {
  switch (id) {
    case callback::kGeneral: ScoreGeneral(p, out, q, r); return true;
    case callback::kAimMode: ScoreAimMode(p, out, q, r); return true;
    case callback::kAimView: ScoreAimView(p, out, q, r, g.aimViewBlend != 0); return true;
    default: return false;
  }
}

void Engine::Score(uint64_t id, uint8_t* p, ScoreOut* out, const uint8_t* q, uint8_t* r) {
  if (!RunScoreCallback(id, p, out, q, r, Globals())) Unanswered();
}
}  // namespace msm2::rt
