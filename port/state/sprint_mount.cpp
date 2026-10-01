// HeroStateSprintMount / HeroStateSprintMountToVault processor: OnEnter 0x1318650 (ToVault 0x131da30), chooser
// vf26 0x13198c0 and its turn helper 0x131a320, update 0x131a550, OnExit 0x1319690
// (docs/re/abilities/sprint-mount.md).
#include "msm2/state_sprint_mount.h"

#include <cstring>

#include "../math/sse.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

// vucomiss 0, x; jne: an unordered compare counts as equal.
bool Nonzero(float x) { return x < 0.0f || x > 0.0f; }

bool Finite(float x) { return (__builtin_bit_cast(uint32_t, x) & 0x7f800000u) != 0x7f800000u; }

float ClampRate(float r) { return fmin_sse(fmax_sse(r, -20.0f), 20.0f); }

Vec3 Xyz(const Vec4& v) { return {v.x, v.y, v.z}; }

// 0x3127b50: angle from a to b about +Y.
float SignedAngle(const Vec3& a, const Vec3& b) {
  const sf d = fmin_sse(fmax_sse((sf(a.y) * b.y + sf(b.x) * a.x) + sf(b.z) * a.z, sf(-1.0f)), sf(1.0f));
  const sf cy = sf(b.x) * a.z - sf(a.x) * b.z;
  return float(sf(Acos(float(d))) * (sf(0.0f) <= cy ? 1.0f : -1.0f));
}

// 0x13198c0 side rule from the clip playing at entry.
uint8_t EntrySide(const SprintMountPick& in) {
  if (in.phase > 0.5f) return 1;
  if (in.phase > -0.5f) return in.forward == 0;
  return 0;
}

// The four clip assignments after a finished lead-in or turn clip (0x131a550).
void StartMount(SprintMountProc& p, SprintMountWorld& w) {
  AnimClip* c = w.Request(p.s.anim);
  w.Warp(c);
  w.Rate(p.s.rate);
}

// 0x131a550 graph distance variables: m = vmaxss(|dz|, |dx|).
void DistVars(const Mat4& t, SprintMountWorld& w) {
  const Vec3 a = w.ActorPosition();
  const sf dx = sf(t.r[3].x) - a.x, dz = sf(t.r[3].z) - a.z;
  const sf m = fmax_sse(fabs_bits(dz), fabs_bits(dx));
  const sf r = sf(1.0f) / m;
  const sf xx = r * dx, zz = r * dz;
  const Vec3 a2 = w.ActorPosition();
  const sf dy = sf(t.r[3].y) - a2.y;
  const sf l = sqrt_ss(xx * xx + zz * zz) * m;
  w.GraphVar(0x76830dab, float(sf(0.0f) < m ? l : sf(0.0f)));
  w.GraphVar(0xf6e5e8c1, float(dy));
}

}  // namespace

void SprintMountTurn(SprintMountProc& p, uint32_t anim, bool flag, uint8_t* side, uint32_t* turnAnim, float* turn,
                     SprintMountWorld& w) {
  (void)p;
  *turnAnim = 0;
  *turn = 0.0f;
  const Mat4 a = w.ActorMatrix();
  const Mat4 b = w.TargetBasis();
  const sf dz = sf(b.r[3].z) - a.r[3].z, dx = sf(b.r[3].x) - a.r[3].x;
  const sf m = fmax_sse(fmax_sse(fabs_bits(dz), sf(0.0f)), fabs_bits(dx));
  Vec3 v = Xyz(a.r[2]);
  if (m > sf(0.0f)) {
    const sf r = sf(1.0f) / m;
    const sf z = dz * r, x = dx * r;
    const sf k = sf(1.0f) / sqrt_ss(z * z + x * x);
    v = {float(k * x), 0.0f, float(k * z)};
  }
  const float ang = SignedAngle(Xyz(a.r[2]), v);
  if (!(fabs_bits(ang) >= F(0x3f860a92))) return;
  const sf q = Sat((sf(ang) - F(0xc0490fdb)) * F(0x3e22f983));
  *turn = float(detail::floor_ss(((((q - 0.5f) + q) - 0.5f) * 4.0f) + 0.5f) * 0.25f);
  if ((flag && !*side) || anim == 0x47ff383c || anim == 0x14ab83b5 || anim == 0xad486500 || anim == 0x1ef98d21) {
    *turnAnim = 0x7d4e8578;
    if (!(0.75f >= *turn)) *side = 1;
  }
  if ((flag && *side) || anim == 0xbdf0055f || anim == 0xeea4bed6 || anim == 0x57475863 || anim == 0xe4f6b042) {
    *turnAnim = 0x8741b81b;
    if (-0.75f > *turn) *side = 0;
  }
}

