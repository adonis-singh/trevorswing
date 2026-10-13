// WebBlanket's setup (msm2/web_blanket.h). Float operations are the disassembly's, in its operand order.
#include "msm2/web_blanket.h"

#include <initializer_list>
#include <utility>

#include "msm2/launch_wall.h"

namespace msm2::blanket {
namespace {

constexpr float kEye = 10.0f;                         // .rdata 0x52f9bec
const float kParallel = FloatFromBits(0x2edbe6ff);    // .rdata 0x533901c, 1e-10
const float kSteep = FloatFromBits(0x3f666666);       // .rdata 0x53059a8, 0.9

// vucomiss + jne against 0: equal, or unordered.
bool Zero(float a) { return !(a < 0.0f || a > 0.0f); }

constexpr float kCentreLead = 0.2f;                   // .rdata 0x53059a0
constexpr float kMoved = 0.0001f;                     // .rdata 0x52f7dd4
constexpr float kTuck = 0.33f;                        // .rdata 0x530c284
constexpr float kFar = 1e30f;                         // .rdata 0x52f96c0
constexpr float kNoBound = -1048576.0f;               // .rdata 0x52f5aac
constexpr float kOne = 0.25f, kNear = 2.25f, kFarSquare = 6.25f;  // .rdata 0x52f8510, 0x5326b18, 0x5325690: 0.5, 1.5 and 2.5 m squared
constexpr float kFlySpeed = 18.0f, kHeldSpeed = 10000.0f;  // .rdata 0x53599e4, 0x530b3d4
constexpr float kArrived = 0.0025f;                   // .rdata 0x52f9be4
const float kNoRow = FloatFromBits(0x26901d7d);       // .rdata 0x52f8500, 1e-15
// .data 0x99f1fe0: the joints (row, column) from the middle outwards, the order in which joints without a hit look for a placed neighbour.
constexpr uint8_t kOutwards[kJoints][2] = {{3, 3}, {3, 2}, {2, 2}, {2, 3}, {2, 4}, {3, 4}, {4, 4}, {4, 3}, {4, 2}, {4, 1}, {3, 1}, {2, 1},
                                           {1, 1}, {1, 2}, {1, 3}, {1, 4}, {1, 5}, {2, 5}, {3, 5}, {4, 5}, {5, 5}, {5, 4}, {5, 3}, {5, 2},
                                           {5, 1}, {5, 0}, {4, 0}, {3, 0}, {2, 0}, {1, 0}, {0, 0}, {0, 1}, {0, 2}, {0, 3}, {0, 4}, {0, 5}};

// A timer run down by dt (cbe14..cbe30, cb8be..cb8d4): t - dt while t > dt (or dt is negative), else 0.
float RunDown(float t, float dt) { return (t > dt || !(dt >= 0.0f)) ? float(sf(t) - dt) : 0.0f; }

// p through m's rotation: (x r0 + y r1) + z r2 per column.
Vec3 Rotated(const Vec3& p, const Mat4& m) {
  const sf x = p.x, y = p.y, z = p.z;
  return {float((x * m.r[0].x + y * m.r[1].x) + z * m.r[2].x), float((x * m.r[0].y + y * m.r[1].y) + z * m.r[2].y),
          float((x * m.r[0].z + y * m.r[1].z) + z * m.r[2].z)};
}
// p through m: ((x r0 + y r1) + z r2) + r3 per column.
Vec3 Moved(const Vec3& p, const Mat4& m) {
  const sf x = p.x, y = p.y, z = p.z;
  return {float(((x * m.r[0].x + y * m.r[1].x) + z * m.r[2].x) + m.r[3].x), float(((x * m.r[0].y + y * m.r[1].y) + z * m.r[2].y) + m.r[3].y),
          float(((x * m.r[0].z + y * m.r[1].z) + z * m.r[2].z) + m.r[3].z)};
}
// The engine's normalise by the largest component first (cf7b5..cf813 and its copies): v is left when it is zero; the length is returned.
sf Unit(sf& x, sf& y, sf& z) {
  const sf big = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (!(big > sf(0.0f))) return sf(0.0f);
  const sf inv = sf(1.0f) / big;
  y = y * inv, z = z * inv, x = x * inv;
  const sf length = sqrt_ss((y * y + x * x) + z * z), k = sf(1.0f) / length;
  x = x * k, y = y * k, z = z * k;
  return length * big;
}
bool Same(const Vec3& a, const Vec3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

}  // namespace

// 0x16cda80
Mat4 SurfaceFrame(const Mat4& frame, const Mat4* surface) {
  if (!surface) return Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  return Mul(frame, Inverse(*surface));
}

// 0x16cdc90
void Setup(Blanket& b, const SetupIn& in) {
  // cdd3e..cdd88: no direction is up.
  if (Zero(b.direction.x) && Zero(b.direction.y) && Zero(b.direction.z)) b.direction = {0.0f, 1.0f, 0.0f};
  Vec3 centre = in.point;
  if (in.object) {
    if (in.centre) {
      const Mat4 m = Mul(*in.centre, in.objectMatrix);
      centre = {m.r[3].x, m.r[3].y, m.r[3].z};
    }
    // cdeb1..cdfab: the Prius' hints the victim's model has, sixteen at most.
    for (const PriusHint& h : in.hints) {
      if (b.hintCount >= kMaxHints) break;
      if (!h.joint && !h.locator) continue;
      Hint& e = b.hints[b.hintCount++];
      (h.joint ? e.joint : e.locator) = 1;
      e.name = h.name;
      e.nudge = h.nudge;
    }
  }
  const sf nx = b.direction.x, ny = b.direction.y, nz = b.direction.z;
  // cdfc3..ce079: the shot, the direction's negative when the spawn point is the centre.
  sf y = sf(centre.y) - b.spawn.y, z = sf(centre.z) - b.spawn.z, x = sf(centre.x) - b.spawn.x;
  sf sx = -nx, sy = -ny, sz = -nz;
  sf big = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (big > sf(0.0f)) {
    const sf inv = sf(1.0f) / big;
    y = inv * y, z = inv * z, x = inv * x;
    const sf k = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
    sx = k * x, sy = k * y, sz = k * z;
  }
  b.shot = {float(sx), float(sy), float(sz)};
  Vec3 reference = b.shot;
  // ce08c..ce0ec: normalised once more for the test against the direction.
  big = fmax_sse(fmax_sse(fabs_bits(sz), fabs_bits(sy)), fabs_bits(sx));
  if (big > sf(0.0f)) {
    const sf inv = sf(1.0f) / big;
    const sf yy = sy * inv, zz = sz * inv, xx = sx * inv;
    const sf k = sf(1.0f) / sqrt_ss((yy * yy + xx * xx) + zz * zz);
    sx = k * xx, sy = k * yy, sz = k * zz;
  }
  const Vec3 n = Norm(b.direction);
  const sf c0 = sy * n.z - sz * n.y, c1 = sz * n.x - sx * n.z, c2 = sx * n.y - sy * n.x;
  if (!((c1 * c1 + c0 * c0) + c2 * c2 > sf(kParallel))) reference = fabs_bits(float(ny)) >= kSteep ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{0.0f, 1.0f, 0.0f};
  const Vec3 eye{float(sf(kEye) * nx + centre.x), float(sf(kEye) * ny + centre.y), float(sf(kEye) * nz + centre.z)};
  const Mat4 frame = launch::BasisFromUpRef(centre, b.direction, reference);
  const Mat4 from = launch::BasisFromUpRef(b.spawn, b.direction, reference);
  b.frame = frame;
  b.centre = centre;
  b.surfaceFrame = SurfaceFrame(frame, in.surface);
  // ce2a0..ce327: the direction in the frame's space.
  const Mat4 inv = Inverse(frame);
  b.localDirection = {float((ny * inv.r[1].x + nx * inv.r[0].x) + nz * inv.r[2].x), float((nx * inv.r[0].y + ny * inv.r[1].y) + nz * inv.r[2].y),
                      float((nx * inv.r[0].z + ny * inv.r[1].z) + nz * inv.r[2].z)};
  for (int i = 0; i < kGrid; ++i) {
    const sf a = (sf(2.5f) - float(i)) * FloatFromBits(0x3ecccccd);
    for (int j = 0; j < kGrid; ++j) {
      Joint& t = b.joints[i * kGrid + j];
      Query& q = b.queries[i * kGrid + j];
      const sf c = (sf(float(j)) - 2.5f) * FloatFromBits(0x3ecccccd);
      const float pa = crt_powf(fabs_bits(float(a)), b.jointSkew), pc = crt_powf(fabs_bits(float(c)), b.jointSkew);
      const sf ua = fmin_sse(fmax_sse(sf(0.0f) <= a ? sf(pa) : -sf(pa), sf(-1.0f)), sf(1.0f));
      const sf uc = fmin_sse(fmax_sse(sf(0.0f) <= c ? sf(pc) : -sf(pc), sf(-1.0f)), sf(1.0f));
      const sf rim = fmax_sse(fabs_bits(uc), fabs_bits(ua));
      const sf along0 = (uc * b.idealLength) * 0.5f, along2 = (ua * b.idealLength) * 0.5f;
      const sf ix = (along2 * frame.r[2].x + along0 * frame.r[0].x) + frame.r[3].x;
      const sf iy = (along2 * frame.r[2].y + along0 * frame.r[0].y) + frame.r[3].y;
      const sf iz = (along2 * frame.r[2].z + along0 * frame.r[0].z) + frame.r[3].z;
      t.localIdeal = t.local = {float(along0), 0.0f, float(along2)};
      t.ideal = {float(ix), float(iy), float(iz)};
      sf ry = iy - eye.y, rz = iz - eye.z, rx = ix - eye.x;
      const sf far = fmax_sse(fmax_sse(fabs_bits(rz), fabs_bits(ry)), fabs_bits(rx));
      if (far > sf(0.0f)) {
        const sf s = sf(1.0f) / far;
        rx = s * rx, ry = s * ry, rz = s * rz;
        const sf k = sf(1.0f) / sqrt_ss((ry * ry + rx * rx) + rz * rz);
        rx = k * rx, ry = k * ry, rz = k * rz;
      }
      t.ray = {float(rx), float(ry), float(rz)};
      t.from = from;
      t.state = 0;
      t.byNeighbours = t.arrived = 0;
      t.nudge = float((sf(b.outerNudge) - b.centerNudge) * rim + b.centerNudge);
      t.maxInitial = b.maxInitial;
      t.maxStretch = b.maxStretch;
      t.hint = nullptr;
      t.rim = float(fmax_sse(fabs_bits(c), fabs_bits(a)));
      q.flags = uint8_t((q.flags & 0xfe) | 2);
      q.tries = 0;
      q.length = b.maxLineCheck;
      q.timer = 0;
    }
  }
  b.flags |= kSetUp;
}

// 0x16cbd70
void Follow(Blanket& b, float dt, const FollowIn& in) {
  Mat4 m = in.actor;
  b.flags2 &= uint8_t(~1);
  b.actor = m;
  b.retry = RunDown(b.retry, dt);
  // cbe38..cbf62: while `follow` runs the frame is at the victim's centre.
  const bool running = b.follow > dt || !(dt >= 0.0f);
  b.follow = RunDown(b.follow, dt);
  const bool moved = running && in.victim;
  if (moved) {
    m.r[3] = {in.victim->x, in.victim->y, in.victim->z, 1.0f};
    b.surfaceFrame = SurfaceFrame(m, in.surface);
  }
  // cbf6a..cc089: with a surface entity the frame is its place on the surface, through the surface's matrix as it is now.
  if (in.surface) {
    m = Mul(b.surfaceFrame, *in.surface);
    b.flags2 |= 1;
  }
  b.frame = m;
  b.direction = Rotated(b.localDirection, m);
  if (!moved && !in.surface) return;
  // cc1f7..cc24e: the hints are taken back: a hinted joint's place in the frame is its own again and its query starts over.
  if (moved) {
    for (int h = 0; h < b.hintCount; ++h) {
      Hint& hint = b.hints[h];
      if (!hint.at) continue;
      hint.at->local = hint.at->localIdeal;
      hint.query->tries = 0;
      hint.at->hint = nullptr;
      hint.at = nullptr, hint.query = nullptr;
    }
  }
  // cc250..cc550: every joint's ideal place with the frame; when the frame went to the victim its ray again, by the ray it is at, and its query asked.
  const sf cx = m.r[3].x, cy = m.r[3].y, cz = m.r[3].z;
  const sf nx = b.direction.x, ny = b.direction.y, nz = b.direction.z;
  const sf ex = sf(kEye) * nx + cx, ey = sf(kEye) * ny + cy, ez = sf(kEye) * nz + cz;
  for (int k = 0; k < kJoints; ++k) {
    Joint& j = b.joints[k];
    Query& q = b.queries[k];
    const sf lx = j.local.x, ly = j.local.y, lz = j.local.z;
    const sf iy = ((ly * m.r[1].y + lx * m.r[0].y) + lz * m.r[2].y) + cy, iz = ((ly * m.r[1].z + lx * m.r[0].z) + lz * m.r[2].z) + cz,
             ix = ((ly * m.r[1].x + lx * m.r[0].x) + lz * m.r[2].x) + cx;
    j.ideal = {float(ix), float(iy), float(iz)};
    if (!moved) continue;
    sf x, y, z;
    bool turn = true;
    if (q.tries == 0) {
      x = ix - ex, y = iy - ey, z = iz - ez;
    } else {
      x = cx - ix, y = cy - iy, z = cz - iz;
      if (q.tries == 1) {
        const sf along = (x * nx + y * ny) + z * nz;
        x = x - along * nx, y = y - along * ny, z = z - along * nz;
      }
      turn = (y * y + x * x) + z * z > sf(kMoved);
    }
    if (turn) {
      Unit(x, y, z);
      j.ray = {float(x), float(y), float(z)};
    }
    q.flags |= kAsked, b.flags |= kReissue;
  }
  if (!moved) return;
  // cc571..cc93c: each hint the victim's model has goes to the joint nearest to it that has none; that joint's ideal place is the hint's.
  const Mat4 t = InverseAffine(b.frame);
  for (int h = 0; h < b.hintCount; ++h) {
    Hint& hint = b.hints[h];
    if (!hint.locator && !hint.joint) continue;
    const Vec3 p = in.hints[size_t(h)];
    sf best = kFar;
    int nearest = -1;
    for (int k = 0; k < kJoints; ++k) {
      const Joint& j = b.joints[k];
      if (j.hint) continue;
      const sf dy = sf(p.y) - j.ideal.y, dx = sf(p.x) - j.ideal.x, dz = sf(p.z) - j.ideal.z;
      const sf square = (dy * dy + dx * dx) + dz * dz;
      if (square >= best) continue;
      best = square, nearest = k;
    }
    if (nearest < 0) continue;
    Joint& j = b.joints[nearest];
    hint.query = &b.queries[nearest], hint.at = &j;
    j.ideal = p;
    j.hint = &hint;
    const sf px = p.x, py = p.y, pz = p.z;
    j.local = {float((px * t.r[0].x + py * t.r[1].x) + (pz * t.r[2].x + t.r[3].x)), float((px * t.r[0].y + py * t.r[1].y) + (pz * t.r[2].y + t.r[3].y)),
               float((px * t.r[0].z + py * t.r[1].z) + (pz * t.r[2].z + t.r[3].z))};
  }
}

// 0x16ced50 d0fb0..d1312
void Pose(const Blanket& b, std::span<Mat4, kJoints> out) {
  const Mat4 inverse = InverseAffine(b.frame);
  for (int k = 0; k < kJoints; ++k) out[size_t(k)] = Mul(b.joints[k].from, inverse);
}

// 0x16cc990
void Crowd(std::span<const Lying> list) {
  const auto counts = [](const Lying& l) { return l.blanket && 0.0f > l.blanket->dissolve && l.blanket->request == 0 && l.blanket->coverage != 2; };
  // The bounds' centre in the world; (0, -2^20, 0) without an object (.rdata 0x52f5aac).
  struct At {
    sf x, y, z;
  };
  const auto centre = [](const Lying& l) -> At {
    if (!l.object) return {sf(0.0f), sf(kNoBound), sf(0.0f)};
    const Mat4& m = *l.object;
    const sf lx = l.bound.x, ly = l.bound.y, lz = l.bound.z;
    return {((ly * m.r[1].x + lx * m.r[0].x) + lz * m.r[2].x) + m.r[3].x, ((ly * m.r[1].y + lx * m.r[0].y) + lz * m.r[2].y) + m.r[3].y,
            ((ly * m.r[1].z + lx * m.r[0].z) + lz * m.r[2].z) + m.r[3].z};
  };
  const auto apart = [](const At& a, const At& b) {
    const sf dy = a.y - b.y, dx = a.x - b.x, dz = a.z - b.z;
    return (dy * dy + dx * dx) + dz * dz;
  };
  // cc9e8..ccdba: two within 0.5 m become one.
  for (size_t i = 0; i < list.size(); ++i) {
    if (!counts(list[i])) continue;
    const At a = centre(list[i]);
    for (size_t j = i + 1; j < list.size(); ++j) {
      if (!counts(list[j])) continue;
      if (apart(a, centre(list[j])) > sf(kOne)) continue;
      Blanket& first = *list[i].blanket;
      Blanket& second = *list[j].blanket;
      Blanket& newer = second.time > first.time ? second : first;
      Blanket& older = &newer == &first ? second : first;
      const bool steep = fabs_bits(newer.direction.y) >= kSteep;
      Blanket& stays = steep ? newer : older;
      Blanket& goes = steep ? older : newer;
      if (stays.stuckCount < uint32_t(kMaxStuck)) {
        stays.stuck[stays.stuckCount++] = goes.victim;
        goes.request = kDissolve;
      } else {
        goes.request = kDissolveAndUnstick;
      }
      return;
    }
  }
  // ccbdc..ccf42: the first with two more within 1.5 m, or four more within 2.5 m.
  for (size_t i = 0; i < list.size(); ++i) {
    if (!counts(list[i])) continue;
    const At a = centre(list[i]);
    uint32_t near = 1, far = 1;
    for (size_t j = i + 1; j < list.size(); ++j) {
      if (!counts(list[j])) continue;
      const sf d = apart(a, centre(list[j]));
      if (!(d > sf(kNear))) ++near, ++far;
      else if (!(d > sf(kFarSquare))) ++far;
    }
    if (near >= 3 || far >= 5) {
      list[i].blanket->request = kDissolveAndUnstick;
      return;
    }
  }
}

// 0x16cb860
void IssueCollision(Blanket& b, float dt, Env& env) {
  const bool all = (b.flags & kNeedsSetup) || !(0.0f >= b.reissue);
  b.reissue = RunDown(b.reissue, dt);
  if (b.flags & kTimed) {
    b.flags &= uint8_t(~kTimed);
    for (Query& q : b.queries) {
      if (!(q.timer > 0.0f)) continue;
      q.timer = RunDown(q.timer, dt);
      q.flags |= kAsked;
      b.flags |= kTimed | kReissue;
    }
  }
  if (!all && !(b.flags & kReissue)) return;
  b.flags &= uint8_t(~kReissue);
  for (int k = 0; k < kJoints; ++k) {
    Query& q = b.queries[k];
    const Joint& j = b.joints[k];
    if (!all && !(q.flags & kAsked)) continue;
    b.flags |= kPending;
    q.flags = uint8_t((q.flags & 0xfc) | kIssued);
    // cbb47..cbb62: a first ray starts `lead` before the ideal place (half of it at a hinted joint), a later one at it.
    sf lead = 0.0f;
    if (!q.tries) lead = j.hint ? sf(b.lead) * 0.5f : sf(b.lead);
    const sf z = sf(j.ideal.z) - lead * j.ray.z, y = sf(j.ideal.y) - lead * j.ray.y, x = sf(j.ideal.x) - lead * j.ray.x;
    q.start = {float(x), float(y), float(z)};
    const sf length = q.length;
    q.end = {float(length * j.ray.x + x), float(length * j.ray.y + y), float(z + length * j.ray.z)};
    q.handle = env.sweep(k, q.start, q.end, b.radius);
  }
  if (!all) return;
  // cbc5a..cbd10: the centre's sweep.
  const sf nx = b.direction.x, ny = b.direction.y, nz = b.direction.z, length = b.maxLineCheck;
  const sf fz = nz * kCentreLead + b.frame.r[3].z, fy = ny * kCentreLead + b.frame.r[3].y, fx = nx * kCentreLead + b.frame.r[3].x;
  const sf tz = fz - nz * length, ty = fy - ny * length, tx = fx - nx * length;
  b.centreQuery = env.sweep(kJoints, {float(fx), float(fy), float(fz)}, {float(tx), float(ty), float(tz)}, b.radius);
}

// 0x16ce770
void CollectResults(Blanket& b, Env& env) {
  if (b.flags & kNeedsSetup) return;
  const bool pending = b.flags & kPending;
  b.flags &= uint8_t(~kPending);
  for (int k = 0; pending && k < kJoints; ++k) {
    Query& q = b.queries[k];
    Joint& j = b.joints[k];
    if (!(q.flags & kIssued)) continue;
    j.state = kCollectedState;
    q.flags &= 0xfa;
    b.flags |= kCollected | kSettled;
    for (const Hit& h : env.hits(k)) {
      if (!h.valid) continue;
      // The normal against the ray.
      Vec3 n = h.normal;
      if ((sf(n.x) * j.ray.x + sf(n.y) * j.ray.y) + sf(n.z) * j.ray.z > sf(0.0f)) n = {-n.x, -n.y, -n.z};
      if (!h.entity) {
        q.flags |= kHit, q.entity = 0, q.point = h.point, q.normal = n;
        break;
      }
      if ((h.entity == b.victim || !h.character) && !h.excluded) {
        q.flags |= kHit, q.entity = h.entity, q.point = h.point, q.normal = n, q.joint = h.joint, q.local = h.local;
        break;
      }
    }
  }
  // ce9f0..cebb0: the centre's sweep.
  Hit first;
  if (!env.centre(&first)) return;
  b.flags2 |= 2;
  b.surfaceJoint = first.joint;
  b.centreEntity = first.entity;
  if (!first.entity) {
    b.surfacePoint = first.point;
  } else if (first.joint < 0) {
    Mat4 object;
    if (!env.entity(first.entity, &object)) object = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    b.surfacePoint = Rotated(first.point, Inverse(object));
  } else {
    b.surfacePoint = first.local;
  }
}

// 0x16ced50
bool Update(Blanket& b, float dt, Env& env) {
  Mat4 victimObject;
  const bool victim = b.victim && env.entity(b.victim, &victimObject);
  // Whether the handle is the victim's (the original compares the entities; a handle of an entity that is gone is no entity).
  const auto isVictim = [&](uint32_t id, bool there) { return there ? victim && id == b.victim : !victim; };
  if (b.flags & kCollected) {
    b.flags &= uint8_t(~kCollected);
    // cee80..cf4e0: each collected hit within MaxDistFromIdealInitial of the joint's ideal place is where the joint lies.
    for (int k = 0; k < kJoints; ++k) {
      Joint& j = b.joints[k];
      Query& q = b.queries[k];
      if (j.state != kCollectedState || !(q.flags & kHit)) continue;
      Mat4 object, model;
      const bool there = q.entity && env.entity(q.entity, &object);
      if (there && q.joint >= 0) {
        // The point where the hit joint is now.
        if (!env.joint(q.entity, q.joint, &model)) {
          q.flags &= uint8_t(~kHit);
          continue;
        }
        q.point = Moved(Moved(q.local, model), object);
      }
      const sf dx = sf(j.ideal.x) - q.point.x, dy = sf(j.ideal.y) - q.point.y, dz = sf(j.ideal.z) - q.point.z;
      if (!((dy * dy + dx * dx) + dz * dz <= sf(j.maxInitial) * j.maxInitial)) {
        q.flags &= uint8_t(~kHit);
        continue;
      }
      j.state = kPlaced;
      if (q.entity != j.entity) j.arrived = 0;
      if (!there) {
        j.on = kOnWorld, j.entity = 0, j.entityJoint = -1, j.point = q.point, j.pointNormal = q.normal, j.byNeighbours = j.arrived = 0;
      } else if (q.joint < 0) {
        j.on = kOnEntity, j.entity = q.entity, j.entityJoint = -1;
        const Mat4 inverse = Inverse(object);
        j.point = Rotated({float(sf(q.point.x) - object.r[3].x), float(sf(q.point.y) - object.r[3].y), float(sf(q.point.z) - object.r[3].z)}, inverse);
        j.pointNormal = Rotated(q.normal, inverse);
        j.byNeighbours = 0;
      } else {
        j.on = kOnJoint, j.entity = q.entity, j.entityJoint = q.joint, j.point = q.local;
        if (isVictim(q.entity, true)) {
          j.pointNormal = {-j.ray.x, -j.ray.y, -j.ray.z};
          j.byNeighbours = 1;
        } else {
          j.byNeighbours = 0;
          j.pointNormal = Rotated(q.normal, Inverse(Mul(model, object)));
        }
      }
    }
    // cf4fe..cf96e: the joints without a hit, from the middle outwards. Once `retry` has run out such a joint gets a second ray, from its ideal place
    // moved down the first ray, along the sheet towards the middle, and then a third straight to the centre.
    const Mat4 toFrame = InverseAffine(b.frame);
    uint8_t queue[kJoints][2];
    unsigned head = 0, count = 0;
    for (const auto& at : kOutwards) {
      const int k = at[1] + 6 * at[0];
      Joint& j = b.joints[k];
      Query& q = b.queries[k];
      if (j.state != kCollectedState || (q.flags & kHit)) continue;
      if (count != kJoints) {
        queue[(count + head) % kJoints][0] = at[0], queue[(count + head) % kJoints][1] = at[1];
        ++count;
      }
      if (!(0.0f >= b.retry) || q.tries >= 2) continue;
      sf x = sf(b.frame.r[3].x) - j.ideal.x, y = sf(b.frame.r[3].y) - j.ideal.y, z = sf(b.frame.r[3].z) - j.ideal.z;
      if (!((y * y + x * x) + z * z > sf(kMoved))) continue;
      if (q.tries == 0) {
        const sf half = sf(0.5f) * b.idealLength, rim = j.rim;
        const sf ix = ((half * j.ray.x) * kTuck) * rim + j.ideal.x, iy = ((half * j.ray.y) * kTuck) * rim + j.ideal.y,
                 iz = ((half * j.ray.z) * kTuck) * rim + j.ideal.z;
        j.ideal = {float(ix), float(iy), float(iz)};
        const Mat4& m = toFrame;
        j.local = {float((ix * m.r[0].x + iy * m.r[1].x) + (iz * m.r[2].x + m.r[3].x)), float((ix * m.r[0].y + iy * m.r[1].y) + (iz * m.r[2].y + m.r[3].y)),
                   float((ix * m.r[0].z + iy * m.r[1].z) + (iz * m.r[2].z + m.r[3].z))};
        // To the centre, less its part along the direction.
        const sf nx = b.direction.x, ny = b.direction.y, nz = b.direction.z;
        x = sf(b.frame.r[3].x) - ix, y = sf(b.frame.r[3].y) - iy, z = sf(b.frame.r[3].z) - iz;
        const sf along = (ny * y + nx * x) + nz * z;
        x = x - along * nx, y = y - along * ny, z = z - along * nz;
        q.length = float(Unit(x, y, z));
        j.ray = {float(x), float(y), float(z)};
        q.length = float(half + q.length);
        j.maxInitial = fmax_sse(q.length, b.maxInitial);
        j.maxStretch = fmax_sse(float((sf(b.maxStretch) - b.maxInitial) + q.length), b.maxStretch);
        q.tries = 1;
      } else {
        q.tries = 2;
        q.length = float(Unit(x, y, z));
        j.ray = {float(x), float(y), float(z)};
        q.length = float(sf(0.25f) * b.idealLength + q.length);
      }
    }
    // cf974..cfc20: a joint without a hit lies where a placed neighbour does: of its eight, those towards the middle first.
    for (unsigned stalled = 0; count;) {
      --count;
      const int row = queue[head][0], column = queue[head][1];
      head = (head + 1) % kJoints;
      if (stalled > count) break;
      const int dc = column < 3 ? 1 : -1, dr = row < 3 ? 1 : -1;
      const int near[8][2] = {{row + dr, column + dc}, {row + dr, column}, {row, column + dc}, {row - dr, column + dc},
                              {row + dr, column - dc}, {row - dr, column}, {row, column - dc}, {row - dr, column - dc}};
      const Joint* from = nullptr;
      for (const auto& n : near) {
        if (unsigned(n[0]) >= 6 || unsigned(n[1]) >= 6 || b.joints[n[1] + 6 * n[0]].state != kPlaced) continue;
        from = &b.joints[n[1] + 6 * n[0]];
        break;
      }
      if (from) {
        Joint& j = b.joints[column + 6 * row];
        j.state = kPlaced, j.on = from->on, j.entity = from->entity, j.entityJoint = from->entityJoint, j.point = from->point, j.pointNormal = from->pointNormal;
        stalled = 0;
        continue;
      }
      if (count != kJoints) {
        queue[(count + head) % kJoints][0] = uint8_t(row), queue[(count + head) % kJoints][1] = uint8_t(column);
        ++count;
      }
      ++stalled;
    }
  }
  // cfc40..d0190: each placed joint's target: where it lies now, less its nudge along its ray. A joint whose entity is gone, or farther than
  // MaxDistFromIdealStretch from its ideal place, asks for its ray again.
  int placed = 0;
  sf sumX = 0.0f, sumY = 0.0f, sumZ = 0.0f;
  for (int k = 0; k < kJoints; ++k) {
    Joint& j = b.joints[k];
    Query& q = b.queries[k];
    if (j.state != kPlaced) continue;
    Mat4 object, model;
    const bool there = j.entity && env.entity(j.entity, &object);
    sf nudge = j.nudge;
    if (j.hint && j.hint->nudge >= 0.0f) nudge = j.hint->nudge;
    const auto less = [&](const Vec3& p) { return Vec3{float(sf(p.x) - nudge * j.ray.x), float(sf(p.y) - nudge * j.ray.y), float(sf(p.z) - nudge * j.ray.z)}; };
    if (j.on == kOnWorld) {
      j.target = less(j.point), j.normal = j.pointNormal;
    } else if (!there) {
      q.flags |= kAsked, b.flags |= kReissue;
    } else if (j.on == kOnEntity) {
      j.normal = Rotated(j.pointNormal, object);
      j.target = less(Moved(j.point, object));
    } else if (j.on == kOnJoint && env.joint(j.entity, j.entityJoint, &model)) {
      const Mat4 world = Mul(model, object);
      j.target = less(Moved(j.point, world));
      j.normal = isVictim(j.entity, true) ? Vec3{-j.ray.x, -j.ray.y, -j.ray.z} : Rotated(j.pointNormal, world);
    }
    if (there) env.touched(j.entity);
    const sf dy = sf(j.target.y) - j.ideal.y, dx = sf(j.target.x) - j.ideal.x, dz = sf(j.target.z) - j.ideal.z;
    if ((dy * dy + dx * dx) + dz * dz <= sf(j.maxStretch) * j.maxStretch) {
      ++placed;
      sumX = sumX + j.target.x, sumY = sumY + j.target.y, sumZ = sumZ + j.target.z;
    } else {
      q.flags |= kAsked, b.flags |= kReissue;
    }
  }
  if (placed) {
    const sf inv = sf(1.0f) / sf(float(placed));
    b.centre = {float(inv * sumX), float(inv * sumY), float(inv * sumZ)};
  }
  // d01e5..d0eb9: the joints' matrices fly to their targets.
  const Mat4 fromActor = Inverse(b.actor);
  bool any = false, onVictim = false;
  for (int row = 0; row < kGrid; ++row) {
    for (int column = 0; column < kGrid; ++column) {
      Joint& j = b.joints[column + 6 * row];
      if (j.state != kPlaced) continue;
      if (j.byNeighbours) {
        // d027e..d0923: the normal across the placed neighbours that lie elsewhere: left to right against next row to previous row.
        const auto pick = [&](std::initializer_list<std::pair<int, int>> order) -> const Joint* {
          for (const auto& [r, c] : order) {
            if (unsigned(r) >= 6 || unsigned(c) >= 6) continue;
            const Joint& o = b.joints[c + 6 * r];
            if (o.state == kPlaced && !Same(j.target, o.target)) return &o;
          }
          return &j;
        };
        const Joint* left = pick({{row, column - 1}, {row - 1, column - 1}, {row + 1, column - 1}});
        const Joint* right = pick({{row, column + 1}, {row + 1, column + 1}, {row - 1, column + 1}});
        const Joint* next = pick({{row + 1, column}, {row + 1, column - 1}, {row + 1, column + 1}});
        const Joint* previous = pick({{row - 1, column}, {row - 1, column + 1}, {row - 1, column - 1}});
        const sf ax = sf(left->target.x) - right->target.x, az = sf(left->target.z) - right->target.z, ay = sf(left->target.y) - right->target.y;
        const sf bx = sf(next->target.x) - previous->target.x, by = sf(next->target.y) - previous->target.y, bz = sf(next->target.z) - previous->target.z;
        sf nx = by * az - bz * ay, ny = bz * ax - bx * az, nz = bx * ay - by * ax;
        if (fabs_bits(nx) > sf(kMoved) || fabs_bits(ny) > sf(kMoved) || fabs_bits(nz) > sf(kMoved)) {
          const sf big = fmax_sse(fmax_sse(fabs_bits(nz), fabs_bits(ny)), fabs_bits(nx));
          if (big > sf(0.0f)) {
            const sf inv = sf(1.0f) / big;
            ny = ny * inv, nz = nz * inv, nx = nx * inv;
            const sf k = sf(1.0f) / sqrt_ss((ny * ny + nx * nx) + nz * nz);
            nx = k * nx, ny = k * ny, nz = k * nz;
          }
          j.normal = {float(nx), float(ny), float(nz)};
        }
      }
      any = true;
      Mat4 held;
      onVictim |= isVictim(j.entity, j.entity && env.entity(j.entity, &held));
      // d094d..d0a69: the reference of the joint's matrix is towards the next column's target (from the previous one's at the last column).
      const Joint& beside = b.joints[(column == 5 ? 4 : column + 1) + 6 * row];
      sf tx = sf(beside.target.x) - j.target.x, ty = sf(beside.target.y) - j.target.y, tz = sf(beside.target.z) - j.target.z;
      {
        const sf big = fmax_sse(fmax_sse(fabs_bits(tz), fabs_bits(ty)), fabs_bits(tx));
        if (big > sf(0.0f)) {
          const sf inv = sf(1.0f) / big;
          ty = inv * ty, tz = inv * tz, tx = inv * tx;
          const sf k = sf(1.0f) / sqrt_ss((ty * ty + tx * tx) + tz * tz);
          tx = k * tx, ty = k * ty, tz = k * tz;
        }
      }
      const Vec3 reference = column == 5 ? Vec3{-float(tx), -float(ty), -float(tz)} : Vec3{float(tx), float(ty), float(tz)};
      // d0a76..d0ae0: a joint still flying moves with the actor.
      if (!j.arrived && (b.flags2 & 1)) j.from = Mul(Mul(j.from, fromActor), b.frame);
      // d0ae8..d0c4d: towards the target at 1 m/s to 18 m/s by the distance (two metres and more: 18), held to it once arrived.
      const sf cx = j.from.r[3].x, cy = j.from.r[3].y, cz = j.from.r[3].z;
      const sf dx = sf(j.target.x) - cx, dz = sf(j.target.z) - cz, dy = sf(j.target.y) - cy;
      const sf big = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx)), inv = sf(1.0f) / big;
      const sf sz = inv * dz, sy = inv * dy, sx = inv * dx;
      const sf length = sqrt_ss((sy * sy + sx * sx) + sz * sz) * big;
      const sf distance = sf(0.0f) < big ? length : sf(0.0f);
      const sf part = fmin_sse(fmax_sse(distance * 0.5f, sf(0.0f)), sf(1.0f));
      const sf speed = (sf(j.arrived ? kHeldSpeed : kFlySpeed) - 1.0f) * part + 1.0f;
      const sf turn = distance > sf(0.0f) ? (speed * dt) / distance : sf(1.0f);
      const Vec3 at{MoveTowards(float(cx), j.target.x, float(speed), dt), MoveTowards(float(cy), j.target.y, float(speed), dt),
                    MoveTowards(float(cz), j.target.z, float(speed), dt)};
      const Vec3 up = SlerpDir({j.from.r[1].x, j.from.r[1].y, j.from.r[1].z}, j.normal, float(fmin_sse(fmax_sse(turn, sf(0.0f)), sf(1.0f))));
      const sf ex = sf(at.x) - j.target.x, ey = sf(at.y) - j.target.y, ez = sf(at.z) - j.target.z;
      if (!((ey * ey + ex * ex) + ez * ez > sf(kArrived))) j.arrived = 1;
      j.from = launch::BasisFromUpRef(at, up, reference);
      // d0cea..d0e8a: the rows at the actor's scale.
      const float scale[3] = {b.scale.x, b.scale.y, b.scale.z};
      for (int r = 0; r < 3; ++r) {
        Vec4& v = j.from.r[r];
        const sf x = v.x, y = v.y, z = v.z, square = (x * x + y * y) + z * z, k = sf(scale[r]) / sqrt_ss(square);
        if (square < sf(kNoRow)) v.x = scale[r], v.y = 0.0f, v.z = 0.0f;
        else v.x = float(k * x), v.y = float(k * y), v.z = float(k * z);
      }
    }
  }
  // d0ebf..d0fab: with every query answered and no placed joint on the victim, the blanket dissolves.
  if (b.reissue == 0.0f && !(b.flags & (kReissue | kPending)) && 0.0f > b.dissolve && !(any && onVictim)) {
    b.flags2 &= uint8_t(~8);
    b.dissolve = b.dissolveTime;
    return true;
  }
  return false;
}

}  // namespace msm2::blanket
