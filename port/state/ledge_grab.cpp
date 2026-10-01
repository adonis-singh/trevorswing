// HeroTransitionManager TransitionLedgeGrab 0x1110150 (docs/re/swing-state-machine.md, "TransitionLedgeGrab").
#include "msm2/state_ledge_grab.h"

#include <cstring>

namespace msm2::state {
namespace {

float F(uint32_t b) { return __builtin_bit_cast(float, b); }
bool Bit(uint32_t v, int b) { return (v >> b) & 1; }
Vec3 Xyz(const Vec4& v) { return {v.x, v.y, v.z}; }

}  // namespace

bool TransitionLedgeGrab(uint32_t flags, const LedgeGrabInput& in, uint8_t& f7fe, const LedgeGrabConfig& cfg,
                         LedgeGrabWorld& w) {
  bool blocked;
  if (f7fe) {
    blocked = f7fe == 1;
  } else {
    blocked = w.InNoTraversalVolume();
    f7fe = uint8_t((blocked ^ 1) + 1);
  }
  if (blocked) return false;
  const bool b0 = flags & 1, b1 = (flags >> 1) & 1, b2 = (flags >> 2) & 1, b3 = (flags >> 3) & 1;
  const bool b4 = (flags >> 4) & 1;

  const bool pressed = w.GrabPressed();
  const bool stick = !(in.g181c >= in.f7d4);
  const bool alt = (in.f802 & 0x40) && stick;
  if (!b1 && !pressed && !alt) return false;
  Mat4 basis = in.basis;
  if (!b2 && stick) basis = BasisFromDirPos(Xyz(in.basis.r[3]), in.dir, {0.0f, 1.0f, 0.0f});
  if (b0 && in.g181c > in.f7d4) return false;
  if (!b1 && (Bit(in.f7d0, 1) || Bit(in.f7c0, 15))) return false;
  if (!w.HasHunter()) return false;
  float range = cfg.range;
  if (!pressed) {
    if (b3) range = cfg.rangeFlag3;
    else if (alt && !b1) range = cfg.rangeAlt;
  }

  wallprobe::LedgeQuery q = wallprobe::default_query();
  q.include |= 1;
  q.basis = basis;
  q.maxBehind = cfg.maxBehind;
  q.maxLateral = cfg.maxLateral;
  q.maxAhead = range;
  q.maxDy = float(fmax_sse(sf(cfg.maxDy), sf(cfg.maxDyPath5)));
  q.minDy = 0.25f;
  q.minDyBehind = 1.5f;
  q.align0 = crt_cosf(float(sf(F(0x3c8efa35)) * cfg.alignDeg0));
  q.align1 = crt_cosf(float(sf(F(0x3c8efa35)) * cfg.alignDeg1));
  q.fwd0 = cfg.fwd0;
  q.fwd1 = cfg.fwd1;
  q.minFacing = F(0x3e99999a);
  q.side0 = F(0x3f19999a), q.side1 = F(0x3ecccccd), q.face0 = F(0x3f333333), q.face1 = F(0x3f666666);
  q.snapBehind = 1;
  wallprobe::LedgeHit hit;
  if (!w.HunterQuery(q, &hit)) {
    q.maxDy = cfg.maxDyRetry;
    q.include |= 0x200;
    if (!w.HunterQuery(q, &hit)) return false;
  }
  ledge::Entry ref;
  w.FromHit(ref, hit);
  const sf radius = in.moverRadius;
  const sf reach = radius + 0.25f;
  float walked = 0.0f;
  if (!w.Walk(ref, 0, float(reach), &walked)) w.WalkOn(ref, float(sf(walked) - reach));
  if (!w.Walk(ref, 1, float(reach), &walked)) w.WalkOn(ref, float(reach - walked));
  if (in.mover45f && !b0 && !((sf(ref.point.y) - in.mover380).v >= F(0x3f99999a))) return false;

  const uint64_t entity = w.Resolve(ref.handle);
  const uint8_t* path = w.LedgePath(entity);
  if (w.StandingLedge(ref, in.g7a90)) return false;
  if (!w.HangValid(ref.point, ref.side)) return false;
  if (alt && w.PathFlag(path, 9) && !b0) return w.WallRunLedge(ref, float(radius), in.moverHeight, b4);

  const Vec3 A = Xyz(in.basis.r[3]);
  const sf dy = sf(ref.point.y) - A.y;
  const bool f4 = w.PathFlag(path, 4);
  const bool f5 = w.PathFlag(path, 5);
  bool path5 = f5 && (!f4 || !(in.f7ff & 4));
  if (!f4 && !path5) return false;
  if (Bit(in.f7c0, 18) || Bit(in.f7c4, 4) || Bit(in.f7c4, 8)) return false;
  uint32_t bits;
  __builtin_memcpy(&bits, path + 0x78, 4);

  // Clearance: in front of the ledge (along its side) a capsule from the hero to radius short of the ledge,
  // then over it and down onto it.
  const sf Px = ref.point.x, Py = ref.point.y, Pz = ref.point.z;
  const sf Nx = ref.side.x, Ny = ref.side.y, Nz = ref.side.z;
  const sf dx = Px - A.x, dz = Pz - A.z;
  const sf ahead = ((sf(ref.point.y) - A.y) * Ny + Nx * dx) + Nz * dz;
  const bool front = ahead.v > float(radius * F(0xbe800000));
  const sf startY = sf(in.moverHeight) + A.y;
  Vec3 start{A.x, float(startY), A.z};
  sf cap;
  if (front) {
    const sf q2 = dz * dz + dx * dx;
    const sf k = radius / sqrt_ss(q2);
    const bool tiny = q2.v < F(0x26901d7d);
    const Vec3 end{float((tiny ? radius : dx * k) + Px), float(startY), float((tiny ? sf(0.0f) : dz * k) + Pz)};
    cap = radius * F(0x3f4ccccd);
    if (w.Capsule(start, end, float(cap))) return false;
    start = end;
  } else {
    cap = radius * F(0x3f4ccccd);
  }
  const sf up = Py + 1.25f;
  const Vec3 over{float(Nx * reach + Px), float(up + reach * Ny), float(Pz + reach * Nz)};
  const sf back = sf(F(0x3f733333)) - radius;
  const Vec3 onto{float(Px - back * Nx), float(up - back * Ny), float(Pz - back * Nz)};
  const int h1 = w.Capsule(start, over, float(cap));
  const int h2 = Bit(bits, 19) ? 0 : w.Capsule(over, onto, float(cap));
  if (h1 || h2) return false;

  // Behind: two probes from the hero toward the ledge at a third and two thirds of its height; the ledge is
  // clear when either misses or the far hit is beyond the ledge, near when the near hit is short of it.
  bool clear = front, near = false;
  if (!front) {
    const sf ay = A.y;
    const sf h = Py - ay;
    const Vec3 dir = Norm({float(dx), 0.0f, float(dz)});
    const sf ex = Px - A.x, ez = Pz - A.z;
    const sf m = fmax_sse(fabs_bits(ex), fabs_bits(ez));
    const sf kk = sf(1.0f) / m;
    const sf a = kk * ez, b = kk * ex;
    const sf len = sf(0.0f).v < m.v ? m * sqrt_ss(b * b + a * a) : sf(0.0f);
    const Vec3 p1{A.x, float(h * F(0x3ea8f5c3) + ay), A.z};
    const Vec3 p2{A.x, float(h * F(0x3f28f5c3) + ay), A.z};
    const sf s = fmax_sse(len + len, sf(4.0f));
    const sf ox = s * dir.x, oy = s * dir.y, oz = s * dir.z;
    const Vec3 e1{float(ox + A.x), float(sf(p1.y) + oy), float(sf(A.z) + oz)};
    const int r1 = w.Capsule(p1, e1, F(0x3e4ccccd));
    const Vec3 e2{float(ox + p2.x), float(oy + p2.y), float(oz + p2.z)};
    const int r2 = w.Capsule(p2, e2, F(0x3e4ccccd));
    if (r1 && r2) {
      const Vec3 hp1 = w.HitPosition(r1);
      const sf d1 = LenXZ_MaxZX(sf(A.x) - hp1.x, sf(A.z) - hp1.z);
      const Vec3 hp2 = w.HitPosition(r2);
      const sf d2 = LenXZ_MaxZX(sf(A.x) - hp2.x, sf(A.z) - hp2.z);
      clear = fmax_sse(d2, d1).v > float(len + F(0x3f19999a));
      near = float(len - F(0x3ea8f5c3)) > fmin_sse(d2, d1).v;
    } else {
      clear = true;
    }
  }
  const float limit = path5 && clear ? cfg.maxDyPath5 : cfg.maxDy;
  if (!(limit >= dy.v)) return false;

  uint32_t anim = 0, second = 0;
  bool jump = false, scale = false, mount = false;
  if (path5 && !(!clear && f4 && !Bit(bits, 12))) {
    if (near) return false;
    path5 = clear;
    if (dy.v > 3.5f) {
      if (clear || front || (!pressed && !b1)) return false;
      anim = 0x8753d1dc, second = 0x733000ca, jump = true;
    } else if (dy.v > 2.25f || front) {
      anim = front ? 0xd266076b : clear ? 0x96c2951a : 0x95da7c6d;
      second = 0x2ac33e5c, scale = true;
    } else if (dy.v > F(0x3f8ccccd)) {
      anim = clear ? 0x8fd9a45b : 0x8cc14d2c;
      second = 0x2f0fd49d, scale = true;
    } else {
      anim = 0xb6fab778, second = 0xdf4d0c3b;
    }
  } else {
    if (f4 && !Bit(bits, 12)) {
      if (dy.v > 3.0f) {
        if (!pressed && !b1) return false;
        anim = 0x8753d1dc, second = 0x733000ca, jump = true;
      } else if (!front) {
        mount = true;
      }
    }
    path5 = false;
  }

  if (mount) {
    LedgeMountData m{};
    m.id = w.EntityId(ref.handle);
    m.t = ref.t;
    m.flag = ref.flag;
    m.point = ref.point;
    m.side = ref.side;
    if (!w.Mount(m)) return false;
  } else {
    const bool f1c0 = w.HasF1c0();
    if (f1c0) {
      anim = 0xe3307ec9, second = 0x49a6a98c, jump = false;
    } else if (!anim) {
      return false;
    }
    LedgeGrabRequest r{};
    r.jump = jump;
    r.anim = anim, r.second = second;
    r.path5 = path5, r.scale = scale, r.f1c0 = f1c0;
    r.entity = entity, r.t = ref.t, r.flag = ref.flag;
    if (!w.RequestScaledLedge(r)) return false;
  }
  if (!w.KeepButton()) w.ConsumeGrab();
  return true;
}

ScaledLedgeJumpData LedgeGrabRequestData(const LedgeGrabRequest& r, uint32_t typeId, const uint8_t (&handle)[8]) {
  ScaledLedgeJumpData q;
  std::memset(&q, 0, sizeof q);
  ScaledLedgeData& d = q.d;
  d.typeId = typeId;
  d.base04[0] = r.jump ? 0x70 : 0x6c;
  std::memcpy(d.handle, handle, 8);
  d.t = r.t;
  d.flag = r.flag;
  d.localDir = {-0.0f, -0.0f, -1.0f};
  d.anim = r.anim;
  d.rate = 1.0f;
  d.f65 = r.path5;
  d.f66 = 1;
  if (r.jump) {
    q.jumpAnim = r.second;
    d.grab = d.f6a = 1;
  } else {
    d.hash2 = r.second;
    d.grab = r.scale;
    d.f61 = r.f1c0;
  }
  return q;
}

}  // namespace msm2::state