void SprintMountChoose(SprintMountProc& p, bool vault, const SprintMountPick& in, SprintMountClips* o,
                       SprintMountWorld& w) {
  if (vault) {
    o->anim = p.vaultA;
    return;
  }
  o->lead = 0;
  o->anim = 0;
  o->exit = 0;
  bool hang = false, ledge = false, drop = false, step = false, run = false;
  uint8_t side = 0;
  switch (in.prev) {
    case 0x4cb814b8: case 0x14ab83b5: case 0x47ff383c: case 0xadc63069: case 0xdb318ed2:
      ledge = true;
      break;
    case 0x838832d5: case 0xb6b729db: case 0xbdf0055f: case 0xeea4bed6: case 0xf57f8c6e:
      ledge = true, side = 1;
      break;
    case 0x0cc72261:
      drop = true, side = 1;
      break;
    case 0x228920dd:
      drop = true;
      break;
    case 0x6cbf2f55:
      hang = true, side = 1;
      break;
    case 0x42f12de9:
      hang = true;
      break;
    case 0xbc41fbf5: case 0xfe51892e: case 0x88a63795:
      step = true, side = 1;
      break;
    case 0xa6e83529: case 0xd01f8b92:
      step = true;
      break;
    case 0xdfaef7c8: case 0xafd5ec47:
      run = true, side = EntrySide(in);
      break;
    default:
      side = EntrySide(in);
      run = !(0.0f >= w.MoverF6dc());
  }
  o->flags2 = run;
  if (in.f23) {
    o->anim = 0xbc41fbf5;
    o->chainExit = 1;
    o->chainSide = 0;
    return;
  }
  if (in.prev == 0x3b360b5b) {
    o->anim = 0xb8014dc8;
    o->exit = 0x712efe2a;
    return;
  }
  if (in.prev == 0x157809e7) {
    o->anim = 0x420e70ab;
    o->exit = 0x5f60fc96;
    return;
  }
  if (run && in.height >= 0.7f && !(in.height > F(0x3fa66666)) && 2.5f > in.dist &&
      !(sf(in.height) + in.ground >= sf(5.0f))) {
    bool mantle = false;
    if (in.nextDist > F(0x4089999a)) {
      const sf lim = sf(Ramp(in.nextDist, 2.0f, 6.0f)) * F(0x3f8ccccd) + 1.0f;
      mantle = !(fabs_bits(in.nextHeight) >= float(lim)) && !(fabs_bits(in.align) >= F(0x3f333333));
    }
    const bool behind = !(in.nextDist >= 0.0f);
    bool normal;
    if (w.CameraOption(0x100)) normal = true;
    else if (mantle) normal = false;
    else normal = !behind || in.f21 || in.f22;
    if (normal) {
      o->chainExit = 1;
      o->chainSide = side;
      if (F(0x3f99999a) > in.height && F(0x3f99999a) > in.dist) o->anim = side ? 0xa6e83529 : 0x88a63795;
      else o->anim = side ? 0xd01f8b92 : 0xfe51892e;
    } else {
      o->maxAngle = 45.0f;
      o->anim = side ? 0x3b360b5b : 0x157809e7;
    }
    return;
  }
  uint32_t e = 0;
  if (hang) e = o->lead = side ? 0x59b6ce8a : 0x77f8cc36;
  if (step) e = o->lead = side ? 0xe4f6b042 : 0x1ef98d21;
  if (ledge) e = o->lead = 0;
  if (run) e = o->lead = (!(in.phase >= -0.5f) || in.phase > 0.5f) ? (side ? 0x1605bdfa : 0xec0a8099) : 0;
  if (drop) e = o->lead = side ? 0x57475863 : 0xad486500;
  if (!e) e = in.prev;
  SprintMountTurn(p, e, run, &side, &o->turnAnim, &o->turn, w);
  if (in.height > 0.7f) {
    if (o->turnAnim) {
      o->anim = side ? 0xc230c642 : 0xdbf08a6f;
    } else if (F(0x3f99999a) > in.height && F(0x3f99999a) > in.dist) {
      if (step) o->lead = 0, o->anim = side ? 0x69a11c35 : 0x47ef1e89;
      else o->anim = side ? 0xa6e83529 : 0x88a63795;
      o->chainExit = 1;
      o->chainSide = side == 0;
    } else {
      o->chainExit = 1;
      o->chainSide = side;
      o->anim = side ? 0xd01f8b92 : 0xfe51892e;
    }
  } else if (!(in.height >= -1.0f)) {
    o->anim = 2.0f > in.dist ? (side ? 0x228920dd : 0x0cc72261) : (side ? 0x42f12de9 : 0x6cbf2f55);
  } else if (o->turnAnim) {
    o->anim = side ? 0xc230c642 : 0xdbf08a6f;
    o->exit = side ? 0x47ff383c : 0xbdf0055f;
  } else if (3.0f > in.dist) {
    o->anim = side ? 0xadc63069 : 0x838832d5;
    o->exit = side ? 0x14ab83b5 : 0xeea4bed6;
  } else {
    o->anim = side ? 0xdb318ed2 : 0xf57f8c6e;
    o->exit = side ? 0x47ff383c : 0xbdf0055f;
  }
}

