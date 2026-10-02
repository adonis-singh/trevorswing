#include <cfloat>
#include <cmath>
#include <stdexcept>

#include "msm2/launch_gather.h"
#include "msm2/launch_snap.h"
#include "msm2/math.h"
#include "msm2/zip_perch.h"

namespace msm2::launch {

using ledge::CurveXform;
using ledge::Entry;

namespace {

constexpr float kPi = FloatFromBits(0x40490fdb);
constexpr float kNextReach = 0.5f;           // .data 0x99c9ad8
constexpr float kFacing = 0.075f;            // .data 0x99c9a58
constexpr uint64_t kQueryMask = 0x2f1;       // .data 0xb1f8b60
constexpr float kStraight = FloatFromBits(0x3f7be76d);  // 0.984
constexpr float kNear = 0.0625f;
constexpr float kMinExtra = FloatFromBits(0x38d1b717);  // 1e-4
constexpr int kCandidates = 0x80;

float Dot(const Vec3& a, const Vec3& b) { return (a.y * b.y + a.x * b.x) + a.z * b.z; }

const CurveXform* Resolve(SnapWorld& w, uint64_t h) {
  Vec3 o;
  return w.resolve(h, &o);
}

// The callers read the transform's curve without a null or type check.
const CurveXform& Path(const CurveXform* x) {
  if (!x || x->f5c >> 24 != 4) throw std::logic_error("ledge walk: handle without a LedgePath transform");
  return *x;
}

LedgeWalkComp& Comp(SnapWorld& w, uint64_t h) {
  LedgeWalkComp* c = w.Component(h);
  if (!c) throw std::logic_error("ledge walk: path without a LedgePath component");
  return *c;
}

// 0x429df0: the curve tangent at t through the rotation of x.m.
Vec3 TangentWorld(const CurveXform& x, float t) {
  const Vec3 l = ledge::Tangent(x.curve, t);
  const Vec4* r = x.m.r;
  return {(l.y * r[1].x + l.x * r[0].x) + l.z * r[2].x, (l.y * r[1].y + l.x * r[0].y) + l.z * r[2].y,
          (l.y * r[1].z + l.x * r[0].z) + l.z * r[2].z};
}

// 0x310ec80: arc length of the whole curve.
float Total(const ledge::Curve& c) { return c.samples ? c.samples[c.nsamples - 1] : 0.0f; }

// 0x310ea70(c, t, 0): arc length from t to the end.
float Remaining(const ledge::Curve& c, float t) { return Total(c) - zip::CurveArcAt(c, t, false, 0x40); }

float ArcAt(const ledge::Curve& c, float t) { return zip::CurveArcAt(c, t, false, 0x40); }

struct Best {
  uint64_t handle = 0;
  float t = 0.0f;
  Vec3 point{}, side{};
  uint8_t flag = 0;
};

// 0xf9e500 LedgePathHunter::GetBestLedgePathFromAllPaths(P, along, perp, dyMin, dyMax, &q, anyFacing, byT,
// basis, out, dirOverride, own).
bool BestLedgePath(const Vec3& P, float along, float perp, float dyMin, float dyMax, uint64_t q, bool anyFacing,
                   bool byT, const Mat4& basis, Best* out, const Vec3* dirOverride, uint64_t own, SnapWorld& w) {
  const float top = P.y + dyMax;
  const float cy = ((P.y + dyMin) + top) * 0.5f;
  const float hh = top - cy;
  const ledge::Sphere s{{P.x, cy, P.z},
                        float(sqrt_ss(fmax_sse(((hh * hh) + along * along) + perp * perp, 0.0f)))};
  const CurveXform* cands[kCandidates];
  const int n = w.Candidates(s, cands, kCandidates);
  const Vec3 F{basis.r[2].x, basis.r[2].y, basis.r[2].z};
  float bestDist = FLT_MAX, bestDy = FLT_MAX, bestDot = -1000.0f;
  bool found = false;
  for (int i = 0; i < n; i++) {
    const CurveXform& X = *cands[i];
    if (X.f5c & 0x1000) continue;
    const uint64_t h = w.Entity(X);
    if (!h) continue;
    const LedgeWalkComp* comp = w.Component(h);
    if (!comp) continue;
    if (h == own) continue;
    if (q != 0 && (comp->Flags & q & kQueryMask) != (q & kQueryMask)) continue;
    float t, dist;
    const Vec3 pt = ledge::ClosestSplineWorld(X, P, &t, &dist, 4);
    const Vec3 W = TangentWorld(X, t);
    const float dx = pt.x - P.x, dy = pt.y - P.y, dz = pt.z - P.z;
    const float qq = (W.y * W.y + W.x * W.x) + W.z * W.z;
    const float div = ((W.y * dy + W.x * dx) + W.z * dz) / qq;
    const float k = fabs_bits(qq) > 1e-15f ? div : 0.0f;
    const Vec3 a{W.x * k, W.y * k, W.z * k};
    if (!(Len(a) < along)) continue;
    if (!(Len({dx - a.x, -a.y, dz - a.z}) < perp)) continue;
    if (!(dy > dyMin) || !(dy < dyMax)) continue;
    Entry R{};
    ledge::SetRef(R, h, t, 0, nullptr, w);
    const Vec3& S = R.side;
    const float dotFwd = (S.y * F.y + F.x * S.x) + F.z * S.z;
    const XZ dn = NormXZ_MaxZ0X(dx, dz);
    const float nx = float(dn.x), nz = float(dn.z);
    const float dotS = nx * S.x + nz * S.z;
    const float dotF = nx * F.x + nz * F.z;
    const bool bit2 = (comp->Flags >> 2) & 1;
    const bool any = q == 0 || anyFacing;
    const bool condA = dotFwd < kFacing || bit2 || any;
    const bool condB = dotF > kFacing || any;
    const bool condC = dotS < -kFacing || bit2 || any;
    if (!condA || !condB || !condC) continue;
    uint8_t flag = (bit2 || q == 0) ? dotFwd >= 0.0f : 0;
    if (byT) flag = t >= 0.5f;
    bool better = bestDist > dist;
    if (fabs_bits(dy - bestDy) > 0.5f) better = fabs_bits(bestDy) > fabs_bits(dy);
    float dotO = bestDot;
    if (dirOverride) {
      const float sg = flag == 0 ? 1.0f : -1.0f;
      const Vec3& o = *dirOverride;
      dotO = ((sg * W.y) * o.y + (sg * W.x) * o.x) + (sg * W.z) * o.z;
      better = dotO > bestDot;
    }
    if (!better) continue;
    bestDist = dist;
    bestDy = dy;
    bestDot = dotO;
    *out = {h, t, pt, S, flag};
    found = true;
  }
  return found;
}

// 0xf9de30's inline length: m = vmaxss(|x|, vmaxss(|z|, |y|)); sqrt((x^2 + y^2) + z^2 scaled by 1/m) * m.
sf LenMaxXZY(sf x, sf y, sf z) {
  const sf m = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), fabs_bits(y)));
  const sf s = sf(1.0f) / m;
  const sf xs = s * x, ys = s * y, zs = s * z;
  const sf r = sqrt_ss((xs * xs + ys * ys) + zs * zs) * m;
  return sf(0.0f) < m ? r : sf(0.0f);
}

}  // namespace

