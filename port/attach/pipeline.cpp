#include <cstring>

#include "internal.h"

namespace msm2::attach {
using namespace detail;

namespace {

// Norm(a x b), components computed as in 0xf423e0's inline cross products.
Vec3 norm_cross(const float a[4], const float b[4]) {
  return Norm({a[1] * b[2] - b[1] * a[2], a[2] * b[0] - b[2] * a[0], b[1] * a[0] - a[1] * b[0]});
}

}  // namespace

int query_volumes(const Hunter& h, const VolumeDatabase& db, const SwingVolume** out) {
  const float H[3] = {h.hero[3][0], h.hero[3][1], h.hero[3][2]};
  return db.query(H, h.cfg->BroadSearchRadius + 3.0f, out, 0x600);
}

// GatherVolumes 0xf423e0.
void gather_volumes(Hunter& h, const SwingVolume* const* found, int count) {
  h.volCount = 0;
  h.noNearVolume = 1;
  if (h.disabled) return;
  const SwingPointParameters& c = *h.cfg;
  const float Hx = h.hero[3][0], Hy = h.hero[3][1], Hz = h.hero[3][2];
  std::memset(h.gridCount, 0, sizeof h.gridCount);
  h.planeX[0] = Hx - 0.5f * c.BroadSearchRadius;
  h.planeX[1] = Hx;
  h.planeX[2] = 0.5f * c.BroadSearchRadius + Hx;
  h.planeZ[0] = Hz - 0.5f * c.BroadSearchRadius;
  h.planeZ[1] = Hz;
  h.planeZ[2] = 0.5f * c.BroadSearchRadius + Hz;
  const float lowTop = fmin_sse(h.minDy - 2.0f, 4.0f);
  const float nearTop = -2.0f - Sat((h.vel.y - -30.0f) * F(0x3d088889)) * 8.0f;

  for (int i = 0; i < count; i++) {
    const SwingVolume* s = found[i];
    if (!s || h.volCount >= 128) continue;
    const float hx = s->half[0], hy = s->half[1], hz = s->half[2];
    const float Tx = s->m[3][0], Ty = s->m[3][1], Tz = s->m[3][2];
    const float dx = Tx - Hx, dz = Tz - Hz;
    const float hd = len_ab(hz, hx);
    const float dist = len_ab(dz, dx);
    if (dist > hd + c.BroadSearchRadius) continue;
    if (!(fmin_sse(fmin_sse(fabs_bits(hz), fabs_bits(hy)), fabs_bits(hx)) >= F(0x3a83126f))) continue;
    float dirX, dirZ;
    dir_xz(dx, dz, &dirX, &dirZ);
    const float yrel = Ty - Hy;
    const float top = hy + yrel;
    if (h.noNearVolume && top > nearTop) {
      float along = fmax_sse(dirZ * h.velDirH.z + dirX * h.velDirH.x, 0.0f);
      if (!(dist >= (along * (c.NarrowSearchRadius - 28.0f) + 33.0f) + hd)) h.noNearVolume = 0;
    }
    const Vec3 I = h.ideal;
    float ahead = ((((I.y * hd + Ty) - Hy) * I.y + ((I.x * hd + Tx) - Hx) * I.x) + ((I.z * hd + Tz) - Hz) * I.z);
    if (!(ahead >= 0.0f) && dist > hd + 5.0f) continue;
    if (!(top >= lowTop)) continue;
    if (yrel - hy > c.IdealLineLengthForward + c.IdealLineLengthForward) continue;

    const uint32_t n = h.volCount;
    VolumeRecord& v = h.vol[n];
    const uint8_t fl = uint8_t(s->flags);
    v.id = s->id;
    std::memcpy(v.half, s->half, sizeof v.half);
    std::memcpy(v.half2, s->half, sizeof v.half2);
    std::memcpy(v.m, s->m, sizeof v.m);
    v.onlyFace1 = (fl >> 1) & 1;
    v.bottomFace = (fl & kAttachToBottom) && !v.onlyFace1;
    v.sixFaces = (fl & kAttachToInterior) && !v.onlyFace1;
    v.component = (fl >> 2) & 1;
    v.index = n;
    if (0.0f > v.m[1][1]) {
      for (int k = 0; k < 4; k++) v.m[0][k] = -1.0f * v.m[0][k], v.m[1][k] = -1.0f * v.m[1][k];
    }
    v.anchorMode = (fl >> 3) & 1;
    const float ax = s->anchor[0], ay = s->anchor[1], az = s->anchor[2];
    const float (*m)[4] = s->m;
    v.anchor[1] = (az * m[2][1] + ax * m[0][1]) + (ay * m[1][1] + m[3][1]);
    v.anchor[2] = (az * m[2][2] + ax * m[0][2]) + (ay * m[1][2] + m[3][2]);
    v.anchor[0] = (az * m[2][0] + ax * m[0][0]) + (ay * m[1][0] + m[3][0]);

    const float L = Len({v.m[1][0], v.m[1][1], v.m[1][2]});
    v.half[1] = L * v.half[1];
    const float inv = 1.0f / L;
    v.half2[1] = L * v.half2[1];
    for (int k = 0; k < 4; k++) v.m[1][k] = inv * v.m[1][k];
    if (F(0x3b03126f) > v.half[0]) {
      Vec3 r = norm_cross(v.m[1], v.m[2]);
      v.m[0][0] = r.x, v.m[0][1] = r.y, v.m[0][2] = r.z, v.m[0][3] = 0.0f;
    }
    if (F(0x3b03126f) > v.half[2]) {
      Vec3 r = norm_cross(v.m[0], v.m[1]);
      v.m[2][0] = r.x, v.m[2][1] = r.y, v.m[2][2] = r.z, v.m[2][3] = 0.0f;
    }
    Mat4 M;
    std::memcpy(&M, v.m, sizeof M);
    const Mat4 Mi = InverseRigid(M);
    std::memcpy(v.inv, &Mi, sizeof v.inv);

    // Insert into every XZ cell the volume's bounding square overlaps (cells split at planeX/planeZ).
    const float xR = Tx + hd, xL = Tx - hd, zR = Tz + hd, zL = Tz - hd;
    for (int xi = 0; xi < 4; xi++) {
      const float xlo = xi == 0 ? F(0xf149f2ca) : h.planeX[xi - 1];
      const float xhi = xi == 3 ? F(0x7149f2ca) : h.planeX[xi];
      if (!(xR > xlo) || !(xL < xhi)) continue;
      for (int zi = 0; zi < 4; zi++) {
        const float zlo = zi == 0 ? F(0xf149f2ca) : h.planeZ[zi - 1];
        const float zhi = zi == 3 ? F(0x7149f2ca) : h.planeZ[zi];
        if (!(zR > zlo) || !(zL < zhi)) continue;
        const int cell = xi * 4 + zi;
        h.grid[cell][h.gridCount[cell]++] = &v;
      }
    }
    h.volCount++;
  }
}

// IssuePotentialValidationTests 0xf49a60.
void issue_line_tests(Hunter& h, LineTestService& lines) {
  const float from[3] = {h.hero[3][0], h.hero[3][1] + 1.5f, h.hero[3][2]};
  for (uint32_t i = 0; i < h.queueCount; i++) {
    QueueRecord& q = h.queue[i];
    const float tx = q.p[0] - q.offset[0], ty = q.p[1] - q.offset[1], tz = q.p[2] - q.offset[2];
    auto inf_or_nan = [](float x) { return (__builtin_bit_cast(uint32_t, x) & 0x7f800000u) == 0x7f800000u; };
    if (inf_or_nan(tx) || inf_or_nan(ty) || inf_or_nan(tz)) continue;
    const Vec3 d = {tx - from[0], ty - from[1], tz - from[2]};
    const float L = Len(d);
    const float Lc = fmax_sse(fmin_sse(L - 1.0f, 4.0f), L - 3.0f);
    const Vec3 e = SetLen(d, Lc);
    const float to[3] = {e.x + from[0], e.y + from[1], e.z + from[2]};
    q.handle = lines.issue(from, to);
  }
}

// SelectBest 0xf4a540.
void select_best(Hunter& h, const LineTestService& lines) {
  std::memset(&h.selected, 0, sizeof h.selected);
  for (uint32_t i = 0; i < h.queueCount; i++) {
    h.queue[i].clear = !lines.hit(h.queue[i].handle);
    h.queue[i].handle = kNoLineTest;
  }
  for (uint32_t i = 0; i < h.queueCount; i++) {
    const QueueRecord& q = h.queue[i];
    if (!q.clear || h.selected.score >= q.score || q.reject) continue;
    h.selected = q;
    h.selected.clear = 1;
  }
  h.pending = 0;
}

}  // namespace msm2::attach