void SprintMountOnEnter(SprintMountProc& p, bool vault, const SprintMountData& d, SprintMountWorld& w) {
  if (vault) {
    p.vaultA = d.vaultA;
    p.vaultB = d.vaultB;
    if (d.variant != -1) w.VaultVariant(d.variant);
  }
  w.BaseOnEnter(d.d);
  AnimClip* cur = w.CurrentClip();
  const sf phase = sf(0.0f) > sf(cur->f3d0) ? sf(0.0f) : (sf(cur->to) - cur->from) * cur->blend + cur->from;
  const bool forward = !(cur->from >= cur->to);
  const Mat4 t = w.TargetBasis();
  const Vec3 a = w.ActorPosition();
  const sf dz = sf(t.r[3].z) - a.z, dx = sf(t.r[3].x) - a.x;
  const sf m = fmax_sse(fabs_bits(dx), fabs_bits(dz));
  const sf r = sf(1.0f) / m;
  const sf zz = dz * r, xx = dx * r;
  const sf dist = sf(0.0f) < m ? m * sqrt_ss(xx * xx + zz * zz) : sf(0.0f);
  const Vec3 a2 = w.ActorPosition();
  const sf dy = sf(t.r[3].y) - a2.y;
  w.GraphReset();
  w.GraphVar(0x76830dab, float(dist));
  w.GraphVar(0xf6e5e8c1, float(dy));
  w.GraphVar(0x995ee29c, 0.0f);
  w.ProcFlags(1);
  p.lead = p.turning = p.exitAlign = p.setRate = 0;
  p.leadAnim = p.turnAnim = 0;
  p.exitAnim = 0;
  p.turn = 0.0f;
  p.maxAngle = F(0x7149f2ca);
  p.chainExit = p.chainSide = 0;
  for (uint32_t& id : p.ignore) id = 0;
  bool flags2 = false;
  if (!d.animSet) {
    SprintMountPick in{cur->hash, float(dist), float(dy), float(phase), 10.0f, 0.0f, -1.0f, 0.0f,
                       forward, d.f87, d.f88, d.f89};
    SprintMountClips o{0, 0, 0, 0, 0.0f, F(0x7149f2ca), 0, 0, 0};
    if (Nonzero(d.next.x) || Nonzero(d.next.y) || Nonzero(d.next.z)) {
      const sf ez = sf(d.next.z) - t.r[3].z, ey = sf(d.next.y) - t.r[3].y, ex = sf(d.next.x) - t.r[3].x;
      const sf m2 = fmax_sse(fabs_bits(ex), fmax_sse(fabs_bits(ez), sf(0.0f)));
      sf nx = ex, nz = ez;
      if (m2 > sf(0.0f)) {
        const sf r2 = sf(1.0f) / m2;
        const sf za = ez * r2, xa = ex * r2;
        const sf k = sf(1.0f) / sqrt_ss(xa * xa + za * za);
        nz = za * k, nx = xa * k;
      }
      const Vec3& ln = p.s.ledge->normal;
      const Vec3 n = Norm({ln.x, float(sf(ln.y) - ln.y), ln.z});
      const sf r3 = sf(1.0f) / m2;
      const sf zb = ez * r3, xb = ex * r3;
      const sf l2 = sqrt_ss(xb * xb + zb * zb);
      in.nextDist = float(sf(0.0f) < m2 ? l2 * m2 : sf(0.0f));
      in.nextHeight = float(ey);
      in.align = float(nx * n.x + nz * n.z);
    }
    const Vec3 a3 = w.ActorPosition();
    const sf gz = sf(t.r[3].z) - a3.z, gx = sf(t.r[3].x) - a3.x;
    const sf s = gx * gx + gz * gz;
    const sf k = sf(1.0f) / sqrt_ss(s);
    const sf k2 = k + k;
    const bool tiny = s < sf(F(0x26901d7d));
    const sf oz = (tiny ? sf(0.0f) : k2 * gz) + t.r[3].z;
    const sf ox = (tiny ? sf(2.0f) : k2 * gx) + t.r[3].x;
    const Vec3 from{float(ox), float(sf(2.0f) + t.r[3].y), float(oz)};
    const Vec3 to{float(ox), float(sf(t.r[3].y) - 8.0f), float(oz)};
    Vec3 hit;
    if (w.GroundRay(from, to, &hit)) in.ground = float(sf(w.ActorPosition().y) - hit.y);
    SprintMountChoose(p, vault, in, &o, w);
    p.leadAnim = o.lead;
    p.turnAnim = o.turnAnim;
    p.s.anim = o.anim;
    p.exitAnim = o.exit;
    p.turn = o.turn;
    p.maxAngle = fmin_sse(p.maxAngle, o.maxAngle);
    p.chainExit = o.chainExit;
    p.chainSide = o.chainSide;
    flags2 = o.flags2;
  } else {
    p.leadAnim = d.leadAnim;
    p.exitAnim = d.exitAnim;
    p.turnAnim = d.turnAnim;
  }
  w.ClipSetup();
  if (p.leadAnim) p.lead = 1;
  if (p.turnAnim) p.turning = 1;
  float rate = p.s.rate;
  if (d.timed) {
    const sf ft = narrow(sd(w.FrameTime()));
    const sf v = fmax_sse((ft * cur->rate + sf(cur->duration) * cur->phase) - cur->duration, sf(0.0f));
    rate = ft >= sf(0.01f) ? float(v / ft) : 1.0f;
  }
  AnimClip* clip;
  if (p.lead) {
    if (flags2) w.ProcFlags2(false, false, false);
    clip = w.Request(p.leadAnim);
    w.GraphReset();
    float times[4];
    const uint32_t n = w.EventTimes(0xf7b9026f, times, 4);
    const float lt = w.LayerTime();
    const float dur = w.LayerDuration();
    p.leadEnd = dur;
    for (uint32_t i = 0; i < n; ++i) {
      if (sf(times[i]) - F(0x3d8f5c29) > sf(lt)) {
        p.leadEnd = times[i];
        break;
      }
    }
    if (p.leadEnd >= dur && n) p.leadEnd = times[0];
  } else if (p.turning) {
    w.GraphVar(0x995ee29c, p.turn);
    clip = w.Request(p.turnAnim);
  } else {
    clip = w.Request(p.s.anim);
    w.GraphReset();
    w.Warp(clip);
  }
  if (clip) {
    if (Finite(rate)) {
      clip->rate = ClampRate(rate);
      clip->flags |= 1;
    }
    p.setRate = 1;
  }
  w.TraversalEnter();
  const uint32_t self = w.SelfId();
  w.Event(0x1cb7fec9, self, false, true);
  const uint32_t ent = w.LedgeEntity();
  if (ent && w.EntityExists(ent)) w.Event(0xd237ff2f, ent, true, false);
  if (w.CameraTarget()) {
    w.CameraTargetBlend(0.25f);
    uint32_t h;
    const AnimClip* c = w.ClipFor(p.s.anim, &h);
    if (c) {
      const Mat4 m0 = Mul(w.SampleBone(c, 0.0f, 0x6fa4c3e9), w.ActorMatrix());
      const Mat4 m1 = Mul(w.SampleBone(c, c->duration, 0x6fa4c3e9), w.ActorMatrix());
      const Mat4 tw = w.TargetWorld();
      const Mat4 am = w.ActorMatrix();
      const Mat4 up = w.ActorWorld();
      const sf vz = sf(tw.r[3].z) - am.r[3].z, vy = sf(tw.r[3].y) - am.r[3].y, vx = sf(tw.r[3].x) - am.r[3].x;
      const sf dd = (vy * up.r[1].y + vx * up.r[1].x) + vz * up.r[1].z;
      const Vec3 v{float(vx - dd * up.r[1].x), float(vy - dd * up.r[1].y), float(vz - dd * up.r[1].z)};
      const Mat4 up2 = w.ActorWorld();
      const Mat4 b = BasisFromDirPos(w.ActorPosition(), v, Xyz(up2.r[1]));
      const Vec3 rt = w.ClipRoot(c, 0.0f, c->duration).t;
      const Vec3 co = w.CameraTargetOffset();
      const sf cx = co.x, cy = co.y, cz = co.z, rx = rt.x, ry = rt.y, rz = rt.z;
      const Vec3 from{float(((cy * m0.r[1].x + cx * m0.r[0].x) + cz * m0.r[2].x) + m0.r[3].x),
                      float(((cy * m0.r[1].y + cx * m0.r[0].y) + cz * m0.r[2].y) + m0.r[3].y),
                      float(((cy * m0.r[1].z + cx * m0.r[0].z) + cz * m0.r[2].z) + m0.r[3].z)};
      const sf ty = ((ry * b.r[1].y + rx * b.r[0].y) + sf(b.r[2].y) * rz) + m1.r[3].y;
      const sf tz = ((ry * b.r[1].z + rx * b.r[0].z) + sf(b.r[2].z) * rz) + m1.r[3].z;
      const sf tx = ((ry * b.r[1].x + sf(b.r[0].x) * rx) + sf(b.r[2].x) * rz) + m1.r[3].x;
      const Vec3 to{float(tx + ((cy * m1.r[1].x + cx * m1.r[0].x) + cz * m1.r[2].x)),
                    float(((cy * m1.r[1].y + cx * m1.r[0].y) + cz * m1.r[2].y) + ty),
                    float(((cy * m1.r[1].z + cx * m1.r[0].z) + cz * m1.r[2].z) + tz)};
      if (w.CameraSweep(from, to, 0.25f) && w.CollisionObject()) {
        const int32_t n = w.SweepCount();
        bool bad = false;
        for (int32_t i = 0; i < n && uint32_t(i) < 5; ++i) {
          uint32_t id;
          if (!w.SweepHit(uint32_t(i), &id)) {
            bad = true;
            continue;
          }
          p.ignore[i] = id;
          w.Ignore(id);
        }
        if (uint32_t(n) > 5 || bad) w.CameraCollision(false);
      }
    }
    w.ClipDone(h);
  }
  uint32_t cid;
  if (w.EntityExists(ent) && w.LedgeCollisionId(ent, &cid) && w.CollisionObject() && !w.Ignored(cid)) w.Ignore(cid);
  w.Event(0x516c478f, w.SelfId(), true, false);
}