int LedgePathsNear(const Vec3& P, float along, float perp, float dyMin, float dyMax, uint64_t q, bool anyFacing,
                   bool byT, const Mat4& basis, uint64_t* handles, float* ts, uint8_t* flags, int cap, uint64_t own,
                   SnapWorld& w) {
  const float top = P.y + dyMax;
  const float cy = ((P.y + dyMin) + top) * 0.5f;
  const float hh = top - cy;
  const ledge::Sphere s{{P.x, cy, P.z},
                        float(sqrt_ss(fmax_sse(((hh * hh) + along * along) + perp * perp, 0.0f)))};
  const CurveXform* cands[kCandidates];
  const int n = w.Candidates(s, cands, kCandidates);
  const Vec3 F{basis.r[2].x, basis.r[2].y, basis.r[2].z};
  int count = 0;
  for (int i = 0; i < n && count < cap; i++) {
    const CurveXform& X = *cands[i];
    if (X.f5c & 0x1000) continue;
    const uint64_t h = w.Entity(X);
    if (!h) continue;
    const LedgeWalkComp* comp = w.Component(h);
    if (!comp) continue;
    if (h == own) continue;
    if (q != 0 && (comp->Flags & q & kQueryMask) != (q & kQueryMask)) continue;
    float t, dist;
    const Vec3 pt = ledge::ClosestSplineWorld(X, P, &t, &dist, 4);
    const Vec3 W = TangentWorld(X, t);
    const sf dx = sf(pt.x) - P.x, dy = sf(pt.y) - P.y, dz = sf(pt.z) - P.z;
    const sf qq = (sf(W.y) * W.y + sf(W.x) * W.x) + sf(W.z) * W.z;
    const sf div = ((sf(W.x) * dx + sf(W.y) * dy) + sf(W.z) * dz) / qq;
    const sf k = sf(1e-15f) < fabs_bits(qq) ? div : sf(0.0f);
    const sf ax = k * W.x, ay = k * W.y, az = k * W.z;
    const XZ dn = NormXZ_MaxZ0X(dx, dz);
    if (LenMaxXZY(ax, ay, az) >= sf(along)) continue;
    if (LenMaxXZY(dx - ax, -ay, dz - az) >= sf(perp)) continue;
    if (!(dy > sf(dyMin)) || dy >= sf(dyMax)) continue;
    Entry R{};
    ledge::SetRef(R, h, t, 0, nullptr, w);
    const Vec3& S = R.side;
    const sf dotFwd = (sf(S.y) * F.y + sf(F.x) * S.x) + sf(F.z) * S.z;
    const sf dotF = dn.z * F.z + dn.x * F.x;
    const sf dotS = dn.z * S.z + dn.x * S.x;
    const bool bit2 = (comp->Flags >> 2) & 1;
    const bool any = q == 0 || anyFacing;
    if (!(!(dotFwd >= sf(kFacing)) || bit2 || any)) continue;
    if (!(dotF > sf(kFacing) || any)) continue;
    if (!(!(dotS >= sf(-kFacing)) || bit2 || any)) continue;
    uint8_t flag = (bit2 || q == 0) ? dotFwd >= sf(0.0f) : 0;
    if (byT) flag = t >= 0.5f;
    handles[count] = h;
    ts[count] = t;
    flags[count] = flag;
    count++;
  }
  return count;
}

