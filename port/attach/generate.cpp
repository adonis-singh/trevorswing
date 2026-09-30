#include <cstring>
#include <utility>

#include "internal.h"

namespace msm2::attach {
using namespace detail;

namespace {

bool zeroish(float x) { return x == 0.0f || x != x; }
bool zero3(const float n[3]) { return zeroish(n[0]) && zeroish(n[1]) && zeroish(n[2]); }

// Robust (x, z) length with the operand order max(|a|, |b|), sum (s*a)^2 + (s*b)^2.
float len_ab(float a, float b) {
  float m = fmax_sse(fabs_bits(a), fabs_bits(b));
  float s = 1.0f / m;
  float x = a * s, y = s * b;
  float r = sqrt_ss(x * x + y * y) * m;
  return 0.0f < m ? r : 0.0f;
}

}  // namespace

// GenerateCandidates 0xf43170.
void generate_candidates(Hunter& h) {
  std::memset(h.queue, 0, sizeof h.queue);
  h.pending = 1;
  h.queueCount = 0;
  if (h.disabled) return;
  const SwingPointParameters& c = *h.cfg;

  // Ideal line: slope angle and length for this frame.
  float a0 = c.IdealAngleFall, lo = c.IdealAngleFallSpeedMin, hi = c.IdealAngleFallSpeedMax;
  if (h.dive) a0 = c.IdealAngleDive, lo = c.IdealAngleDiveSpeedMin, hi = c.IdealAngleDiveSpeedMax;
  const Vec3 vel = h.vel;
  float t1 = Ramp(vel.y, fneg_bits(hi), fneg_bits(lo));
  float fwd = c.IdealAngleForward;
  float x10 = (a0 - fwd) * (1.0f - t1) + fwd;
  float t2 = Ramp(h.heightAboveFloor, c.NearGroundDistanceMin, c.NearGroundDistanceMax);
  float base = c.NearGroundAngle < 0.0f ? fwd : c.NearGroundAngle;
  float slope0 = (x10 - base) * t2 + base;
  float speed = Len(vel);
  float al = Sat((fmax_sse((h.stick.y * h.velDirH.y + h.velDirH.x * h.stick.x) + h.stick.z * h.velDirH.z, 0.0f) -
                  F(0x3ecccccd)) *
                 F(0x3fe8ba30));
  float t3 = Ramp(speed, c.IdealAngleTurnSpeedMin, c.IdealAngleTurnSpeedMax);
  float w = (1.0f - al) * t3;
  float slope = (c.IdealAngleTurn - slope0) * w + slope0;
  float len = (c.IdealLineLengthTurn - c.IdealLineLengthForward) * w + c.IdealLineLengthForward;
  h.idealSlope = slope;
  h.idealLen = len;
  float x8, x10b = 0.0f;
  if (vel.y > 0.0f) {
    float g = Sat((vel.y - 1.0f) * F(0x3d430c31));
    x8 = g * 8.0f;
    x10b = g * -5.0f;
  } else {
    float base8 = h.dive ? c.LineLengthDiveTweak : c.LineLengthFallTweak;
    x8 = (1.0f - Ramp(vel.y, fneg_bits(c.LineLengthTweakSpeedMax), fneg_bits(c.LineLengthTweakSpeedMin))) * base8;
  }
  float hs = len_ab(vel.z, vel.x);
  float p = crt_powf(Sat((hs - 25.0f) * F(0x3d4ccccd)), F(0x3f333333));
  len = (fmax_sse(p * 10.0f, x8) + len) + h.lenTweak;
  slope = (t2 * x10b + slope) - t2 * h.angTweak;
  if (h.stickReversed) {
    len = fmin_sse(len, 20.0f);
    slope = fmax_sse(slope, 45.0f);
  }
  h.idealLen = len;
  h.idealSlope = slope;
  float sn, cs;
  crt_sincosf(slope * F(0x3c8efa35), &sn, &cs);
  h.idealH = cs * len;
  h.idealV = sn * len;
  const float H[3] = {h.hero[3][0], h.hero[3][1], h.hero[3][2]};
  const float E[3] = {H[0], H[1] + 1.0f, H[2]};
  const Vec3 ideal = h.ideal;
  const Vec3 iv = {h.idealH * ideal.x, h.idealH * ideal.y + h.idealV, h.idealH * ideal.z};
  const Vec3 idir = Norm(iv);
  h.angTravelIdeal = AngleBetween(h.velDirH, ideal) * F(0x42652ee0);

  for (uint32_t vi = 0; vi < h.volCount; vi++) {
    const VolumeRecord& v = h.vol[vi];
    Box B;
    std::memcpy(B.m, v.m, sizeof B.m);
    for (int r = 0; r < 3; r++) {
      for (int k = 0; k < 3; k++) B.inv[r][k] = v.inv[r][k];
      B.inv[r][3] = 0.0f;
    }
    B.inv[3][0] = 0.0f, B.inv[3][1] = 0.0f, B.inv[3][2] = 0.0f, B.inv[3][3] = 1.0f;
    for (int k = 0; k < 3; k++) B.half[k] = v.half[k];
    Face faces[6];
    build_faces(v, faces);
    const float halfDiag = len_ab(B.half[0], B.half[2]);
    const int nFaces = v.sixFaces ? 6 : 4 + (v.bottomFace != 0);

    for (int fi = 0; fi < nFaces; fi++) {
      if (v.onlyFace1 && fi != 1) continue;
      if (!v.bottomFace && fi == 4) continue;
      B.f = faces[fi];
      Face& f = B.f;
      Candidate close{}, ray{};
      const float hy = B.half[1];
      float relY = f.cw[1] - E[1];
      float relX = f.cw[0] - E[0];
      float relZ = f.cw[2] - E[2];
      if (!(relY + hy >= h.minDy)) continue;
      if (relY - hy > 50.0f) continue;
      if (len_ab(relZ, relX) - halfDiag > c.NarrowSearchRadius) continue;
      h.workSlope = h.idealSlope;
      h.workMinSlope = h.slopeMinAhead;
      h.workReach = h.idealH;
      bool behind = (relX * f.n[0] + relY * f.n[1]) + relZ * f.n[2] > 0.0f;
      const bool ceiling = fi >= 4;
      Vec3 D = ideal;
      bool test_ray;
      if (behind && fi < 4 && v.sixFaces) {
        for (int k = 0; k < 3; k++) {
          f.n[k] = fneg_bits(f.n[k]);
          f.nl[k] = fneg_bits(f.nl[k]);
          f.t[k] = fneg_bits(f.t[k]);
        }
        behind = false;
        test_ray = true;
      } else {
        close.behind = behind;
        ray.behind = behind;
        if (ceiling) {
          float dn = (f.n[1] * idir.y + f.n[0] * idir.x) + f.n[2] * idir.z;
          if (dn > F(0xba83126f)) {
            D = iv;
          } else {
            // Where the ideal line meets the ceiling plane.
            float num = ((E[1] - f.cw[1]) * f.n[1] + (E[0] - f.cw[0]) * f.n[0]) + (E[2] - f.cw[2]) * f.n[2];
            float t = num * (-1.0f / dn);
            float P[3] = {t * idir.x + E[0], t * idir.y + E[1], t * idir.z + E[2]};
            clamp_to_face(B, P, ray);
            float dist = Len({E[0] - ray.p[0], E[1] - ray.p[1], E[2] - ray.p[2]});
            if (!(dist >= h.idealLen * 0.75f)) {
              float dy = ray.p[1] - E[1];
              float q = (dy + h.heightAboveFloor) + 1.0f;
              float lim = fmin_sse(fmin_sse(q * 1.25f, q + 4.0f), h.idealLen);
              if (lim > dist) {
                float hh = sqrt_ss(fmax_sse(lim * lim - dy * dy, 0.0f));
                float hx = hh * ideal.x, hz = hh * ideal.z;
                D = {hx * F(0x3f8ccccd), (hh * ideal.y + dy) * F(0x3f8ccccd), hz * F(0x3f8ccccd)};
                float m = fmax_sse(fabs_bits(D.z), fabs_bits(D.x));
                float r = sqrt_ss((((hz * hz) + (hx * hx)) * F(0x3f9ae148)) / m / m) * m;
                float ang = Atan2(D.y, 0.0f < m ? r : 0.0f);
                float ws = h.workSlope;
                h.workSlope = fmin_sse(ws - (ws * F(0x3ea8f5c3) - ang * F(0x419742c7)), ws);
                float wr = h.workReach;
                h.workReach = fmax_sse((hh - wr) * F(0x3ea8f5c3) + wr, wr);
              }
            }
          }
        }
        test_ray = !behind;
      }
      bool rayHit = false;
      if (test_ray) {
        float dn = (D.x * f.n[0] + D.y * f.n[1]) + D.z * f.n[2];
        if (!(dn > F(0xba83126f))) {
          float num = ((E[1] - f.cw[1]) * f.n[1] + (E[0] - f.cw[0]) * f.n[0]) + (E[2] - f.cw[2]) * f.n[2];
          float t = num * (-1.0f / dn);
          float P[3] = {D.x * t + E[0], D.y * t + E[1], D.z * t + E[2]};
          clamp_to_face(B, P, ray);
          rayHit = true;
        }
      }
      float reach = h.workReach;
      if (rayHit) reach = fmin_sse(len_ab(E[2] - ray.p[2], E[0] - ray.p[0]), reach);
      float r = !behind ? reach : 0.5f;
      float Pc[3] = {ideal.x * r + E[0], ideal.y * r + E[1], ideal.z * r + E[2]};
      clamp_to_face(B, Pc, close);
      if (!rayHit) {
        float dx = close.p[0] - E[0], dz = close.p[2] - E[2];
        float m = fmax_sse(fmax_sse(fabs_bits(dz), 0.0f), fabs_bits(dx));
        if (m > 0.0f) {
          float s = 1.0f / m;
          float x = s * dx, z = s * dz;
          float k = 1.0f / sqrt_ss(z * z + x * x);
          dx = k * x, dz = k * z;
        }
        if (!((ideal.y * 0.0f + ideal.x * dx) + ideal.z * dz >= 0.2f)) continue;
      }
      float ms = min_slope_for_direction(h, close);
      h.workMinSlope = ms;
      h.workSlope = fmax_sse(ms + 2.0f, h.workSlope);
      if (!ceiling) {
        refine_side(h, B, close);
        if (rayHit) refine_side(h, B, ray);
      } else {
        refine_ceiling(h, B, close);
        if (rayHit) refine_ceiling(h, B, ray);
      }
      Candidate cand = close;
      if (rayHit) blend_ray_and_closest(h, E, close, ray, cand);
      if (!within_reach(h, cand)) continue;

      // Drop face/edge normals whose outward probe point lies in another volume.
      const int exclude = v.sixFaces ? int(vi) : -1;
      int kept = 0;
      for (int ni = 0; ni < 2; ni++) {
        float* n = cand.n[ni];
        if (zero3(n)) continue;
        float q[3] = {n[0] + cand.p[0], (cand.p[1] - cand.lift) + n[1], n[2] + cand.p[2]};
        if (point_near_other_volume(h, q, exclude)) {
          n[0] = n[1] = n[2] = 0.0f;
        } else {
          float keep[3] = {n[0], n[1], n[2]};
          n[0] = n[1] = n[2] = 0.0f;
          std::memcpy(cand.n[kept], keep, sizeof keep);
          kept++;
        }
      }
      if (kept == 0) continue;
      if (check_attach(h, cand, ceiling) != 3) continue;
      if (v.anchorMode) {
        float p0[3] = {cand.p[0], cand.p[1], cand.p[2]};
        float lift = cand.lift;
        std::memcpy(cand.p, v.anchor, sizeof cand.p);
        cand.lift = 0.0f;
        if (check_attach(h, cand, ceiling) != 3) continue;
        std::memcpy(cand.p, p0, sizeof p0);
        cand.lift = lift;
      }
      const float lift = cand.lift;
      const float P[3] = {cand.p[0], cand.p[1], cand.p[2]};
      bool dup = false;
      for (uint32_t i = 0; i < h.queueCount; i++) {
        const QueueRecord& q = h.queue[i];
        float dy = (q.lift + q.p[1]) - P[1], dx = q.p[0] - P[0], dz = q.p[2] - P[2];
        if (!((dy * dy + dx * dx) + dz * dz >= F(0x3c23d70a))) {
          dup = true;
          break;
        }
      }
      if (dup) continue;

      // Occlusion: segment from the attach point (edge push and lift removed) to above the hero.
      float sdy = H[1] - P[1], sdz = H[2] - P[2], sdx = H[0] - P[0];
      float sm = fmax_sse(fmax_sse(fabs_bits(sdz), fabs_bits(sdy)), fabs_bits(sdx));
      float ss = 1.0f / sm;
      float sz = sdz * ss, sx = sdx * ss, sy = sdy * ss;
      float t = -1.0f;
      const float end[3] = {H[0], H[1] + 1.0f, H[2]};
      float start[3] = {P[0] - cand.offset[0], (P[1] - lift) - cand.offset[1], P[2] - cand.offset[2]};
      bool blocked = segment_hits_other_volume(h, end, start, &t, exclude);
      if (blocked) {
        float segLen = sqrt_ss((sx * sx + sy * sy) + sz * sz) * sm;
        float rem = (0.0f < sm ? segLen : 0.0f) * (1.0f - t);
        if (!(t >= 0.25f) && !(rem >= 2.0f)) {
          blocked = false;
        } else if (!(t >= F(0x3f59999a)) && !(rem >= 10.0f) && !ceiling) {
          // Partly blocked side face: move the point up the face and test again.
          float up = fmin_sse(hy - cand.v, 5.0f);
          float py = up * B.m[1][1] + cand.p[1];
          cand.v = up + cand.v;
          float pz = up * B.m[1][2] + cand.p[2];
          float px = up * B.m[1][0] + cand.p[0];
          cand.p[0] = px, cand.p[1] = py, cand.p[2] = pz;
          start[0] = px - cand.offset[0];
          start[1] = (py - cand.lift) - cand.offset[1];
          start[2] = pz - cand.offset[2];
          blocked = segment_hits_other_volume(h, end, start, &t, exclude);
        }
      }
      LogRecord& L = h.log[h.logCount];
      std::memcpy(L.n, cand.n, sizeof L.n);
      std::memcpy(L.p, cand.p, sizeof L.p);
      L.blocked = blocked;
      L.zero59 = 0;
      std::memcpy(L.anchor, v.anchor, sizeof L.anchor);
      L.anchorMode = v.anchorMode;
      if (blocked) continue;

      // Put the normal most perpendicular to the ideal direction first.
      int best = 0;
      float bestD = F(0x7149f2ca);
      for (int ni = 0; ni < 3; ni++) {
        const float* n = cand.n[ni];
        if (zero3(n)) continue;
        float d = fabs_bits((n[0] * ideal.x + n[1] * ideal.y) + n[2] * ideal.z);
        if (!(d >= bestD)) best = ni, bestD = d;
      }
      std::swap(cand.n[0], cand.n[best]);
      const float sc = score(h, cand, ceiling);

      QueueRecord* q;
      if (h.queueCount < 16) {
        q = &h.queue[h.queueCount++];
      } else {
        for (int i = 0; i < int(h.queueCount) - 1; i++)
          if (h.queue[i + 1].score > h.queue[i].score) std::swap(h.queue[i], h.queue[i + 1]);
        q = &h.queue[h.queueCount - 1];
        if (!(sc > q->score)) continue;
        std::memset(q, 0, sizeof *q);
      }
      if (!swing_clears_floor(h, cand, ceiling)) {
        h.queueCount--;
        h.log[h.logCount].blocked = 1;
        continue;
      }
      q->volId = v.id;
      q->p[0] = cand.p[0], q->p[1] = cand.p[1] - cand.lift, q->p[2] = cand.p[2];
      std::memcpy(q->n, cand.n[0], sizeof q->n);
      q->lift = cand.lift;
      std::memcpy(q->offset, cand.offset, sizeof q->offset);
      q->anchorMode = v.anchorMode;
      std::memcpy(q->anchor, v.anchor, sizeof q->anchor);
      q->score = sc;
      q->reject = 0;
      if (sc > 0.0f) h.logCount += h.logCount < 0x7f;
    }
  }
}

}  // namespace msm2::attach