void SprintMountUpdate(SprintMountProc& p, bool vault, float dt, SprintMountWorld& w) {
  const bool low = w.Low();
  const Mat4 am = w.ActorMatrix();
  AnimClip* cur = w.CurrentClip();
  const uint32_t curHash = cur ? cur->hash : 0;
  const bool exitPlaying = p.exitAnim && p.exitAnim == curHash;
  if (p.setRate) {
    if (cur && Finite(p.s.rate)) {
      cur->flags |= 1;
      cur->rate = ClampRate(p.s.rate);
    }
    p.setRate = 0;
  }
  const float lt = w.LayerTime();
  const sf rate = cur ? cur->rate : 1.0f;
  const float dur = w.LayerDuration();
  if (!p.exitAnim && p.chainExit && !w.NextTarget()) p.exitAnim = p.chainSide ? 0x1ef98d21 : 0xe4f6b042;
  bool moving = exitPlaying;
  if (p.exitAnim && curHash == p.s.anim) {
    const sf tEnd = rate * dt + lt;
    if (tEnd > sf(dur)) {
      int side = -1;
      if (p.exitAnim == 0xbdf0055f || p.exitAnim == 0xeea4bed6) side = 1;
      else if (p.exitAnim == 0x47ff383c || p.exitAnim == 0x14ab83b5) side = 0;
      if (side >= 0) {
        const SprintMountPending pd = w.Pending();
        const uint32_t chained = side ? 0xb6b729db : 0x4cb814b8;
        if (pd.kind == SprintMountPending::kSprintMount && !pd.mount->animSet) {
          const Vec3 l = w.LedgePoint(pd.mount->d);
          const Vec3 a = w.ActorPosition();
          const sf dx = sf(l.x) - a.x, dz = sf(l.z) - a.z;
          const sf m = fmax_sse(fabs_bits(dz), fabs_bits(dx));
          const sf r = sf(1.0f) / m;
          const sf xx = r * dx, zz = r * dz;
          const Vec3 a2 = w.ActorPosition();
          const sf dy = sf(l.y) - a2.y;
          const sf dist = sf(0.0f) < m ? sqrt_ss(zz * zz + xx * xx) * m : sf(0.0f);
          const SprintMountPick in{p.exitAnim, float(dist), float(dy), 0.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0, 0, 0, 0};
          SprintMountClips o{0, 0, 0, 0, 0.0f, F(0x7149f2ca), 0, 0, 0};
          SprintMountChoose(p, vault, in, &o, w);
          if (o.anim == 0x6cbf2f55 || o.anim == 0x42f12de9) p.exitAnim = chained;
        } else if (pd.kind == SprintMountPending::kB2462b0) {
          if (pd.anim2c == 0x6cbf2f55 || pd.anim2c == 0x42f12de9) p.exitAnim = chained;
        } else if (pd.kind == SprintMountPending::kB247bb0) {
          if (pd.b3d && low && pd.anim38 != 0x7d4e8578 && pd.anim38 != 0x8741b81b) p.exitAnim = chained;
        }
      }
      if (AnimClip* c = w.Request(p.exitAnim)) {
        const sf r = fmax_sse(tEnd - dur, sf(0.0f)) / dt;
        if (Finite(float(r))) {
          c->flags |= 1;
          c->rate = ClampRate(float(r));
        }
        p.exitAlign = 1;
        p.setRate = 1;
        p.s.rate = 1.0f;
        w.GraphReset();
      }
      moving = true;
    }
  }
  if (p.lead || exitPlaying || p.turning) {
    const sf tp = w.TimeInPhase();
    const sf step = sf(dt) * rate;
    bool motion = true;
    if (p.lead) {
      if (step + tp >= sf(p.leadEnd)) {
        motion = false;
        p.lead = 0;
        w.ProcFlags2(true, true, true);
        DistVars(w.TargetBasis(), w);
        w.GraphVar(0x995ee29c, p.turning ? p.turn : 0.0f);
        if (p.turning) w.Request(p.turnAnim);
        else StartMount(p, w);
      }
    } else if (p.turning && step + tp > sf(dur)) {
      motion = false;
      p.turning = 0;
      DistVars(w.TargetBasis(), w);
      StartMount(p, w);
    }
    if (motion && cur) {
      launch::RootDelta g = w.GraphRoot();
      const Mat4 b = w.TargetBasis();
      const sf tx = g.t.x, ty = g.t.y, tz = g.t.z;
      Vec3 s{float((ty * b.r[1].x + tx * b.r[0].x) + tz * b.r[2].x),
             float((ty * b.r[1].y + tx * b.r[0].y) + tz * b.r[2].y),
             float((ty * b.r[1].z + tx * b.r[0].z) + tz * b.r[2].z)};
      if (p.exitAlign) {
        const Vec3 a = w.ActorPosition();
        s = {float((sf(b.r[3].x) - a.x) + s.x), float((sf(b.r[3].y) - a.y) + s.y),
             float((sf(b.r[3].z) - a.z) + s.z)};
      }
      if (moving) {
        w.Move(s, Rotate(Xyz(w.ActorMatrix().r[2]), g.q), true);
      } else {
        g = w.ClipRoot(cur, float(sf(cur->duration) * cur->phase), cur->duration);
        const Vec3 dir = p.lead && p.turning ? Xyz(am.r[2]) : RotateInverse(Xyz(b.r[2]), g.q);
        w.Move(s, dir, p.turning && !p.lead);
      }
    }
  }
  if (exitPlaying) p.exitAlign = 0;
  else if (!p.lead && !p.turning) w.BaseUpdate(dt);
}