namespace {

// 0xfa6410(ref, dir, &q, out, dirs, &count, cap): every ledge 0xf9de30 finds around ref's end (dir 0) or start
// (dir 1), each at its closest point with the direction that walks away from ref (by the end it is near, or
// along ref's walk). Writes the extra, handle, t and flag of out[i] and refreshes it. Returns the count.
int NextLedgesDynamic(const Entry& ref, int dir, uint64_t q, Entry* out, int32_t* dirs, int cap, SnapWorld& w) {
  const uint64_t own = ref.handle;
  const CurveXform& x = Path(Resolve(w, own));
  const float tEnd = dir == 0 ? (ref.flag == 0 ? 1.0f : 0.0f) : (ref.flag == 0 ? 0.0f : 1.0f);
  const Vec3 P = ledge::PointWorld(x, tEnd);
  const Vec3 W = Norm(TangentWorld(x, tEnd));
  const Vec3 D = tEnd == 0.0f ? -W : W;
  Entry E{};
  E.handle = own;
  E.t = tEnd;
  E.flag = ref.flag;
  ledge::UpdateRef(E, w);
  const Vec3 C{0.1f * E.side.x + P.x, 0.1f * E.side.y + P.y, 0.1f * E.side.z + P.z};
  const Mat4 B = BasisFromDirPos(C, -E.side, {0.0f, 1.0f, 0.0f});
  uint64_t hs[4];
  float ts[4];
  uint8_t fl[4];
  const int n = LedgePathsNear(C, kNextReach, kNextReach, -kNextReach, kNextReach, q, false, true, B, hs, ts, fl, 4,
                               own, w);
  int count = 0;
  for (int i = 0; i < n && i < cap; i++) {
    if (hs[i] == own) continue;
    const CurveXform& X = Path(Resolve(w, hs[i]));
    float t;
    const Vec3 Q = ledge::ClosestSplineWorld(X, C, &t, nullptr, 8);
    const Vec3 N = Norm(TangentWorld(X, t));
    const Vec3 Pe = ledge::PointWorld(X, 0.5f > t ? 0.0f : 1.0f);
    const sf ex = sf(Q.x) - Pe.x, ey = sf(Q.y) - Pe.y, ez = sf(Q.z) - Pe.z;
    const uint8_t f = fl[i];
    if (!((ey * ey + ex * ex) + ez * ez >= sf(kNear)))
      dirs[count] = t >= 0.5f ? f == 0 : f != 0;
    else
      dirs[count] = (sf(D.y) * N.y + sf(D.x) * N.x) + sf(D.z) * N.z > sf(0.0f) ? f != 0 : f == 0;
    Entry& o = out[count];
    o.extra = P - Q;
    o.handle = hs[i];
    o.t = t;
    o.flag = f;
    ledge::UpdateRef(o, w);
    count++;
  }
  return count;
}

// 0xfa9900(ref, dir, &q, handle, radius, dynamic, &dist): one direction of 0xfa9840.
bool ReachedWalking(const Entry& ref, int dir, uint64_t q, uint64_t handle, float radius, bool dynamic,
                    float* dist, SnapWorld& w) {
  const CurveXform* target = Resolve(w, handle);
  const CurveXform* own = Resolve(w, ref.handle);
  if (!target || !own) return false;
  if (target == own) return true;
  const ledge::Curve& c = Path(own).curve;
  if (c.flags & 1) return false;
  const float seg = (dir == 0) == (ref.flag == 0) ? Remaining(c, ref.t) : ArcAt(c, ref.t);
  const float acc = float(sf(seg) + Len_MaxYZX(ref.extra));
  if (acc > radius) return false;
  Entry next[4]{};
  int32_t dirs[4];
  const int n = ConnectedLedges(ref, dir, q, next, dirs, 4, dynamic, w);
  const float left = radius - acc;
  for (int i = 0; i < n; i++) {
    float sub = 0.0f;
    if (ReachedWalking(next[i], dirs[i], q, handle, left, dynamic, &sub, w)) {
      if (dist) *dist = acc + sub;
      return true;
    }
  }
  return false;
}

}  // namespace

