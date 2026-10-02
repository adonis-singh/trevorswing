#include "msm2/launch_select.h"

#include <cmath>

namespace msm2::launch {

uint32_t CollectSwept(PerchRecord* const* ranked, uint32_t n, PerchRecord* out, uint32_t max, bool debugHits,
                      SweepQueries& q) {
  uint32_t count = 0;
  out->Type = 0;
  for (uint32_t k = 0; k < n; k++) {
    PerchRecord& r = *ranked[k];
    r.Valid = 0;
    if (count >= max) continue;
    bool ok = true, any = false;
    for (int i = 0; i < 16 && ok; i++) {
      if (!q.Ready(r.Sweeps[i])) continue;
      uint64_t res = q.Result(r.Sweeps[i]);
      r.Sweeps[i] = 0xffff;
      any = true;
      uint8_t f = r.SweepFlags[i];
      if (f & 8) {
        if (res && q.HitKind(res) == 0x40) ok = false;
        continue;
      }
      if (!res) {
        if (f & 4) ok = false;
        continue;
      }
      if (f & 4) continue;
      const CollHitInfo* h = q.Hit(res);
      if (h && ((uint32_t)(h->Index & 0x7ff) << 20 | (h->Serial & 0xfffff)) == r.Id) continue;
      if (!(f & 1)) ok = false;
      r.SweepFlags[i] = f | 2;
      r.NoAnim = 1;
      if (debugHits) q.HitPos(res);
    }
    if (!ok || !any) continue;
    r.Valid = 1;
    out[count++] = r;
  }
  return count;
}

void Resolve(PerchTargeting& t, uint32_t frame, bool debugHits, SweepQueries& q) {
  if (t.IssueFrame == 0 || t.IssueFrame == frame) return;
  uint32_t n = t.Count < 8 ? t.Count : 8;
  t.Found = 0;
  t.IssueFrame = 0;
  PerchRecord out[10];
  uint32_t count = CollectSwept(t.Ranked, n, out, 10, debugHits, q);
  for (uint32_t i = 0; i < count; i++) {
    uint64_t res = q.Result(out[i].AimSweep);
    out[i].AimSweep = 0xffff;
    if (!res) continue;
    Vec3 p = q.HitPos(res);
    float dx = p.x - out[i].Target.x, dz = p.z - out[i].Target.z;
    float ax = std::fabs(dx), az = std::fabs(dz);
    float m = az > ax ? az : ax;
    float inv = 1.0f / m;
    float a = inv * dz, b = inv * dx;
    float len = std::sqrt(a * a + b * b) * m;
    float d = 0.0f < m ? len : 0.0f;
    float s = (d - 2.0f) * 0.5f;
    s = s > 0.0f ? s : 0.0f;
    s = s < 1.0f ? s : 1.0f;
    out[i].Score = (std::sqrt(s) * s * 0.25f + 0.75f) * out[i].Score;
  }
  int best = -1;
  float bestScore = -1e30f;
  for (uint32_t i = 0; i < count; i++) {
    float x = out[i].Score;
    if (x > bestScore) best = (int)i;
    bestScore = x > bestScore ? x : bestScore;
  }
  bool found = best != -1;
  if (found) t.Target = out[best];
  t.Target.Selected = found;
  t.Found = found;
}

const PerchRecord* ResolvedTarget(PerchTargeting& t, uint32_t frame, bool debugHits, SweepQueries& q) {
  Resolve(t, frame, debugHits, q);
  return t.Target.Selected ? &t.Target : nullptr;
}

void LockTarget(PerchTargeting& t) {
  if (!t.Target.Selected) return;
  t.LockId = t.Target.Id;
  t.Lock = 1;
  t.LockF94 = 0.5f;
}

void SetLockDelay(PerchTargeting& t, float v) {
  t.LockReady = !(v > 0.0f);
  t.LockDelay = t.LockReady ? -1.0f : v;
}

}  // namespace msm2::launch