void SprintMountOnExit(SprintMountProc& p, SprintMountWorld& w) {
  w.BaseOnExit();
  w.TraversalExit();
  if (w.CameraTarget()) w.CameraTargetBlend(0.0f);
  w.CameraCollision(true);
  const uint32_t ent = w.LedgeEntity();
  uint32_t cid;
  if (w.EntityExists(ent) && w.LedgeCollisionId(ent, &cid) && w.CollisionObject() && w.Ignored(cid)) w.Unignore(cid);
  if (w.CollisionObject()) {
    for (uint32_t id : p.ignore) {
      if (id) w.Unignore(id);
    }
  }
  w.Event(0xd19994f2, w.SelfId(), true, false);
}

// ---- HeroStateSprintMountLocal / HeroStateSprintMountToVaultLocal ----------------------------------------------

namespace {

ScaledLedgeDriver& Base(SprintMountDriver& d) { return *reinterpret_cast<ScaledLedgeDriver*>(&d); }

// vucomiss 1e30, x; jne: true for 1e30 and NaN.
bool Unread(float x) { return !(x < F(0x7149f2ca) || x > F(0x7149f2ca)); }

bool Exited(SprintMountDriver& d) {
  d.exited = 1;
  return true;
}

// 0x144d010
uint32_t PathClip(uint32_t clip) {
  switch (clip) {
    case 0x157809e7: case 0x3b360b5b:
      return 0;
    case 0x712efe2a: case 0x47ff383c: case 0x59b6ce8a: case 0x88a63795: case 0xdb318ed2: case 0xfe51892e:
      return 0x19c76c5f;
    case 0x5f60fc96: case 0xbdf0055f: case 0x77f8cc36: case 0xa6e83529: case 0xbc41fbf5: case 0xd01f8b92:
    case 0xf57f8c6e:
      return 0xe3c8513c;
    default:
      return 0xfbb8c77e;
  }
}

// 0x144d1b0
uint32_t IdleClipFor(uint32_t clip) {
  switch (clip) {
    case 0x712efe2a: case 0x47ff383c: case 0x14ab83b5: case 0xadc63069: case 0xdb318ed2:
      return 0x81a399b9;
    case 0x157809e7:
      return 0xb60f2edb;
    case 0x3b360b5b:
      return 0x4c0013b8;
    case 0x59b6ce8a: case 0xa6e83529: case 0xd01f8b92:
      return 0x3c956b17;
    case 0x5f60fc96: case 0xbdf0055f: case 0x838832d5: case 0xeea4bed6: case 0xf57f8c6e:
      return 0x7baca4da;
    case 0x77f8cc36: case 0x88a63795: case 0xbc41fbf5: case 0xfe51892e:
      return 0xc69a5674;
    default:
      return 0;
  }
}

uint32_t IdleClip(const SprintMountDriver& d, uint32_t clip) { return d.clipIdle ? d.clipIdle : IdleClipFor(clip); }

// 0x144d0b0
void ExitClip(uint32_t clip, uint32_t clipExit, uint32_t* type, uint32_t* anim) {
  *type = 1, *anim = 0;
  if (clipExit) *type = 3, *anim = clipExit;
  uint32_t a;
  switch (clip) {
    case 0x3b360b5b: a = 0x6ea898eb; break;
    case 0x157809e7: a = 0x57cf29b0; break;
    case 0x14ab83b5: case 0x47ff383c: case 0xadc63069: case 0xdb318ed2: a = 0x343125cb; break;
    case 0xbdf0055f: case 0x838832d5: case 0xeea4bed6: case 0xf57f8c6e: a = 0xce3e18a8; break;
    case 0xa6e83529: case 0xd01f8b92: a = 0x05e29dd6; break;
    case 0x88a63795: case 0xbc41fbf5: case 0xfe51892e: a = 0xffeda0b5; break;
    default: return;
  }
  *type = 3, *anim = a;
}

// 0x144ce30: from turned toward to by at most ang.
Vec3 TurnToward(const Vec3& from, const Vec3& to, float ang) {
  const float a = AngleBetween(from, to);
  if (!(a >= ang)) return to;
  const sf x = sf(a) - ang;
  const sf k = detail::floor_ss(x * F(0x3e22f983) + 0.5f) * F(0x40c90fdb);
  if (fabs_bits(x - k) >= F(0x3f860a92)) return from;
  const Vec3 axis{float(sf(to.z) * from.y - sf(to.y) * from.z), float(sf(to.x) * from.z - sf(to.z) * from.x),
                  float(sf(to.y) * from.x - sf(to.x) * from.y)};
  return Rotate(from, AxisAngle(Norm(axis), ang));
}

// 0x131d5e0
void ReadInput(SprintMountDriver& d, float dt, SprintMountDriverWorld& w) {
  const sf win = fmin_sse(fmax_sse(sf(w.TimeInState()) - 0.03f, sf(0.0f)), sf(0.1f));
  if (win > sf(0.0f)) {
    const bool a = w.Button(0xd69724b0, float(win));
    const bool b = w.Button(0x8eed688b, float(win));
    d.sinceA = a ? 0.0f : float(sf(dt) + d.sinceA);
    d.sinceB = b ? 0.0f : float(sf(dt) + d.sinceB);
  }
  d.sprint = w.SprintAnalog();
  d.stick = w.Stick(&d.stickMag);
}

// 0x131d0a0
void ReadDismount(SprintMountDriver& d, SprintMountDriverWorld& w) {
  if (!d.probes) return;
  d.probes = 0;
  const Vec4 t = w.TargetBasis().r[3];
  d.wallDist = 10.0f;
  if (const uint64_t r = w.SweepResult(&d.sweep[0])) {
    const Vec3 h = w.HitPosition(r);
    d.wallDist = float(((sf(h.y) - t.y) * d.dir.y + (sf(h.x) - t.x) * d.dir.x) + (sf(h.z) - t.z) * d.dir.z);
  }
  for (int i = 0; i < 12; ++i) {
    const uint64_t r = w.SweepResult(&d.sweep[1 + i]);
    d.dropHeight[i] = r ? float(sf(w.HitPosition(r).y) - t.y) : F(0x7149f2ca);
  }
  d.dropDist = -1.0f;
  d.drop = 1, d.deepDrop = 0;
  bool run = true;
  float last = -1.0f;
  for (int i = 0; i < 12; ++i) {
    const float at = d.dropAt[i];
    if (at > d.wallDist) break;
    if (!(-0.45f >= d.dropHeight[i])) {
      d.dropDist = at;
      d.drop = 0, d.deepDrop = 0;
      run = false, last = at;
    } else {
      last = d.dropDist = run ? last : at;
      d.drop = 1;
      run = true;
      if (-1.75f > d.dropHeight[i]) d.deepDrop = 1;
    }
  }
}

// IssueDismountCollision 0x131cdb0
void IssueDismount(SprintMountDriver& d, SprintMountDriverWorld& w) {
  const SprintMountProc& p = w.Processor();
  const Mat4 t = w.TargetBasis();
  d.dir = Xyz(t.r[2]);
  if (!(0.04f >= d.stickMag)) d.dir = TurnToward(d.dir, d.stick, float(sf(p.maxAngle) * F(0x3c8efa35)));
  const Vec3 o = Xyz(t.r[3]);
  Vec3 a{o.x, float(sf(o.y) + 1.0f), o.z}, b{o.x, float(sf(o.y) - 10.0f), o.z};
  const Vec3 e{float(sf(10.0f) * d.dir.x + o.x), float((sf(10.0f) * d.dir.y + o.y) + 1.0f),
               float(sf(o.z) + sf(10.0f) * d.dir.z)};
  d.sweep[0] = w.DismountSweep(0.3f, a, e);
  for (uint32_t i = 0; i < 12; ++i) {
    const sf sx = sf(0.375f) * d.dir.x, sy = sf(0.375f) * d.dir.y, sz = sf(0.375f) * d.dir.z;
    a = {float(sx + a.x), float(sy + a.y), float(sz + a.z)};
    b = {float(sx + b.x), float(sy + b.y), float(sz + b.z)};
    d.dropAt[i] = float(sf(float(i + 1)) * 0.375f);
    d.sweep[1 + i] = w.DismountSweep(i == 0 ? 0.03f : 0.15f, a, b);
  }
  d.probes = 1;
}

}  // namespace