bool LinearRemaining(const CurveXform& x, float t, bool reverse, float maxAngle, float* len) {
  const ledge::Curve& c = x.curve;
  const int32_t n = c.npts;
  const bool loop = c.flags & 1;
  const int32_t segs = loop ? n : n - 1;
  bool stop = false;
  *len = 0.0f;
  const float fs = float(segs);
  const float u = fs * t;
  const int32_t seg = (t < 1.0f || t > 1.0f) ? int32_t(u) : segs - 1;
  const int32_t next = (seg + 1) % n;
  float frac = u + 1e-4f > fs ? 1.0f : u - std::floor(u);
  if (reverse) {
    const int32_t count = loop ? n : n - next;
    for (int32_t i = 0, k = seg; i < count && !stop; i++, k++) {
      const int32_t a = k % n, b = (a + 1) % n;
      const Vec3 A = ControlPointWorld(x, a), B = ControlPointWorld(x, b);
      *len = Len(A - B) * (1.0f - frac) + *len;
      frac = 0.0f;
      if (i != count - 1) {
        const Vec3 C = ControlPointWorld(x, (b + 1) % n);
        if (AngleBetween(Norm(B - A), Norm(C - B)) > maxAngle) stop = true;
      }
    }
  } else {
    const int32_t count = loop ? n : next;
    for (int32_t i = 0, k = next; i < count && !stop; i++, k--) {
      const int32_t a = k < 0 ? k + n : k;
      const int32_t b = a - 1 < 0 ? (n - 1) + a : a - 1;
      const Vec3 A = ControlPointWorld(x, a), B = ControlPointWorld(x, b);
      *len = Len(A - B) * frac + *len;
      frac = 1.0f;
      if (i != count - 1) {
        const int32_t e = b - 1 < 0 ? (n - 1) + b : b - 1;
        const Vec3 C = ControlPointWorld(x, e);
        if (AngleBetween(Norm(B - A), Norm(C - B)) > maxAngle) stop = true;
      }
    }
  }
  return stop;
}

