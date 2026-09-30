// Hero::SwingCollider: issue (0x14686c0) and result reads (0x14684c0, 0x1468470, 0x1467aa0).
#include "msm2/attach_collider.h"

#include "internal.h"

namespace msm2::attach {

using namespace detail;

namespace {

// 0x1467270 IssueWallPlantTests: 3x3 one-metre rays along Norm(vel), offset sideways by -0.35, 0, 0.35
// and vertically by 1.25 + (-0.65, 0, 0.65) from the hero position.
void issue_wall_plant(SwingCollider& c, const ColliderInput& in, CollisionQueries& q) {
  c.wallPending = in.wallPlant;
  if (!in.wallPlant) return;
  const Vec3& H = in.heroPos;
  const float y0 = H.y + 1.25f;
  const Vec3 n = Norm(in.vel);
  float u = fneg_bits(n.x), w = n.z;
  const float m = fmax_sse(fmax_sse(fabs_bits(u), 0.0f), fabs_bits(n.z));
  if (m > 0.0f) {
    const float s = 1.0f / m;
    const float a = u * s, b = s * n.z;
    const float t = 1.0f / sqrt_ss(b * b + a * a);
    u = a * t, w = b * t;
  }
  for (uint32_t i = 0; i < 3; i++) {
    const float a = float(i) * 0.35f - 0.35f;
    const float z0 = u * a + H.z, x0 = w * a + H.x;
    const float ez = n.z + z0, ex = x0 + n.x;
    for (uint32_t j = 0; j < 3; j++) {
      const float y = (float(j) * 0.65f - 0.65f) + y0;
      c.wallHandle[3 * i + j] = q.issue_ray({x0, y, z0}, {ex, n.y + y, ez});
    }
  }
}

// 0x1466cd0 IssueLookAheadTests: seven 40 m sweeps fanned from +16 to -16 degrees around the horizontal
// velocity (radius 0.65 in the middle, 0.2 otherwise), then 40 m side sweeps both ways at 2, 4, 6, 8 m.
void issue_look_ahead(SwingCollider& c, const ColliderInput& in, CollisionQueries& q) {
  Vec3 d = {in.vel.x, 0.0f, in.vel.z};
  const float m = fmax_sse(fabs_bits(d.x), fmax_sse(fabs_bits(d.z), 0.0f));
  if (m > 0.0f) {
    const float s = 1.0f / m;
    const float z = s * d.z, x = s * d.x;
    const float t = 1.0f / sqrt_ss(x * x + z * z);
    d.x = t * x, d.z = t * z;
  }
  const Vec3 up = {0.0f, 1.0f, 0.0f};
  Vec3 r = Rotate(d, AxisAngle(up, F(0x3e8efa35)));
  const Quat step = AxisAngle(up, F(0xbdbea2f2));
  const Vec3 O = {in.heroPos.x, in.heroPos.y + 1.2f, in.heroPos.z};
  for (int i = 0; i < 7; i++) {
    const Vec3 to = {40.0f * r.x + O.x, O.y + 40.0f * r.y, O.z + 40.0f * r.z};
    c.aheadHandle[i] = q.issue_sweep(O, to, i == 3 ? 0.65f : 0.2f);
    r = Rotate(r, step);
  }

  float sx = d.z, sz = fneg_bits(d.x);
  const float ms = fmax_sse(fabs_bits(d.z), fmax_sse(fabs_bits(sz), 0.0f));
  if (ms > 0.0f) {
    const float s = 1.0f / ms;
    const float a = s * sz, b = s * d.z;
    const float t = 1.0f / sqrt_ss(b * b + a * a);
    sz = t * a, sx = t * b;
  }
  c.side = {sx, 0.0f, sz};
  for (uint32_t i = 1; i <= 4; i++) {
    const float k = float(i) + float(i);
    const Vec3 from = {d.x * k + O.x, k * d.y + O.y, d.z * k + O.z};
    const Vec3 off = {40.0f * c.side.x, 40.0f * c.side.y, 40.0f * c.side.z};
    c.sideHandleA[i - 1] = q.issue_sweep(from, from + off, 0.2f);
    c.sideHandleB[i - 1] = q.issue_sweep(from, from - off, 0.2f);
  }
}

// 0x14678c0: once the pending line test is ready, fraction and hit; the blocked timer runs while the
// line is cut short (fraction < 0.1 or hit distance < 2 + 2*Sat((len - 5)/11)).
void read_line(SwingCollider& c, float dt, CollisionQueries& q) {
  if (!(0.0f > c.lineFraction) || !q.ready(c.lineHandle)) return;
  CollisionQueries::Hit hit;
  Vec3 pos = {0.0f, 0.0f, 0.0f};
  if (q.result(c.lineHandle, &hit)) {
    c.lineFraction = hit.fraction;
    pos = hit.pos;
  } else {
    c.lineFraction = 1.0f;
  }
  c.lineHit = pos;
  const float len = Len(c.lineFrom - c.lineTo);
  const float k = Sat((len - 5.0f) * F(0x3dba2e8c));
  if (!(c.lineFraction >= 0.1f) || !(c.lineFraction * len >= (k + k) + 2.0f))
    c.lineBlockedTime = dt + c.lineBlockedTime;
  else
    c.lineBlockedTime = 0.0f;
}

void read_sweep(uint32_t& handle, float& dist, Vec3& pos, Vec3& normal, const ColliderInput& in,
                CollisionQueries& q) {
  dist = 40.0f;
  pos = {0.0f, 0.0f, 0.0f};
  normal = {0.0f, 0.0f, 0.0f};
  CollisionQueries::Hit hit;
  if (!q.result(handle, &hit)) return;
  dist = len_ab(hit.pos.z - in.ownerZ, hit.pos.x - in.ownerX);
  pos = hit.pos;
  normal = hit.normal;
}

// 0x1467590: every sweep handle is read (and consumed) each update.
void read_sweeps(SwingCollider& c, const ColliderInput& in, CollisionQueries& q) {
  for (int i = 0; i < 7; i++) read_sweep(c.aheadHandle[i], c.aheadDist[i], c.aheadHit[i], c.aheadNormal[i], in, q);
  for (int i = 0; i < 4; i++) {
    read_sweep(c.sideHandleA[i], c.sideDistA[i], c.sideHitA[i], c.sideNormalA[i], in, q);
    read_sweep(c.sideHandleB[i], c.sideDistB[i], c.sideHitB[i], c.sideNormalB[i], in, q);
  }
}

Vec3 cross(const Vec3& a, const Vec3& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

}  // namespace

void collider_issue(SwingCollider& c, const ColliderInput& in, CollisionQueries& q) {
  issue_wall_plant(c, in, q);
  c.lineFrom = {in.heroPos.x, in.heroPos.y + 2.0f, in.heroPos.z};
  c.lineTo = in.attach;
  c.lineFraction = -1.0f;
  c.lineHandle = q.issue_ray(c.lineFrom, c.lineTo);
  issue_look_ahead(c, in, q);
}

void collider_update(SwingCollider& c, float dt, const ColliderInput& in, CollisionQueries& q) {
  const float mover = Len(in.moverVel), swing = Len(in.vel);
  if (!(mover >= 2.0f) && !(mover >= swing * 0.25f) && swing > 2.0f && in.timeInState > 0.5f)
    c.stuckTime = dt + c.stuckTime;
  else
    c.stuckTime = 0.0f;
  read_line(c, dt, q);
  read_sweeps(c, in, q);
}

bool collider_line_broken(SwingCollider& c, float dt, CollisionQueries& q) {
  read_line(c, dt, q);
  return !(0.05f >= c.stuckTime) || !(0.1f >= c.lineBlockedTime);
}

// Per grid point: mean of the unit normals of the (up to four) triangles it forms with its row and
// column neighbours; the result is the normalized mean over the nine points.
bool collider_wall_hit(SwingCollider& c, CollisionQueries& q, Vec3* normal) {
  if (!c.wallPending) return false;
  c.wallPending = 0;
  Vec3 P[9];
  for (int k = 0; k < 9; k++) {
    CollisionQueries::Hit hit;
    if (!q.result(c.wallHandle[k], &hit)) return false;
    P[k] = hit.pos;
  }
  Vec3 acc = {0.0f, 0.0f, 0.0f};
  for (int r = 0; r < 3; r++)
    for (int col = 0; col < 3; col++) {
      const int k = 3 * r + col;
      const Vec3& p = P[k];
      Vec3 N = {0.0f, 0.0f, 0.0f};
      int n = 0;
      if (r < 2) {
        if (col < 2) {
          N = Norm(cross(Norm(P[k + 1] - p), Norm(P[k + 3] - p)));
          n = 1;
        }
        if (col != 0) {
          N = N + Norm(cross(Norm(P[k + 3] - p), Norm(P[k - 1] - p)));
          n++;
        }
      }
      if (r != 0) {
        if (col != 0) {
          N = N + Norm(cross(Norm(P[k - 1] - p), Norm(P[k - 3] - p)));
          n++;
        }
        if (col < 2) {
          N = N + Norm(cross(Norm(P[k - 3] - p), Norm(P[k + 1] - p)));
          n++;
        }
      }
      const float w = 1.0f / float(n);
      acc = {w * N.x + acc.x, w * N.y + acc.y, w * N.z + acc.z};
    }
  const float w = 1.0f / 9.0f;
  *normal = Norm({w * acc.x, w * acc.y, w * acc.z});
  return true;
}

}  // namespace msm2::attach