void SprintMountDriverOnEnter(SprintMountDriver& d, bool vault, const SprintMountData& r,
                              SprintMountDriverWorld& w) {
  w.BaseOnEnter(r.d);
  d.exitAt = d.chainAt = F(0x7149f2ca);
  d.sinceA = d.sinceB = 1000.0f;
  d.pathKind = 0;
  Base(d).f18d = 1;
  d.vault = r.f8a;
  d.f28d = r.f89;
  d.facing = 0;
  d.camDir = w.CameraDirection();
  d.camFacing = r.f8b;
  if (r.f8b && w.Mover()) {
    const Vec3 n = w.MoverUp(), c = d.camDir;
    const sf k = (sf(c.x) * n.x + sf(c.y) * n.y) + sf(c.z) * n.z;
    d.camDir = Norm({float(sf(c.x) - k * n.x), float(sf(c.y) - k * n.y), float(sf(c.z) - k * n.z)});
  }
  d.eventClip = d.clipExit = d.clipIdle = d.clipPath = 0;
  d.land = d.noFall = 0;
  for (uint32_t& s : d.sweep) s = 0xffff;
  for (float& h : d.dropHeight) h = 0.0f;
  d.dropDist = 0.0f;
  d.probes = 0, d.drop = 0;
  d.camTarget = w.ActorRoot();
  d.exited = 0;
  d.leadLen = d.turnLen = d.mountLen = d.exitLen = 0.0f;
  const bool ent = w.LedgeEntity();
  if (ent) {
    const uint8_t k = w.PathKind();
    if (k != 0 && k != 3 && k != 6) d.pathKind = 1;
  }
  if (w.Tracker()) {
    w.TrackerReset();
    if (ent && r.markup && w.MarkupTarget()) w.TrackerTarget();
  }
  w.HunterReset();
  w.Cache60(true);
  if (vault) {
    d.vaultAnim = r.vaultB;
    d.vaultFlag = uint8_t((d.vaultFlag & ~1) | (r.f9c & 1));
    d.vaultF = r.f98;
    d.vault = 1;
  }
}

void SprintMountDriverUpdate(SprintMountDriver& d, float dt, SprintMountDriverWorld& w) {
  const uint8_t flags = d.base[0x25];
  if ((flags & 2) || !(flags & 1)) return;
  float scale;
  std::memcpy(&scale, d.base + 0x18, 4);
  dt = float(sf(dt) * scale);
  ScaledLedgeDriver& b = Base(d);
  const SprintMountProc& p = w.Processor();
  b.anim = p.s.anim;
  // 0x1220dd0
  w.BaseUpdateA(dt);
  if (0.0f > b.exitTime) {
    const float t = w.ActorEvent(0x3bff28c9);
    b.exitTime = t < 0.0f ? F(0x7149f2ca) : t;
  }
  if (b.beam) {
    w.CameraBlend();
  } else {
    w.LandRead();
    w.LandProbe();
  }
  const AnimClip* c = w.CurrentClip();
  const uint32_t clip = c ? c->hash : 0;
  if (clip == b.anim) {
    if (d.eventClip != b.anim) {
      d.eventClip = b.anim;
      SprintMountEvent e;
      if (w.ClipEvent(&e)) {
        d.clipExit = e.clipExit, d.clipIdle = e.clipIdle, d.clipPath = e.clipPath;
        d.land = e.land != 0, d.noFall = e.noFall != 0;
      }
    }
  } else {
    d.eventClip = clip;
    d.clipExit = d.clipIdle = 0;
    d.land = d.noFall = 0;
  }
  if (w.Look()) w.LookAt(Xyz(w.TargetBasis().r[2]));
  if ((clip == b.anim && p.exitAnim == 0) || (clip == p.exitAnim && p.exitAnim != 0)) {
    if (Unread(d.exitAt)) {
      const float t = w.ActorEvent(0x3bff28c9);
      d.exitAt = t < 0.0f ? 1000.0f : t;
    }
    if (Unread(d.chainAt)) {
      const float t = w.ActorEvent(0x372bbe14);
      d.chainAt = t < 0.0f ? 1000.0f : t;
    }
  }
  d.phaseEnd = w.TimeInPhase() > float(sf(p.s.tEnd) - 0.01f);
  w.Tm113a470(fmax_sse(0.2f, w.TimeInState()));
  ReadInput(d, dt, w);
  ReadDismount(d, w);
  IssueDismount(d, w);
}