bool NextLedgeDynamic(const Entry& ref, int dir, uint64_t q, Entry* out, int32_t* outDir, const Vec3* dirOverride,
                      SnapWorld& w) {
  const uint64_t own = ref.handle;
  const uint8_t ownFlag = ref.flag;
  const CurveXform& x = Path(Resolve(w, own));
  const float tEnd = dir == 0 ? (ownFlag == 0 ? 1.0f : 0.0f) : (ownFlag == 0 ? 0.0f : 1.0f);
  const Vec3 P = ledge::PointWorld(x, tEnd);
  const Vec3 W = Norm(TangentWorld(x, tEnd));
  const Vec3 D = tEnd == 0.0f ? -W : W;
  const Vec3* dirPtr = dirOverride ? dirOverride : &D;
  Entry E{};
  E.handle = own;
  E.t = tEnd;
  E.flag = ownFlag;
  ledge::UpdateRef(E, w);
  const Vec3 C{0.1f * E.side.x + P.x, 0.1f * E.side.y + P.y, 0.1f * E.side.z + P.z};
  const Mat4 B = BasisFromDirPos(C, -E.side, {0.0f, 1.0f, 0.0f});
  Best f;
  if (!BestLedgePath(C, kNextReach, kNextReach, -kNextReach, kNextReach, q, false, true, B, &f, dirPtr, own, w))
    return false;
  if (f.handle == own) return false;
  const CurveXform& x2 = Path(Resolve(w, f.handle));
  float t;
  const Vec3 Q = ledge::ClosestSplineWorld(x2, C, &t, nullptr, 8);
  const Vec3 N = Norm(TangentWorld(x2, t));
  const float endT = t < 0.5f ? 0.0f : 1.0f;
  if (Total(x2.curve) > 0.5f) {
    float t2;
    Vec3 A;
    if (t >= 0.5f) {
      t2 = zip::CurveAdvance(x2.curve, 1.0f, -kNextReach, false, nullptr);
      A = TangentWorld(x2, 1.0f);
    } else {
      t2 = zip::CurveAdvance(x2.curve, 0.0f, kNextReach, false, nullptr);
      A = TangentWorld(x2, 0.0f);
    }
    const Vec3 Bt = TangentWorld(x2, t2);
    t = Dot(Bt, A) < kStraight ? endT : t2;
  }
  const Vec3 Pt = ledge::PointWorld(x2, t);
  const float lenD = Len(Q - Pt);
  int32_t od;
  if (endT == 0.0f || !(lenD < kNear))
    od = (N.y * D.y + N.x * D.x) + N.z * D.z > 0.0f ? f.flag != 0 : f.flag == 0;
  else
    od = f.flag != 0;
  *outDir = od;
  out->handle = f.handle;
  out->extra = P - Pt;
  out->t = t;
  out->flag = f.flag;
  ledge::UpdateRef(*out, w);
  return Resolve(w, out->handle) != nullptr;
}

