#include <cmath>
#include <cstring>

#include "msm2/launch_gather.h"
#include "msm2/math.h"

extern "C" float msm2cam_wine_acosf(float x);

namespace msm2::launch {

namespace {

constexpr float kDeg = FloatFromBits(0x42652ee0), kNegDeg = FloatFromBits(0xc2652ee0);
constexpr float kRad = FloatFromBits(0x3c8efa35), kPi = FloatFromBits(0x40490fdb);
constexpr float kNonPriorityHorz = FloatFromBits(0x3f4ccccd);

// Inline robust length of (x, z) with m = vmaxss(|x|, |z|).
float Len2Max(float x, float z) {
  float m = fmax_sse(fabs_bits(x), fabs_bits(z));
  float inv = 1.0f / m;
  float a = inv * x, b = inv * z;
  float r = float(sqrt_ss(b * b + a * a)) * m;
  return 0.0f < m ? r : 0.0f;
}

}  // namespace

bool InsertRanked(PerchRecord* recs, uint32_t& count, const PerchRecord& cand, uint32_t max) {
  PerchRecord cur = cand;
  bool moved = false;
  for (uint32_t i = 0; i < count; i++) {
    if (cur.Score > recs[i].Score) {
      PerchRecord tmp = recs[i];
      recs[i] = cur;
      cur = tmp;
      moved = true;
    }
  }
  if (count < max) {
    recs[count++] = cur;
    return true;
  }
  return moved;
}

float PerchBaseScore(const PerchRecord& r, const Vec3& v, const float* M, const PerchMode* mp) {
  if (!mp) return 0.0f;
  const PerchMode& m = *mp;
  float a = (v.y * M[3] + v.x * M[0]) + v.z * M[6];
  float b = (v.x * M[1] + v.y * M[4]) + v.z * M[7];
  float c = (v.x * M[2] + v.y * M[5]) + v.z * M[8];
  float yaw = Atan2(a, c);
  float h = Len2Max(a, c);
  float pitch = Atan2(b, h) * kNegDeg;
  float pSide = crt_powf(1.0f - Ramp(fabs_bits(yaw * kDeg), m.AngleSideMin, m.AngleSideMax), m.AngleSideBias);
  float ap = fabs_bits(pitch);
  float pVert;
  if (pitch > 0.0f) {
    pVert = crt_powf(1.0f - Ramp(ap, m.AngleDownMin, m.AngleDownMax), m.AngleDownBias);
  } else {
    float x = !(ap >= m.AngleUpMid) ? (m.AngleUpMidValue - 1.0f) * Ramp(ap, m.AngleUpMin, m.AngleUpMid) + 1.0f
                                    : (1.0f - Ramp(ap, m.AngleUpMid, m.AngleUpMax)) * m.AngleUpMidValue;
    pVert = (1.0f - m.AngleUpMinScore) * x + m.AngleUpMinScore;
  }
  float d = r.Dist, pRange;
  if (!(d >= m.RangeMidNear)) {
    pRange = Ramp(d, m.RangeNear, m.RangeMidNear) * m.RangeScoreMid;
  } else if (!(d >= m.RangeIdeal)) {
    pRange = Ramp(d, m.RangeMidNear, m.RangeIdeal) * (1.0f - m.RangeScoreMid) + m.RangeScoreMid;
  } else if (!(d >= m.RangeMidFar)) {
    pRange = Ramp(d, m.RangeIdeal, m.RangeMidFar) * (m.RangeScoreMid - 1.0f) + 1.0f;
  } else {
    pRange = Ramp(d, m.RangeMidFar, m.RangeFar) * (m.RangeScoreFar - m.RangeScoreMid) + m.RangeScoreMid;
  }
  return ((pVert * m.WeightVert + pSide * m.WeightHorz) + pRange * m.WeightRange) /
         ((m.WeightVert + m.WeightHorz) + m.WeightRange);
}

void BuildCandidate(PerchTargeting& t, CandidateCtx& c, const TargetingView& v, const PerchCommon& common,
                    const PerchMode* mode, const LedgePathComponent& comp, uint32_t entityId, BuildQueries& q) {
  uint8_t kind = comp.Kind;
  bool flag21 = comp.Flags >> 21 & 1;
  bool priority = flag21 || (comp.Flags >> 20 & 1);
  if (kind == 5 && q.CustomBlocked(c.Entity)) return;
  if (t.Lock) {
    if (c.LockEntity && !flag21) {
      if (c.Entity != c.LockEntity) return;
    } else {
      t.Lock = 0;
      t.LockF94 = -1.0f;
      t.LockId = 0;
      c.LockEntity = 0;
    }
  }
  Vec3 p = CtxVec(c, kCtxPos);
  bool same = c.TargetEntity && c.Entity == c.TargetEntity && c.Segment == c.TargetSegment;

  float dx = p.x - v.Origin.x, dy = p.y - v.Origin.y, dz = p.z - v.Origin.z;
  Vec3 dir;
  {
    float m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
    if (m > 0.0f) {
      float inv = 1.0f / m;
      float y = inv * dy, z = inv * dz, x = inv * dx;
      float k = 1.0f / float(sqrt_ss((y * y + x * x) + z * z));
      dir = {k * x, k * y, k * z};
    } else {
      dir = {dx, dy, dz};
    }
  }
  float facing = (dy * v.Forward.y + dx * v.Forward.x) + dz * v.Forward.z;
  if (!(facing >= ((v.F1e3 || v.F1e4) ? -0.5f : 0.0f))) return;

  float horz = same ? t.HorzOuter : t.HorzInner;
  float up = same ? t.UpOuter : t.UpInner;
  float down = same ? t.DownOuter : t.DownInner;
  const float* B = v.Basis;
  float sa = (dy * B[3] + dx * B[0]) + dz * B[6];
  float sb = (dx * B[1] + dy * B[4]) + dz * B[7];
  float sc = (dx * B[2] + dy * B[5]) + dz * B[8];
  float yaw = Atan2(sa, sc) * kDeg;
  float h = Len2Max(sc, sa);
  float pitch = Atan2(sb, h) * kNegDeg;
  if (fabs_bits(yaw) > (priority ? 1.0f : kNonPriorityHorz) * horz) return;
  if (!(pitch >= float(-sf(up)))) return;
  if (pitch > down) return;
  if (!(0.0f >= t.MinAimAngle)) {
    Vec3 n = Norm(p - v.Eye);
    if (!(AngleBetween(v.AimDir, n) >= t.MinAimAngle * kRad)) return;
  }

  float blend = 0.0f;
  if (priority) {
    float s = Ramp(yaw, 0.0f, (same ? t.HorzOuter : t.HorzInner) * t.PriorityFalloffAngle);
    blend = ((1.0f - Cos(s * kPi)) * t.PriorityFalloffValue) * 0.5f;
  }
  float dist;
  {
    float ex = p.x - v.Eye.x, ey = p.y - v.Eye.y, ez = p.z - v.Eye.z;
    float m = fmax_sse(fmax_sse(fabs_bits(ez), fabs_bits(ey)), fabs_bits(ex));
    float inv = 1.0f / m;
    float z = inv * ez, y = inv * ey, x = inv * ex;
    float r = float(sqrt_ss((y * y + x * x) + z * z)) * m;
    dist = 0.0f < m ? r : 0.0f;
  }
  bool inRange, accept;
  if (priority) {
    float outer = (t.RangeOuter - t.PriorityRangeOuter) * blend + t.PriorityRangeOuter;
    float inner = (t.RangeInner - t.PriorityRangeInner) * blend + t.PriorityRangeInner;
    inRange = (same ? outer : inner) > dist;
    accept = fmax_sse(outer - 2.0f, inner) > dist;
  } else {
    inRange = accept = (same ? t.RangeOuter : t.RangeInner) > dist;
  }
  if (!accept) return;
  if (!(comp.Flags >> 3 & 1)) {
    Vec3 nrm = CtxVec(c, kCtxNormal);
    if ((nrm.x * dx + nrm.y * dy) + dz * nrm.z > 0.0f) return;
  }
  uint64_t cpl = q.CustomLaunch(c.Entity);
  if (!q.CustomLaunchPoint(p, cpl)) return;
  if (!(p.y >= v.MinHeight)) return;
  Vec3 adjusted = p;
  if (kind == 5) {
    Vec3 d = CtxVec(c, kCtxDir);
    q.LedgeAdjust(adjusted, p, d);
    if (q.Blocked(p)) return;
  }

  PerchRecord rec;
  std::memset(&rec, 0, sizeof rec);
  std::memcpy(reinterpret_cast<uint8_t*>(&rec) + offsetof(PerchRecord, LedgeData), &c.Ledge, sizeof c.Ledge);
  rec.Normal = CtxVec(c, kCtxNormal);
  rec.Dir = CtxVec(c, kCtxDir);
  rec.Adjusted = adjusted;
  rec.Target = p;
  rec.Dist = dist;
  rec.Id = entityId;
  rec.Segment = c.Segment;
  rec.Facing = (dir.y * v.Facing.y + dir.x * v.Facing.x) + dir.z * v.Facing.z;
  rec.Kind = comp.Kind;
  rec.PathFlags[0] = comp.Flags;
  rec.PathFlags[1] = comp.Flags2;
  float score = PerchBaseScore(rec, dir, v.Basis, mode);
  rec.Selected = inRange;
  rec.Score = score;
  rec.Type = kind == 5 ? 0x10 : kind == 0xa ? 0x14 : 2;
  if (priority) {
    float adm = mode->AngleDownMin;
    float s1 = 1.0f - Ramp(pitch, adm, (t.DownInner - adm) * 0.5f + adm);
    float s2 = 1.0f - Ramp(yaw, 0.0f, t.PriorityRangeInner);
    float pb = crt_powf(s1 * s2, common.PriorityAngleBias);
    score = ((common.PriorityBonusMax - 1.0f) * pb + 1.0f) * score;
    rec.Score = score;
  }
  if (cpl && !priority) {
    Vec3 fwd;
    if (!q.CustomLaunchForward(cpl, &fwd)) {
      score = 1.0f * rec.Score;
    } else {
      Vec3 u = (fwd.y * dir.y + fwd.x * dir.x) + fwd.z * dir.z >= 0.0f ? fwd : -fwd;
      float s = Ramp(AngleBetween(u, dir) * kDeg, common.CPLPenaltyAngleMin, common.CPLPenaltyAngleMax);
      score = ((common.CPLPenaltyMax - 1.0f) * s + 1.0f) * rec.Score;
    }
  } else if (flag21) {
    score = score + 3.0f;
  }
  rec.Score = score;
  rec.BuildScore = score;
  if (same) {
    bool ground = v.Ground1e7 || v.Ground1e6 || v.Ground1e8;
    float s = (ground ? common.PersistScaleGround : common.PersistScale) * score;
    float k = Ramp(t.TargetTime, 0.0f, common.PersistTimeBonusDuration);
    rec.Score = (1.0f - k) * (ground ? common.PersistTimeBonusMaxGround : common.PersistTimeBonusMax) + s;
  }
  q.Insert(rec);
}

float PerchAltScore(const PerchRecord& r, bool priority) {
  float s1 = 1.0f - Sat(msm2cam_wine_acosf(r.Facing) * FloatFromBits(0x3f95abac) - FloatFromBits(0x3ca72f05));
  float s2 = 1.0f - Sat((r.Dist - 5.0f) * FloatFromBits(0x3cdd67c9));
  float s = s2 * FloatFromBits(0x3dcccccd) + s1;
  return priority ? s : s * FloatFromBits(0x3f68ba2e);
}

void BuildCandidateAlt(PerchTargeting& t, const CandidateCtx& c, const TargetingView& v,
                       const LedgePathComponent& comp, uint32_t entityId, BuildQueries& q) {
  float rOut = t.RangeOuter * t.RangeOuter, rIn = t.RangeInner * t.RangeInner;
  float pOut = t.PriorityRangeOuter * t.PriorityRangeOuter, pIn = t.PriorityRangeInner * t.PriorityRangeInner;
  uint8_t kind = comp.Kind;
  bool flag21 = comp.Flags >> 21 & 1;
  bool priority = flag21 || (comp.Flags >> 20 & 1);
  if (kind == 5 && q.CustomBlocked(c.Entity)) return;
  Vec3 p = CtxVec(c, kCtxPos);
  bool same = c.TargetEntity && c.Entity == c.TargetEntity && c.Segment == c.TargetSegment;
  float horz = same ? t.HorzOuter : t.HorzInner;
  float up = same ? t.UpOuter : t.UpInner;
  float down = same ? t.DownOuter : t.DownInner;
  float oh, ov;
  if (q.TargetingOverride(c.Entity, &oh, &ov)) {
    float dh = same ? t.HorzOuter - t.HorzInner : 0.0f;
    float du = same ? t.UpOuter - t.UpInner : 0.0f;
    float dd = same ? t.DownOuter - t.DownInner : 0.0f;
    if (oh >= 0.0f) horz = oh * t.OverrideScale + dh;
    if (ov >= 0.0f) {
      up = ov * t.OverrideScale + du;
      down = ov * t.OverrideScale + dd;
    }
  }

  float dx = p.x - v.AltOrigin.x, dy = p.y - v.AltOrigin.y, dz = p.z - v.AltOrigin.z;
  const float* B = v.Basis;
  float sa = (dy * B[3] + dx * B[0]) + dz * B[6];
  float sb = (dy * B[4] + dx * B[1]) + dz * B[7];
  float sc = (dy * B[5] + dx * B[2]) + dz * B[8];
  float yaw = Atan2(sa, sc);
  float h = Len2Max(sc, sa);
  float pitch = Atan2(sb, h) * kNegDeg;
  if (fabs_bits(yaw * kDeg) > horz) return;
  if (!(pitch >= float(-sf(up)))) return;
  if (pitch > down) return;
  if (!(0.0f >= t.MinAimAngle)) {
    Vec3 n = Norm(p - v.Eye);
    if (!(AngleBetween(v.AimDir, n) >= t.MinAimAngle * kRad)) return;
  }
  float ex = p.x - v.Eye.x, ey = p.y - v.Eye.y, ez = p.z - v.Eye.z;
  float d2 = (ey * ey + ex * ex) + ez * ez;
  float outer = priority ? pOut : rOut, inner = priority ? pIn : rIn;
  if (d2 > (same ? outer : inner)) return;
  if (!(comp.Flags >> 3 & 1)) {
    Vec3 nrm = CtxVec(c, kCtxNormal);
    if ((nrm.x * dx + nrm.y * dy) + nrm.z * dz > 0.0f) return;
  }
  uint64_t cpl = q.CustomLaunch(c.Entity);
  if (!q.CustomLaunchPoint(p, cpl)) return;
  if (!(p.y >= v.MinHeight)) return;
  if (kind == 5) {
    Vec3 adjusted = p, d = CtxVec(c, kCtxDir);
    q.LedgeAdjust(adjusted, p, d);
    if (q.Blocked(p)) return;
  }
  Vec3 dir = Norm({dx, dy, dz});

  PerchRecord rec;
  std::memset(&rec, 0, sizeof rec);
  std::memcpy(reinterpret_cast<uint8_t*>(&rec) + offsetof(PerchRecord, LedgeData), &c.Ledge, sizeof c.Ledge);
  rec.Normal = CtxVec(c, kCtxNormal);
  rec.Dir = CtxVec(c, kCtxDir);
  rec.Target = p;
  rec.Adjusted = p;
  rec.Id = entityId;
  rec.Segment = c.Segment;
  rec.Dist = (dx * v.Facing.x + dy * v.Facing.y) + dz * v.Facing.z;
  rec.Facing = (dir.y * v.Facing.y + dir.x * v.Facing.x) + dir.z * v.Facing.z;
  rec.Kind = comp.Kind;
  rec.PathFlags[0] = comp.Flags;
  rec.PathFlags[1] = comp.Flags2;
  float score = PerchAltScore(rec, priority);
  rec.Selected = 1;
  rec.Score = score;
  rec.Type = kind == 5 ? 0x10 : kind == 0xa ? 0x14 : 2;
  if (!v.NoPriorityBonus && flag21) {
    score = score + 3.0f;
    rec.Score = score;
  }
  rec.BuildScore = score;
  q.Insert(rec);
}

}  // namespace msm2::launch