bool SprintMountCheckTransitions(SprintMountDriver& d, SprintMountDriverWorld& w) {
  ScaledLedgeDriver& b = Base(d);
  w.Tm1139b70();
  const int markup = w.TrackerMarkup();
  const uint8_t mk = markup > 0 ? uint8_t(markup) : 0;
  if (!mk && w.TmA98() && w.Tm2a8(1, 4, Xyz(w.ActorMatrix().r[2]), nullptr)) return Exited(d);
  const AnimClip* c = w.CurrentClip();
  if (!c) return false;
  const uint32_t clip = c->hash;
  const bool jumpClip = clip == 0x157809e7 || clip == 0x3b360b5b;
  const SprintMountProc& p = w.Processor();
  const bool inMain = (clip == b.anim && p.exitAnim == 0) || (clip == p.exitAnim && p.exitAnim != 0);
  const float lt = w.LayerTime();
  const float adt = w.ActorDt();
  const float dur = w.LayerDuration();
  bool done = w.LayerDone();
  if (clip != 0xcc72261 && clip != 0x228920dd && clip != 0x42f12de9 && clip != 0x6cbf2f55 && !d.vault &&
      !d.noFall && !done && sf(c->rate) * adt + lt > dur)
    done = true;
  bool ready = inMain && (done || w.LayerTime() >= d.exitAt);
  const bool chain = inMain && (done || w.LayerTime() >= d.chainAt) && !mk;
  if (w.TmE38()) ready = true;
  else if (!ready && (clip == b.anim || clip == p.leadAnim)) return false;
  if (w.Tm178()) return true;
  if (!ready) return false;

  const bool ent = w.LedgeEntity();
  const bool path = ent && w.PathComponent();
  w.TargetBasis();
  sf height = sf(w.ActorRoot().y) - b.vault.y;
  float ground;
  if (jumpClip && w.GroundBelow(&ground)) height = fmax_sse(sf(ground), height);
  if ((d.f28d == 0 ? 0.33f : 0.2f) >= d.sinceA && !mk) {
    SwingJumpData jd;
    jd.f10 = d.sprint == 0 ? 6.0f : F(0x7149f2ca);
    if (w.Tm2a8(d.sprint != 0, 5, Xyz(w.ActorMatrix().r[2]), &jd)) return Exited(d);
  }
  const uint32_t mask = 0.5f > d.sinceB ? 3 : 2;
  if (!mk && w.Tm3e0(d.sprint ? mask | 4 : mask)) return true;
  const bool pathOk = !w.Tm7c4() && path && !w.PathBit16();
  if (d.pathKind && !d.sprint && 0.05f > d.stickMag && !mk && pathOk) {
    const uint32_t a = d.clipPath ? d.clipPath : PathClip(clip);
    if (a) return w.Tm6d8(b.ledge->t, a);
  }

  ReadDismount(d, w);
  if (chain) {
    if (w.Tm6f0()) return true;
    if (w.Tm68(IdleClip(d, clip))) return true;
  }
  if (w.Tm358(clip)) return true;
  if (w.Tm348(mk, false)) return Exited(d);
  if (w.Tm348(0, path)) return Exited(d);
  if (w.Tm350()) return true;
  if (!mk && w.Tm310(d.dir)) return Exited(d);
  if ((!d.drop || p.s.f2a1) && !(height >= 0.35f)) {
    bool taken;
    if (clip == 0xcc72261 || clip == 0x228920dd || clip == 0x42f12de9 || clip == 0x6cbf2f55 || d.land) {
      const SprintMountMover m = w.MoverState();
      const sf inv = sf(0.0f) < m.dt ? sf(1.0f) / m.dt : sf(0.0f);
      if (!m.f716 || d.noFall) {
        if (w.Tm68(IdleClip(d, clip))) return true;
        const sf vx = (sf(m.pos.x) - m.prev.x) - m.offset.x, vy = (sf(m.pos.y) - m.prev.y) - m.offset.y;
        const sf vz = (sf(m.pos.z) - m.prev.z) - m.offset.z;
        const sf ux = m.up.x, uy = m.up.y, uz = m.up.z;
        const sf uu = (ux * ux + uy * uy) + uz * uz;
        const sf dot = ((inv * vx) * ux + (inv * vy) * uy) + (inv * vz) * uz;
        const sf k = sf(F(0x26901d7d)) < fabs_bits(uu) ? dot / uu : sf(0.0f);
        const sf px = k * ux, py = k * uy, pz = k * uz;
        const sf mm = fmax_sse(fmax_sse(fabs_bits(pz), fabs_bits(py)), fabs_bits(px));
        const sf s = sf(1.0f) / mm;
        const sf a = s * px, bb = s * py, cc = s * pz;
        const sf speed = sf(0.0f) < mm ? sqrt_ss((bb * bb + a * a) + cc * cc) * mm : sf(0.0f);
        taken = w.RequestJumpLand(d.clipExit, w.GraphVarGet(0xf6e5e8c1), float(speed));
      } else {
        const sf a = ((sf(m.pos.x) - m.prev.x) - m.offset.x) * inv;
        const sf bb = ((sf(m.pos.y) - m.prev.y) - m.offset.y) * inv;
        const sf cc = ((sf(m.pos.z) - m.prev.z) - m.offset.z) * inv;
        const sf nx = m.normal.x, ny = m.normal.y, nz = m.normal.z;
        const sf dot = (nx * a + ny * bb) + nz * cc;
        taken = w.TmB0({float(a - nx * dot), float(bb - ny * dot), float(cc - nz * dot)}, false);
      }
    } else {
      if (w.Tm6e8()) return true;
      uint32_t type, anim;
      ExitClip(clip, d.clipExit, &type, &anim);
      taken = w.Tm70(type, anim);
    }
    if (taken) return true;
  }

  if (!done) return false;
  bool idle = true;
  if (!d.drop && !(height >= 0.35f)) {
    if (w.Tm68(IdleClip(d, clip))) return true;
    idle = false;
  }
  if (w.F0c150() && !jumpClip) {
    SwingJumpData jd;
    jd.f04 = 0x25270fc4;
    if (w.Tm2a8(2, 5, Xyz(w.ActorMatrix().r[2]), &jd)) return Exited(d);
  }
  const bool far = d.dropDist > 1.1f && d.drop;
  const float dist = far ? fmin_sse(d.dropDist, 3.0f) : fmin_sse(d.dropDist, 0.85f);
  if (w.Tm320(d.dir, dist, false, far)) return Exited(d);
  const uint32_t ic = IdleClip(d, clip);
  if (idle && w.Tm68(ic)) return true;
  if (w.Tm320(d.dir, dist, true, far)) return Exited(d);
  return w.TmB0({0.0f, 0.0f, 0.0f}, true);
}