bool NextLedge(const Entry& ref, int dir, uint64_t q, Entry* out, int32_t* outDir, const Vec3* dirOverride,
               bool dynamic, float, SnapWorld& w) {
  Path(Resolve(w, ref.handle));
  const uint8_t b = Comp(w, ref.handle).Flags2;
  const bool atEnd = (dir == 0) == (ref.flag == 0);
  const bool closed = b & (atEnd ? 8 : 4);
  if (!closed && (b & 0x20)) throw std::logic_error("ledge walk: static LedgePath connections are not hosted");
  if (!dynamic) return false;
  return NextLedgeDynamic(ref, dir, q, out, outDir, dirOverride, w);
}

bool WalkLength(const Entry& ref, int dir, uint64_t q, float d, bool dynamic, float* avail, const Vec3* dirOverride,
                float maxAngle, float* first, SnapWorld& w) {
  const CurveXform* start = Resolve(w, ref.handle);
  float acc = 0.0f;
  bool stop = false;
  int32_t steps = 0;
  Entry e{};
  e.handle = ref.handle;
  e.flag = ref.flag;
  e.t = ref.t;
  e.extra = ref.extra;
  ledge::UpdateRef(e, w);
  const int32_t walk = ++*w.walk;
  const CurveXform* x = start;
  auto fail = [&] {
    if (avail) *avail = acc;
    return false;
  };
  if (!start) return fail();
  for (;;) {
    const CurveXform& X = Path(x);
    steps++;
    float seg;
    const bool linear = X.curve.ctype == 2;
    if (dir == 0) {
      if (linear)
        stop = LinearRemaining(X, e.t, e.flag == 0, maxAngle, &seg);
      else
        seg = e.flag ? ArcAt(X.curve, e.t) : Remaining(X.curve, e.t);
    } else {
      if (linear)
        stop = LinearRemaining(X, e.t, e.flag != 0, maxAngle, &seg);
      else
        seg = e.flag ? Remaining(X.curve, e.t) : ArcAt(X.curve, e.t);
    }
    const float a = acc + seg;
    if (first && steps == 1) *first = a;
    acc = a + float(Len_MaxYZX(e.extra));
    if (acc >= d) {
      if (avail) *avail = d;
      return true;
    }
    if (stop) return fail();
    int32_t nd;
    if (!NextLedge(e, dir, q, &e, &nd, dirOverride, dynamic, maxAngle, w)) return fail();
    dir = nd;
    x = Resolve(w, e.handle);
    if (!x) return fail();
    LedgeWalkComp& c = Comp(w, e.handle);
    if (x == start || c.Visit == walk) return fail();
    c.Visit = walk;
  }
}

bool AvailableLength(const Entry& ref, int dir, uint64_t q, float d, bool dynamic, float* avail,
                     const Vec3* dirOverride, float maxAngle, float* first, bool anyLoop, SnapWorld& w) {
  const CurveXform* x = Resolve(w, ref.handle);
  if (!x) return false;
  if (!(Path(x).curve.flags & 1) || anyLoop)
    return WalkLength(ref, dir, q, d, dynamic, avail, dirOverride, maxAngle, first, w);
  if (avail) *avail = d;
  if (first) *first = d;
  return true;
}

