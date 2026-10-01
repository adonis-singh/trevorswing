#include "msm2/wallcorner.h"

#include <cstring>

#include "../math/sse.h"
#include "msm2/wallcrawl_transitions.h"

namespace msm2::wallcorner {

using msm2::detail::F;
using msm2::detail::S;
using msm2::detail::V3;
using msm2::detail::V3s;
using msm2::wallcrawl::Across;

namespace {

constexpr Filter kFilter = {3, 0x200, 1};
constexpr bool kClear[8] = {true, true, false, false, false, false, false, true};

// HeroMover surface samples 0x152db40(row, col) tried in order per direction; direction 5 keeps the last two
// entries direction 4 left on the stack.
constexpr int kSample[8][3][2] = {
    {{1, 0}, {1, 1}, {1, 2}}, {{0, 0}, {0, 1}, {0, 2}}, {{0, 3}, {0, 2}, {0, 4}}, {{0, 7}, {0, 6}, {0, 5}},
    {{1, 7}, {1, 6}, {1, 5}}, {{2, 5}, {1, 6}, {1, 5}}, {{2, 3}, {2, 2}, {2, 4}}, {{2, 0}, {2, 0}, {2, 2}},
};

V3s neg(V3s v) { return {-v.x, -v.y, -v.z}; }
// (a.x b.x + a.y b.y) + a.z b.z
sf dot_xy(V3s a, V3s b) { return (a.x * b.x + a.y * b.y) + a.z * b.z; }
// (a.y b.y + a.x b.x) + a.z b.z
sf dot_yx(V3s a, V3s b) { return (a.y * b.y + a.x * b.x) + a.z * b.z; }
// v - d n per component (d n.c).
V3s minus_scaled(V3s v, sf d, V3s n) { return {v.x - d * n.x, v.y - d * n.y, v.z - d * n.z}; }
// k a.c + b.c
V3s mad(sf k, V3s a, V3s b) { return {k * a.x + b.x, k * a.y + b.y, k * a.z + b.z}; }
V3s up_of(const Record& r, bool flip) { return flip ? S(r.up) : neg(S(r.up)); }

Record& record_at(Hunter& h, int bank, int i) { return h.rec[bank][i]; }

}  // namespace

void construct(Hunter& h) {
  for (auto& bank : h.rec)
    for (Record& r : bank) {
      uint32_t* d = r.first;
      for (int i = 0; i < 0x45; i++) d[i] = kNoProbe;
      r.stand = kNoProbe;
      r.entity = 0;
    }
}

void flip(Hunter& h, uint32_t frame) {
  if (frame == h.frame) return;
  h.writeBank ^= 1;
  h.readBank ^= 1;
  h.prevPos = h.pos;
  h.prevUp = h.up;
  h.frame = frame;
}

const Record& record(Hunter& h, int i, uint32_t frame) {
  flip(h, frame);
  return h.rec[h.readBank][i];
}

void update0(Hunter& h, World& w, float) {
  const bool on = w.macroOn();
  if (on != bool(h.on)) {
    h.on = on;
    std::memset(h.rec, 0, sizeof h.rec);
    w.schedule(on);
    return;
  }
  flip(h, w.frame());
  const bool mover = w.hasMover();
  h.actor = w.actorMatrix();
  h.radius = w.moverRadius();
  h.height = w.moverHeight();
  h.actorQuery = w.actorQuery();
  h.pos = {h.actor.r[3].x, h.actor.r[3].y, h.actor.r[3].z};
  h.up = {h.actor.r[1].x, h.actor.r[1].y, h.actor.r[1].z};
  if (!h.on) return;
  for (int i = 0; i < 8; i++) {
    const sf ang = sf(float(i)) * sf(F(0x3f490fdb));
    Record& r = record_at(h, h.writeBank, i);
    r.up = h.up;
    if (mover)
      for (const auto& s : kSample[i]) {
        Vec3 n;
        if (w.moverSurface(s[0], s[1], &n)) {
          r.up = n;
          break;
        }
      }
    const V3s fw = {h.actor.r[2].x, h.actor.r[2].y, h.actor.r[2].z};
    const V3s n = S(r.up);
    const sf d = dot_xy(fw, n);
    const Vec3 v = Norm(V3(fw.x - d * n.x, fw.y - d * n.y, fw.z - d * n.z));
    r.entity = 0;
    r.dir = {};
    std::memset(&r.point, 0, offsetof(Record, last) - offsetof(Record, point));
    std::memset(&r.dist, 0, sizeof(Record) - offsetof(Record, dist));
    r.dir = RotateAxisAngle(v, r.up, float(ang));
    r.valid = 1;
  }
  Filter f = kFilter;
  for (int i = 0; i < 8; i++) {
    Record& r = record_at(h, h.writeBank, i);
    if (r.valid) probe_first(h, r, w, f);
  }
}

void probe_first(Hunter& h, Record& r, World& w, Filter& f) {
  const sf rad = h.radius;
  const V3s n = S(r.up), d = S(r.dir), p = S(h.pos);
  const sf three = F(0x40400000), k05 = F(0x3d4ccccd);
  f.maxHits = 1;
  const V3s a = {rad * n.x + p.x, rad * n.y + p.y, rad * n.z + p.z};
  r.first[0] = w.ray(V3(a.x, a.y, a.z), V3(three * d.x + a.x, three * d.y + a.y, three * d.z + a.z), f);
  f.maxHits = 8;
  const V3s c = {p.x - k05 * n.x, p.y - k05 * n.y, p.z - k05 * n.z};
  r.first[1] = w.ray(V3(three * d.x + c.x, three * d.y + c.y, three * d.z + c.z), V3(c.x, c.y, c.z), f);
  const V3s e = {p.x - rad * n.x, p.y - rad * n.y, p.z - rad * n.z};
  r.first[2] = w.ray(V3(three * d.x + e.x, three * d.y + e.y, three * d.z + e.z), V3(e.x, e.y, e.z), f);
}

void update1(Hunter& h, World& w) {
  const Filter f = kFilter;
  for (int i = 0; i < 8; i++) {
    Record& r = record_at(h, h.writeBank, i);
    if (r.valid) probe_first_results(r, w, f, h);
  }
}

void probe_first_results(Record& r, World& w, const Filter& f, Hunter& h) {
  HitList* r0 = w.peek(r.first[0]);
  HitList* r1 = w.peek(r.first[1]);
  HitList* r2 = w.peek(r.first[2]);
  if (!r0 && !r1 && !r2) {
    w.take(r.first[0]);
    w.take(r.first[1]);
    w.take(r.first[2]);
    r.valid = 0;
    return;
  }
  const sf k05 = F(0x3d4ccccd);
  const V3s n = S(r.up), d = S(r.dir);
  if (r1) {
    const V3s d5 = {k05 * d.x, k05 * d.y, k05 * d.z};
    const sf rad = h.radius;
    const sf h2 = rad + rad, hm = rad - k05;
    const V3s a = {n.x * h2 + d5.x, n.y * h2 + d5.y, n.z * h2 + d5.z};
    const V3s b = {d5.x - n.x * hm, d5.y - n.y * hm, d5.z - n.z * hm};
    uint32_t* out = r.follow1;
    for (int j = 0; j < r1->count; j++) {
      const V3s q = S(r1->hits[j].pos);
      out[j] = w.ray(V3(a.x + q.x, a.y + q.y, a.z + q.z), V3(b.x + q.x, b.y + q.y, b.z + q.z), f);
    }
  }
  if (r2) {
    const sf rad = h.radius;
    const V3s d5 = {k05 * d.x, k05 * d.y, k05 * d.z};
    const sf h2 = rad + rad;
    const V3s a = {h2 * n.x + d5.x, h2 * n.y + d5.y, h2 * n.z + d5.z};
    uint32_t* out = r.follow2;
    for (int j = 0; j < r2->count; j++) {
      const V3s q = S(r2->hits[j].pos);
      out[j] = w.ray(V3(a.x + q.x, a.y + q.y, a.z + q.z), V3(d5.x + q.x, d5.y + q.y, d5.z + q.z), f);
    }
  }
}

void update2(Hunter& h, World& w) {
  const Filter f = kFilter;
  for (int i = 0; i < 8; i++) {
    Record& r = record_at(h, h.writeBank, i);
    if (r.valid) probe_second(h, r, w, f, kClear[i]);
  }
}

void probe_second(Hunter& h, Record& r, World& w, const Filter& f, bool clear) {
  HitList* r0 = w.take(r.first[0]);
  HitList* r1 = w.take(r.first[1]);
  HitList* r2 = w.take(r.first[2]);
  const V3s n = S(r.up), p = S(h.pos);
  // Distance from the hero in the surface plane.
  auto plane_dist = [&](const Vec3& q) {
    const V3s v = {sf(q.x) - p.x, sf(q.y) - p.y, sf(q.z) - p.z};
    const sf dd = dot_yx(v, n);
    return sf(Len(V3(v.x - dd * n.x, v.y - dd * n.y, v.z - dd * n.z)));
  };
  sf best = F(0x7149f2ca);
  HitList* bestRes = nullptr;
  int bestIdx = -1;
  uint32_t flags = 0;
  const sf k05 = F(0x3d4ccccd);
  if (r0) {
    r.firstHit = 1;
    r.hit0 = r0->hits[0].pos;
    bestRes = r0, bestIdx = 0;
    best = plane_dist(r0->hits[0].pos);
    flags = r0->hits[0].flags;
  }
  auto scan = [&](HitList* res, uint32_t* follow) {
    for (int j = 0; j < res->count; j++) {
      const sf L = plane_dist(res->hits[j].pos);
      if (best - L > k05 && !w.take(follow[j])) {
        bestRes = res, bestIdx = j, best = L;
        flags = res->hits[j].flags;
      }
    }
  };
  if (r1) scan(r1, r.follow1);
  if (r2) scan(r2, r.follow2);
  if (!bestRes) {
    r.valid = 0;
    return;
  }
  r.sameSide = bestRes == r0;
  r.flags = flags;
  r.valid = 1;
  r.entity = w.entity(bestRes, bestIdx);
  const V3s n0 = up_of(r, r.sameSide);
  const Hit& hit = bestRes->hits[bestIdx];
  V3s hn = S(hit.normal);
  const sf d0 = dot_xy(n0, hn);
  const V3s t0 = minus_scaled(n0, d0, hn);
  const sf eps = F(0x38d1b717);
  if (!(fabs_bits(t0.x) > eps) && !(fabs_bits(t0.y) > eps) && !(fabs_bits(t0.z) > eps)) {
    r.valid = 0;
    return;
  }
  const V3s t = S(Norm(V3(t0.x, t0.y, t0.z)));
  const sf off = bestRes == r1 ? k05 : sf(h.radius);
  const V3s P = S(hit.pos);
  V3s q = {P.x - n0.x * off, P.y - n0.y * off, P.z - n0.z * off};
  const V3s m = neg(hn);
  const sf dm = dot_yx(m, n);
  const V3s u = S(Norm(V3(m.x - dm * n.x, m.y - dm * n.y, m.z - dm * n.z)));
  const sf c = dot_xy(u, t);
  if (fabs_bits(c) > eps) {
    const sf tn = crt_tanf(Acos(float(c)));
    const sf k = tn >= eps ? off / tn : sf(0.0f);
    q = {q.x - u.x * k, q.y - u.y * k, q.z - u.z * k};
  }
  const sf a = AngleBetween(r.up, hit.normal);
  if (Across(hit.normal, {0.0f, 1.0f, 0.0f}) || !(sf(hit.normal.y) >= sf(0.0f)))
    if (!(a >= sf(h.maxAngleDeg) * sf(F(0x3c8efa35)))) {
      r.valid = 0;
      return;
    }
  const Vec3 ax = V3(n.y * hn.z - hn.y * n.z, n.z * hn.x - hn.z * n.x, hn.y * n.x - n.y * hn.x);
  const V3s R = S(RotateAxisAngle(r.dir, ax, float(a)));
  r.point = V3(q.x, q.y, q.z);
  const sf g = F(0x3f400000);
  r.ahead = V3(g * R.x + q.x, g * R.y + q.y, g * R.z + q.z);
  r.fwd = V3(R.x, R.y, R.z);
  r.normal = hit.normal;
  r.normal2 = r.normal;
  r.fwd2 = r.fwd;
  r.walkNormal = r.normal;
  r.walkPoint = r.ahead;
  r.dist = Len(V3(q.x - p.x, q.y - p.y, q.z - p.z));
  r.angle = AngleBetween(r.normal, r.up);
  hn = S(r.normal);
  const V3s n1 = up_of(r, r.sameSide);
  const sf d1 = dot_xy(n1, hn);
  const Vec3 v = Norm(V3(n1.x - d1 * hn.x, n1.y - d1 * hn.y, n1.z - d1 * hn.z));
  const Mat3 b = BasisFromDir(v, r.normal);
  if (clear)
    for (int k = 0; k < 3; k++) issue_clearance(h, r, k, b, w, f);
}

void clearance_pose(const Hunter& h, Vec3* pos, Vec3* dir, float* len, const Record& r, int k, const Mat3& b) {
  const sf rad = h.radius, g = F(0x3f400000);
  const V3s q = S(r.point), r0 = S(b.r[0]), r2 = S(b.r[2]);
  if (k == 0) {
    const V3s hn = S(r.normal);
    const sf c = F(0x3dcccccd);
    *pos = V3((rad * hn.x + q.x) + c * r2.x, (rad * hn.y + q.y) + c * r2.y, (rad * hn.z + q.z) + c * r2.z);
    *dir = b.r[2];
    *len = float(g * sf(F(0x40400000)));
  } else if (k == 1 || k == 2) {
    const V3s hn = S(r.normal2);
    *pos = V3((rad * hn.x + q.x) + g * r2.x, (rad * hn.y + q.y) + g * r2.y, (rad * hn.z + q.z) + g * r2.z);
    *dir = k == 1 ? b.r[0] : V3(-r0.x, -r0.y, -r0.z);
    *len = float(g * sf(F(0x3fc00000)));
  }
}

void issue_clearance(Hunter& h, Record& r, int k, const Mat3& b, World& w, const Filter& f) {
  Vec3 pos0{}, dir0{};
  float len = 0.0f;
  clearance_pose(h, &pos0, &dir0, &len, r, k, b);
  const V3s pos = S(pos0), dir = S(dir0);
  const sf R = h.height;
  sf rr = R;
  if (!h.actorQuery) rr = Across(r.normal2, {0.0f, 1.0f, 0.0f}) ? R : sf(F(0x3fe66666));
  const sf rad = h.radius;
  const V3s hn2 = S(r.normal2), q = S(r.point);
  const V3s up = {h.actor.r[1].x, h.actor.r[1].y, h.actor.r[1].z};
  const V3s ap = {h.actor.r[3].x, h.actor.r[3].y, h.actor.r[3].z};
  if (k == 0) {
    r.stand = kNoProbe;
    if (!r.sameSide) {
      if (!h.actorQuery && !Across(r.normal2, {0.0f, 1.0f, 0.0f}) && !(sf(0.0f) >= sf(r.normal2.y))) {
        const sf c = F(0x3ecccccd);
        const sf x = q.x - c * sf(h.up.x), z = q.z - c * sf(h.up.z);
        r.stand = w.sweep(V3(x, (c + sf(F(0x3e99999a))) + q.y, z), V3(x, (sf(F(0x3fe66666)) - c) + q.y, z),
                          float(c), f);
      }
      const V3s e = mad(rad, up, ap);
      const V3s s = {pos.x - dir.x * rad, pos.y - dir.y * rad, pos.z - dir.z * rad};
      const sf r2 = rad * sf(F(0x3e800000));
      const sf k2 = F(0x3e4ccccd);
      if (h.actorQuery) {
        r.clear[0] = w.sweep(V3(e.x, e.y, e.z), V3(s.x, s.y, s.z), float(r2), f);
        const V3s fp = {dir.x * k2 + pos.x, dir.y * k2 + pos.y, dir.z * k2 + pos.z};
        r.clear[1] = w.sweep(V3(s.x, s.y, s.z), V3(fp.x, fp.y, fp.z), float(sf(F(0x3e800000)) * rad), f);
      } else {
        const V3s a = {up.x * R + ap.x, up.y * R + ap.y, up.z * R + ap.z};
        const V3s c = {((up.x * R) + q.x + hn2.x * rr) - a.x, ((up.y * R) + q.y + hn2.y * rr) - a.y,
                       ((up.z * R) + q.z + hn2.z * rr) - a.z};
        r.clear[0] = w.capsule(V3(a.x, a.y, a.z), V3(e.x, e.y, e.z), float(r2), V3(c.x, c.y, c.z), f);
        const sf rh = rr - rad;
        const V3s d = {rh * hn2.x + s.x, rh * hn2.y + s.y, rh * hn2.z + s.z};
        const V3s c2 = {(dir.x * k2 + pos.x) - s.x, (dir.y * k2 + pos.y) - s.y, (dir.z * k2 + pos.z) - s.z};
        r.clear[1] = w.capsule(V3(s.x, s.y, s.z), V3(d.x, d.y, d.z), float(rad * sf(F(0x3e800000))),
                               V3(c2.x, c2.y, c2.z), f);
      }
    } else {
      const sf s = rr - rad, k8 = F(0x3f4ccccd);
      const V3s a = {s * hn2.x + pos.x, s * hn2.y + pos.y, s * hn2.z + pos.z};
      const V3s e = {dir.x * k8 + a.x, dir.y * k8 + a.y, dir.z * k8 + a.z};
      r.clear[0] = w.sweep(V3(a.x, a.y, a.z), V3(e.x, e.y, e.z), float(rad * sf(F(0x3e800000))), f);
    }
  }
  const sf m4 = F(0xc0800000), step = F(0x3e000000);
  const V3s v = {hn2.x * m4, hn2.y * m4, hn2.z * m4};
  const sf s = rr - rad;
  const V3s base = {s * hn2.x + pos.x, s * hn2.y + pos.y, s * hn2.z + pos.z};
  Vec3 from[16], to[16];
  for (int i = 1; i <= 8; i++) {
    const sf fi = float(i);
    const sf a = (fi - sf(1.0f)) * step, bb = fi * step;
    const V3s p0 = {dir.x * a + base.x, dir.y * a + base.y, dir.z * a + base.z};
    const V3s p1 = {dir.x * bb + base.x, dir.y * bb + base.y, dir.z * bb + base.z};
    from[2 * (i - 1)] = V3(p0.x, p0.y, p0.z);
    to[2 * (i - 1)] = V3(p1.x, p1.y, p1.z);
    from[2 * (i - 1) + 1] = to[2 * (i - 1)];
    to[2 * (i - 1) + 1] = V3(v.x + p1.x, v.y + p1.y, p1.z + v.z);
  }
  r.refNormal[k] = r.normal2;
  r.refPoint[k] = r.ahead;
  const int idx = int(&r - &h.rec[h.writeBank][0]);
  uint32_t id;
  std::memcpy(&id, h.component + 0x1c, 4);
  const uint64_t user = (uint64_t(id) << 32) + uint64_t(int64_t(int32_t(uint32_t(k) << 16))) + uint64_t(idx);
  w.rayBatch(from, to, user, r.batch[k], f);
}

void update3(Hunter& h, World& w) {
  for (int i = 0; i < 8; i++) {
    Record& r = record_at(h, h.writeBank, i);
    if (r.valid) clearance_results(h, r, w, kClear[i]);
  }
}

void clearance_results(Hunter& h, Record& r, World& w, bool release) {
  for (int k = 0; k < 3; k++) {
    if (release)
      for (uint32_t& x : r.batch[k]) w.release(x);
    if (k == 0) {
      if (!r.sameSide) {
        if ((r.stand & 0xffff) != kNoProbe && (r.stand >> 16) != 0 && w.take(r.stand)) r.clearance[0] = 0.0f;
        HitList* a = w.take(r.clear[0]);
        HitList* b = w.take(r.clear[1]);
        if (a || b) r.clearance[0] = 0.0f;
      } else if (w.take(r.clear[0])) {
        r.clearance[0] = 0.0f;
      }
    }
    const sf a = AngleBetween(r.up, r.normal);
    if (Across(r.normal, {0.0f, 1.0f, 0.0f}) || sf(0.0f) > sf(r.normal.y)) {
      if (a > sf(F(0x3c8efa35)) * sf(F(0x42b40000)) + sf(F(0x3e860a92)) || w.noCrawl(r.ahead, r.normal) ||
          w.noCrawl(r.walkPoint, r.walkNormal))
        r.clearance[k] = 0.0f;
      if (!(a >= sf(F(0x3c8efa35)) * sf(h.maxAngleDeg))) r.valid = 0;
    }
  }
  if (r.valid) {
    const sf g = F(0x3f400000), k05 = F(0x3d4ccccd);
    r.roomToStand = !(g * sf(F(0x40000000)) - sf(r.clearance[0]) > k05) && !(g - sf(r.clearance[1]) > k05) &&
                    !(g - sf(r.clearance[2]) > k05);
  }
}

bool batch_callback(Hunter& h, uint64_t user, int j, const BatchHit* hits, int count, RayGroup& g) {
  const int k = int(user >> 16 & 0xffff), idx = int(user & 0xffff);
  Record& r = h.rec[h.writeBank][idx];
  const V3s n0 = up_of(r, r.sameSide);
  const Vec3& hb = k == 0 ? r.normal : r.normal2;
  const V3s b3 = S(hb);
  const sf d = k == 0 ? dot_yx(n0, b3) : dot_xy(n0, b3);
  const Vec3 u = Norm(V3(n0.x - d * b3.x, n0.y - d * b3.y, n0.z - d * b3.z));
  const Mat3 b = BasisFromDir(u, hb);
  Vec3 pos{}, dir{};
  float len = 0.0f;
  clearance_pose(h, &pos, &dir, &len, r, k, b);
  const sf seg = sf(len) * sf(F(0x3e000000));
  sf rr = h.height;
  if (!h.actorQuery) rr = Across(r.normal2, {0.0f, 1.0f, 0.0f}) ? rr : sf(F(0x3fe66666));
  if (j == 0) r.clearance[k] = F(0x3c23d70a);
  if (!(j & 1)) return count <= 0;
  if (count <= 0) return false;
  const Vec3 hp = {hits[0].pos.x, hits[0].pos.y, hits[0].pos.z};
  const Vec3 hm = {hits[0].normal.x, hits[0].normal.y, hits[0].normal.z};
  Vec3& ref = r.refNormal[k];
  Vec3& prev = r.refPoint[k];
  if (AngleBetween(hm, ref) > sf(h.maxAngleDeg) * sf(F(0x3c8efa35))) return false;
  const V3s P = S(hp), Pr = S(prev), Rf = S(ref);
  const sf off = ((Pr.y - P.y) * Rf.y + (Pr.x - P.x) * Rf.x) + (Pr.z - P.z) * Rf.z;
  if (fabs_bits(off) > sf(h.radius)) return false;
  r.last[k] = hp;
  const sf acc = seg + sf(r.clearance[k]);
  r.clearance[k] = float(acc);
  if (k == 0 && !(acc > sf(F(0x3f8ccccd)))) {
    const V3s q = S(r.point);
    const Vec3 dl0 = V3(P.x - q.x, P.y - q.y, P.z - q.z);
    const sf mx = fmax_sse(fmax_sse(fabs_bits(sf(dl0.z)), fabs_bits(sf(dl0.y))), fabs_bits(sf(dl0.x)));
    const Vec3 dl = mx > sf(0.0f) ? Norm(dl0) : r.fwd;
    const Mat3 b2 = BasisFromDir(dl, r.normal);
    r.fwd = b2.r[2];
    r.normal = b2.r[1];
  }
  ref = hm;
  prev = hp;
  if (k == 0 && sf(F(0x3f400000)) + sf(F(0x3f19999a)) >= sf(r.clearance[0])) {
    r.walkNormal = hm;
    r.walkPoint = hp;
  }
  r.fwd2 = BasisFromDirY(hm, r.fwd).r[2];
  if (j + 1 >= 16) return true;
  Vec3 from, to;
  g.get(j + 1, &from, &to);
  const V3s f0 = S(Norm(V3(sf(to.x) - from.x, sf(to.y) - from.y, sf(to.z) - from.z)));
  const V3s H = S(hm);
  const sf df = dot_xy(H, f0);
  const V3s f1 = S(Norm(V3(f0.x - H.x * df, f0.y - H.y * df, f0.z - H.z * df)));
  const V3s st = {seg * f1.x, seg * f1.y, seg * f1.z};
  Vec3 a = from;
  V3s t = {(H.x * rr + P.x) + st.x, (H.y * rr + P.y) + st.y, (H.z * rr + P.z) + st.z};
  const sf four = F(0x40800000);
  for (int m = j + 1; m < 16; m += 2) {
    const Vec3 tv = V3(t.x, t.y, t.z);
    g.set(m, a, tv);
    g.set(m + 1, tv, V3(t.x - four * H.x, t.y - four * H.y, t.z - four * H.z));
    a = tv;
    t = {st.x + t.x, st.y + t.y, st.z + t.z};
  }
  return true;
}

}  // namespace msm2::wallcorner