bool SprintMountToVaultCheckTransitions(SprintMountDriver& d, SprintMountDriverWorld& w) {
  const AnimClip* c = w.CurrentClip();
  const float lt = w.LayerTime();
  const float adt = w.ActorDt();
  if (sf(c->duration) - lt > sf(adt) * 0.5f) return false;
  if (w.Tm178()) return true;
  const uint8_t bits = uint8_t((d.vaultFlag & 1) | ((d.camFacing & 1) << 1));
  if (!d.camFacing) return w.RequestVault(d.vaultAnim, d.vaultF, bits, nullptr);
  const Vec3 n = w.MoverUp();
  const Vec3 dir = Norm(SlerpDir(d.camDir, {-n.x, -n.y, -n.z}, d.deepDrop == 0 ? 0.15f : 0.3f));
  return w.RequestVault(d.vaultAnim, d.vaultF, bits, &dir);
}

void SprintMountDriverOnExit(SprintMountDriver& d, SprintMountDriverWorld& w) {
  if (w.CameraHandle() == d.facing) w.CameraRelease();
  w.BaseOnExit();
  if (w.Tracker()) w.TrackerReset();
  if (w.Look()) w.LookOff();
  if (d.exited) w.Tm11396a0(2.0f);
  w.Cache60(false);
}

void SprintMountCameraMotion(SprintMountDriver& d, float dt, SprintMountDriverWorld& w) {
  if (!w.Graph()) return;
  const AnimClip* c = w.CurrentClip();
  if (!c) return;
  Vec3 pos = w.ActorRoot();
  uint32_t h;
  if (const AnimClip* s = w.ClipFor(c->hash, &h))
    pos = Xyz(Mul(w.SampleBone(s, float(sf(c->duration) * c->phase), 0x6fa4c3e9), w.ActorMatrix()).r[3]);
  w.ClipDone(h);
  if (d.vault) {
    w.CameraTargetAt(pos);
    if (!d.camFacing) return;
    const Vec3 n = w.MoverUp();
    const float t = d.drop ? (d.deepDrop == 0 ? 0.15f : 0.3f) : 0.0f;
    const Vec3 dir = Norm(SlerpDir(d.camDir, {-n.x, -n.y, -n.z}, t));
    if (w.FacingUpdate(d.facing, dir)) return;
    d.facing = w.FacingCreate(dir);
    return;
  }
  const SprintMountProc& p = w.Processor();
  if (!Nonzero(d.mountLen)) {
    uint32_t g;
    if (p.leadAnim) {
      if (const AnimClip* a = w.ClipFor(p.leadAnim, &g)) d.leadLen = a->duration;
      w.ClipDone(g);
    }
    if (p.turnAnim) {
      const float v = w.GraphVarGet(0x995ee29c);
      w.GraphVar(0x995ee29c, p.turn);
      if (const AnimClip* a = w.ClipFor(p.turnAnim, &g)) d.turnLen = a->duration;
      w.ClipDone(g);
      w.GraphVar(0x995ee29c, v);
    }
    if (p.s.anim) {
      if (const AnimClip* a = w.ClipFor(p.s.anim, &g)) d.mountLen = float(sf(a->duration) / p.s.rate);
      w.ClipDone(g);
    }
    if (p.exitAnim) {
      if (const AnimClip* a = w.ClipFor(p.exitAnim, &g)) d.exitLen = a->duration;
      w.ClipDone(g);
    }
  }
  const sf len = c->duration, played = len * c->phase;
  sf rest = (len - played) + dt;
  bool other = true;
  const bool turned = d.turnLen > 0.0f;
  if (c->hash == p.leadAnim) {
    rest = (rest + d.exitLen) + (sf(d.turnLen) + d.mountLen);
    other = false;
  } else if (c->hash == p.turnAnim) {
    rest = rest + (sf(d.exitLen) + d.mountLen);
    other = false;
  } else if (c->hash == p.s.anim) {
    if (p.exitAnim == 0) rest = fmax_sse(sf(fmin_sse(Base(d).exitTime, float(len))) - played, sf(0.0f)) + dt;
    rest = rest / p.s.rate + d.exitLen;
  }
  sf k = fmin_sse(sf(dt) / rest, sf(1.0f));
  if (turned && !other) k = 0.0f;
  const Vec4 t = w.TargetBasis().r[3];
  Vec3& r = d.camTarget;
  r = {float((sf(t.x) - r.x) * k + r.x), pos.y, float((sf(t.z) - r.z) * k + r.z)};
  w.CameraTargetAt(r);
}

}  // namespace msm2::state