float MoveRef(Entry& ref, uint64_t q, float dist, bool dynamic, const Vec3* dirOverride, float maxAngle,
              SnapWorld& w) {
  const bool back = dist < 0.0f;
  const CurveXform* xr = Resolve(w, ref.handle);
  if (!xr) return 0.0f;
  const CurveXform& x = Path(xr);
  if (x.curve.flags & 1) {
    float moved = dist;
    ref.t = zip::CurveAdvance(x.curve, ref.t, ref.flag == 0 ? dist : -dist, false, &moved);
    ledge::UpdateRef(ref, w);
    return ref.flag == 0 ? moved : -moved;
  }
  Entry e{};
  ledge::AssignRef(e, ref, w);
  int32_t sel = !(dist > 0.0f);
  const int32_t sel0 = sel;
  if (back && Len(e.extra) > kMinExtra) {
    const int dir = sel == 0 ? 0 : 1;
    bool ok = NextLedge(e, dir, q, &e, &sel, dirOverride, dynamic, maxAngle, w);
    if (!ok) {
      const Vec3 nd = Norm(e.extra);
      ok = NextLedge(e, dir, q, &e, &sel, &nd, dynamic, maxAngle, w);
    }
    if (ok) {
      e.flag = e.flag == 0;
      e.extra = (ref.point - e.point) + e.extra;
      ledge::UpdateRef(e, w);
      sel = sel == 0;
    }
  }
  Vec3 ex = e.extra;
  const int32_t walk = ++*w.walk;
  Vec3 prevTan = ref.tangent, curTan = ref.tangent;
  float rem = dist, r;
  for (;;) {
    const float le = Len(ex);
    const float a = fabs_bits(rem);
    if (le < a) {
      ex = {0.0f, 0.0f, 0.0f};
      r = a - le;
    } else {
      const float d3 = le - a;
      const float qq = (ex.x * ex.x + ex.y * ex.y) + ex.z * ex.z;
      const float k = d3 / float(sqrt_ss(qq));
      ex = qq < 1e-15f ? Vec3{d3, 0.0f, 0.0f} : Vec3{ex.x * k, ex.y * k, ex.z * k};
      r = 0.0f;
    }
    e.extra = ex;
    if (sel == 1) r = -r;
    const CurveXform* xp = Resolve(w, e.handle);
    if (!xp) throw std::logic_error("ledge walk: moved onto a handle that does not resolve");
    LedgeWalkComp& c = Comp(w, e.handle);
    if (c.Visit == walk) break;
    c.Visit = walk;
    const ledge::Curve& cv = Path(xp).curve;
    if (r > 0.0f) {
      const float L = e.flag ? ArcAt(cv, e.t) : Remaining(cv, e.t);
      if (L >= r) break;
      if (!NextLedge(e, 0, q, &e, &sel, dirOverride, dynamic, maxAngle, w)) break;
      rem = r - L;
    } else {
      const float L = e.flag ? Remaining(cv, e.t) : ArcAt(cv, e.t);
      if (L >= fabs_bits(r)) break;
      if (!NextLedge(e, 1, q, &e, &sel, dirOverride, dynamic, maxAngle, w)) break;
      rem = r + L;
    }
    if (back) {
      e.flag = e.flag == 0;
      ledge::UpdateRef(e, w);
      sel = sel == 0;
    }
    ex = e.extra;
    prevTan = curTan;
    curTan = e.tangent;
  }
  if (back && Len(e.extra) > kMinExtra) {
    ledge::UpdateRef(e, w);
    const Vec3 P0 = e.point;
    if (NextLedge(e, sel == 0 ? 1 : 0, q, &e, &sel, &prevTan, dynamic, kPi, w)) {
      e.extra = (P0 - e.point) + e.extra;
      ledge::UpdateRef(e, w);
    }
  }
  const CurveXform* xf = Resolve(w, e.handle);
  if (!xf || xf->f5c >> 24 != 4) return 0.0f;
  if (fabs_bits(r) > kMinExtra && ((!(r >= 0.0f) && sel0 == 0) || (r > 0.0f && sel0 == 1))) {
    e.flag = e.flag == 0;
    r = -r;
  }
  if (e.flag) r = -r;
  float moved = 0.0f;
  const float t2 = zip::CurveAdvance(xf->curve, e.t, r, false, &moved);
  const float diff = fabs_bits(moved - r);
  const float res = dist >= 0.0f ? dist - diff : diff + dist;
  ref.handle = e.handle;
  ref.t = t2;
  ref.flag = e.flag;
  ref.extra = e.extra;
  ledge::UpdateRef(ref, w);
  return res;
}

bool LedgeSnap(Entry& ref, float d, SnapWorld& w) {
  float f = 0.0f;
  bool moved = false;
  float s = 5.0f;
  if (!AvailableLength(ref, 0, 0, d, true, &f, nullptr, kPi, nullptr, false, w)) {
    s = MoveRef(ref, 0, f - d, true, nullptr, kPi, w) + f;
    moved = true;
  }
  if (!AvailableLength(ref, 1, 0, d, true, &f, nullptr, kPi, nullptr, false, w)) {
    const float amount = s >= 5.0f ? d - f : fmax_sse((s + f) * 0.5f - f, 0.0f);
    MoveRef(ref, 0, amount, true, nullptr, kPi, w);
    moved = true;
  }
  const CurveXform& x = Path(Resolve(w, ref.handle));
  const int32_t n = x.curve.npts;
  if (n < 4) return moved;
  const float t = ref.t;
  float lo = -1e30f, hi = 1e30f, prev = 0.0f;
  Vec3 P = ControlPointWorld(x, 0);
  for (int32_t i = 1; i < n + 1; i++) {
    const int32_t idx = i % n;
    const Vec3 Q = ControlPointWorld(x, idx);
    const float dy = P.y - Q.y, dx = P.x - Q.x, dz = P.z - Q.z;
    if (!((dy * dy + dx * dx) + dz * dz >= 0.001f)) {
      if (prev >= t) {
        hi = prev;
        break;
      }
      lo = prev;
    }
    prev = SegmentParam(x.curve, float(idx));
    P = Q;
  }
  float loA, hiA;
  if (lo == -1e30f) {
    if (hi == 1e30f) return moved;
    loA = 0.0f;
    hiA = ArcAt(x.curve, hi);
  } else {
    loA = ArcAt(x.curve, lo);
    hiA = hi == 1e30f ? 1000.0f : ArcAt(x.curve, hi);
  }
  const float cur = ArcAt(x.curve, t);
  const float top = fmin_sse(fmax_sse(d - (cur - loA), 0.0f) + cur, hiA);
  float g = fmax_sse(d - (hiA - top), 0.0f);
  if (!((top - loA) - g >= d)) g = hiA - ((hiA - loA) * 0.5f + loA);
  MoveRef(ref, 0, (top - g) - cur, true, nullptr, kPi, w);
  return moved;
}

int ConnectedLedges(const Entry& ref, int dir, uint64_t q, Entry* out, int32_t* dirs, int cap, bool dynamic,
                    SnapWorld& w) {
  const uint8_t b = Comp(w, ref.handle).Flags2;
  if (b & 0x40) return 0;
  const bool atEnd = (dir == 0) == (ref.flag == 0);
  const bool closed = b & (atEnd ? 8 : 4);
  if (!closed && (b & 0x20)) throw std::logic_error("ledge walk: static LedgePath connections are not hosted");
  if (!dynamic) return 0;
  return NextLedgesDynamic(ref, dir, q, out, dirs, cap, w);
}

bool ReachesWalking(const Entry& ref, uint64_t q, uint64_t handle, float radius, bool dynamic, float* dist,
                    SnapWorld& w) {
  return ReachedWalking(ref, 0, q, handle, radius, dynamic, dist, w) ||
         ReachedWalking(ref, 1, q, handle, radius, dynamic, dist, w);
}

}  // namespace msm2::launch
