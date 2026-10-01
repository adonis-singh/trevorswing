// HeroStateWallRunToLedge: the ledge frame 0x1431c60, the pose 0x1431b00, the processor's OnEnter 0x1431470 and
// OnExit 0x1431710; HeroStateWallRunToLedgeLocal: OnEnter 0x14325b0 with 0x14155f0, CheckTransitions 0x1432800,
// OnExit 0x1432a30, the event callback 0x1432ec0 / 0x1432ed0, the update 0x1432ac0 / 0x1433220; the request
// 0x1431860 and TransitionWallRunToLedge 0x1129840.
// Every product and sum is in the original's instruction order (operand order decides which NaN survives).
#include <cstring>

#include "msm2/wallrun.h"
#include "msm2/wallrun_base.h"
#include "msm2/wallrun_toledge.h"

namespace msm2::wallrun {

namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

const Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// The base wall frames 0x1413920 (processor vf20) and 0x14142d0 (driver vf19).
template <class S, class C>
void BaseFrame(S& s, C& c) {
  Mat4 x;
  Vec3 sc;
  const bool ok = c.WallTransform(s.wall_handle, &x, &sc);
  WallFrameOf(ok ? &x : nullptr, sc, &s.to_world, &s.to_local);
}

// World point -> wall frame, as 0x14325b0 and 0x1432ed0 do.
Vec3 ToLocal(const WallRunToLedgeLocal& d, const Vec3& p) {
  const Mat4& w = d.to_world;
  const Mat4& q = d.to_local;
  const sf dx = sf(p.x) - sf(w.r[3].x), dy = sf(p.y) - sf(w.r[3].y), dz = sf(p.z) - sf(w.r[3].z);
  return {float((dy * sf(q.r[1].x) + dx * sf(q.r[0].x)) + dz * sf(q.r[2].x)),
          float((dy * sf(q.r[1].y) + dx * sf(q.r[0].y)) + dz * sf(q.r[2].y)),
          float((dy * sf(q.r[1].z) + dx * sf(q.r[0].z)) + dz * sf(q.r[2].z))};
}

}  // namespace

Mat4 ToLedgeFrame(const WallRunToLedgeRemote& p, WallRunToLedgeFrameCalls& c) {
  const Mat4* A = c.ActorMatrix();
  const Mat4 actor = A ? *A : kIdentity;
  const uint64_t e = c.LedgeEntity(p.ledge_handle);
  if (!e) return actor;
  const bool path = c.LedgePathComponent(e);
  const ledge::CurveXform* raw = c.EntityXform(e);
  const ledge::CurveXform* x = raw && (raw->f5c >> 24) == 4 ? raw : nullptr;
  if (!path || !x) return raw ? raw->m : kIdentity;
  const Mat4& m = x->m;
  const Vec3 pt = ledge::Eval(x->curve, p.ledge_t);
  const sf px = pt.x, py = pt.y, pz = pt.z;
  const Vec3 P = {float((px * sf(m.r[0].x) + py * sf(m.r[1].x)) + (pz * sf(m.r[2].x) + sf(m.r[3].x))),
                  float((py * sf(m.r[1].y) + px * sf(m.r[0].y)) + (pz * sf(m.r[2].y) + sf(m.r[3].y))),
                  float((py * sf(m.r[1].z) + px * sf(m.r[0].z)) + (pz * sf(m.r[2].z) + sf(m.r[3].z)))};
  const Vec3 tg = ledge::Tangent(x->curve, p.ledge_t);
  const sf tx = tg.x, ty = tg.y, tz = tg.z;
  sf ax = (tx * sf(m.r[0].x) + ty * sf(m.r[1].x)) + tz * sf(m.r[2].x);
  sf az = (ty * sf(m.r[1].z) + tx * sf(m.r[0].z)) + tz * sf(m.r[2].z);
  if (p.ledge_flag) {
    ax = -ax;
    az = -az;
  }
  const sf mx = fmax_sse(fmax_sse(sf(0.0f), fabs_bits(az)), fabs_bits(ax));
  if (mx > sf(0.0f)) {
    const sf inv = sf(1.0f) / mx;
    const sf sx = ax * inv, sy = sf(0.0f) * inv, sz = az * inv;
    const sf r = sf(1.0f) / sqrt_ss((sy * sy + sx * sx) + sz * sz);
    ax = r * sx;
    az = r * sz;
  }
  const sf nx = -ax;
  const sf mz = fmax_sse(fmax_sse(fabs_bits(nx), sf(0.0f)), fabs_bits(az));
  Vec3 dir = {float(az), 0.0f, float(nx)};
  if (mz > sf(0.0f)) {
    const sf inv = sf(1.0f) / mz;
    const sf u = nx * inv, w = az * inv;
    const sf r = sf(1.0f) / sqrt_ss(u * u + w * w);
    dir = {float(r * w), 0.0f, float(r * u)};
  }
  return BasisFromDirPos(P, dir, {0.0f, 1.0f, 0.0f});
}

Mat4 ToLedgePose(const WallRunToLedgeRemote& p, float t, WallRunToLedgeFrameCalls& c) {
  const Mat4 L = ToLedgeFrame(p, c);
  const Mat4 A = Mul(p.align, L);
  const launch::RootDelta r = c.GraphRoot(p.land, t);
  const sf tx = r.t.x, ty = r.t.y, tz = r.t.z;
  const Vec3 P = {float(((sf(A.r[1].x) * ty + tx * sf(A.r[0].x)) + tz * sf(A.r[2].x)) + sf(A.r[3].x)),
                  float(((sf(A.r[1].y) * ty + tx * sf(A.r[0].y)) + tz * sf(A.r[2].y)) + sf(A.r[3].y)),
                  float(((sf(A.r[1].z) * ty + tx * sf(A.r[0].z)) + tz * sf(A.r[2].z)) + sf(A.r[3].z))};
  const Vec3 dir = Rotate({A.r[2].x, A.r[2].y, A.r[2].z}, r.q);
  return BasisFromDirPos(P, dir, {0.0f, 1.0f, 0.0f});
}

void ToLedgeProcEnter(WallRunToLedgeRemote& p, const WallRunToLedgeRequest& q, WallRunToLedgeRemoteCalls& c) {
  // Base 0x1413870; State::OnEnter 0x3673ab0.
  p.state_flags |= 4;
  p.state_e9 = q.f21;
  p.wall_handle = c.ResolveHandle(q.wall_ref);
  BaseFrame(p, c);
  c.MoverWallAttach(p.wall_handle);
  c.MoverFlagsSet();

  p.ledge_handle = c.ResolveHandle(q.ledge_ref);
  p.ledge_t = q.ledge_t;
  p.ledge_flag = q.ledge_flag;
  c.AnimRequest(q.anim);
  c.WallInfo(q.normal, {0.0f, 1.0f, 0.0f});
  c.MoverAnimFlag(true);
  const uint64_t clip = c.CurrentClip();
  const float land = c.ClipRange(clip, 0xafea2dde);
  p.land = land < 0.0f ? 0.15f : land;
  const Mat4 L = ToLedgeFrame(p, c);
  const Mat4 Li = Inverse(L);
  const Mat4 R = c.SampleBone(c.CurrentClip(), p.land);
  const Mat4 M = Mul(InverseRigid(R), L);
  p.align = Mul(M, Li);
  const launch::RootDelta r = c.Root(clip, 0.0f, p.land);
  const Vec3 P = c.ActorPosition();
  const sf rate = sf(r.t.y) / (sf(M.r[3].y) - sf(P.y));
  c.SetAnimRate(float(fmin_sse(fmax_sse(rate, sf(0.8f)), sf(1.5f))));
}

void ToLedgeProcExit(WallRunToLedgeRemoteCalls& c) {
  c.ExitA8();
  c.MoverWallDetach();
  c.MoverFlagsClear();
  c.MoverAnimFlag(false);
}

void ToLedgeOnEnter(WallRunToLedgeLocal& d, const WallRunToLedgeRequest& q, WallRunToLedgeLocalCalls& c) {
  BaseOnEnter(d, q.f21, q.wall_ref, q.point, q.normal, c, [&] { BaseFrame(d, c); });
  d.ledge_handle = c.ResolveHandle(q.ledge_ref);
  d.ledge_t = q.ledge_t;
  d.ledge_flag = q.ledge_flag;
  d.window_end = F(0x7149f2ca);
  d.entry = 0;
  d.alt_found = 0;
  d.f23e = 1;
  d.cam_point = c.CameraPoint();
  d.l_cam_point = ToLocal(d, d.cam_point);
  const Mat4& m = d.to_world;
  const sf x = q.normal.x, y = q.normal.y, z = q.normal.z;
  const sf wx = (y * sf(m.r[1].x) + x * sf(m.r[0].x)) + z * sf(m.r[2].x);
  const sf wy = (x * sf(m.r[0].y) + y * sf(m.r[1].y)) + z * sf(m.r[2].y);
  const sf wz = (x * sf(m.r[0].z) + y * sf(m.r[1].z)) + z * sf(m.r[2].z);
  const sf k = c.Clearance();
  c.Feet({float(k * wx), float(k * wy), float(k * wz)});
  c.RegisterEvent();
}

bool ToLedgeCheckTransitions(WallRunToLedgeLocal& d, WallRunToLedgeLocalCalls& c) {
  const Mat4 L = ToLedgeFrame(c.Remote(), c);
  if (c.ClipPlaying() && !(sf(c.AnimTime()) >= sf(d.window_end))) return false;
  const Vec3 dir = {-L.r[2].x, -L.r[2].y, -L.r[2].z};
  if (c.TryAnimToVaultable(c.Position(), dir, d.wall_handle, {0.0f, 1.0f, 0.0f})) return true;
  bool taken;
  if (d.entry)
    taken = c.RequestAnimEntry(d.entry_point, d.entry_normal, d.entry_handle);
  else if (d.alt_found)
    taken = c.TryJumpOverLedge(15.0f, d.alt_handle, d.alt_t, d.alt_flag, 0xb0dc9441);
  else
    taken = c.TryJumpOverLedge(15.0f, d.ledge_handle, d.ledge_t, d.ledge_flag, 0xb0dc9441);
  return taken || c.Fall();
}

void ToLedgeOnExit(WallRunToLedgeLocalCalls& c) {
  c.BaseExit();
  c.AbilityUnlock();
  c.Cache2d8Exit();
  c.CameraHintClear();
  c.ManagerExit(4.0f);
}

void ToLedgeEvent(WallRunToLedgeLocal& d, float value, WallRunToLedgeLocalCalls& c) {
  const sf len = c.AnimLength();
  const sf e = fmin_sse(sf(d.window_end), len) + sf(0.07f);
  const sf now = c.AnimTime();
  const Mat4 pose = ToLedgePose(c.RemoteComponent(), float(e), c);
  const Mat4* A = c.ActorMatrix();
  const Vec4& T = e > now ? pose.r[3] : (A ? *A : kIdentity).r[3];
  const Mat4& w = d.to_world;
  const sf lx = d.l_cam_point.x, ly = d.l_cam_point.y, lz = d.l_cam_point.z;
  const sf cx = (lz * sf(w.r[2].x) + lx * sf(w.r[0].x)) + (ly * sf(w.r[1].x) + sf(w.r[3].x));
  const sf cy = (lz * sf(w.r[2].y) + lx * sf(w.r[0].y)) + (ly * sf(w.r[1].y) + sf(w.r[3].y));
  const sf cz = (lz * sf(w.r[2].z) + lx * sf(w.r[0].z)) + (ly * sf(w.r[1].z) + sf(w.r[3].z));
  const sf rem = fmax_sse(e - now, sf(0.0f));
  const sf k = rem > sf(0.001f) ? fmin_sse(sf(value) / rem, sf(1.0f)) : sf(1.0f);
  const Vec3 N = {float((sf(T.x) - cx) * k + cx), float((sf(T.y) - cy) * k + cy), float((sf(T.z) - cz) * k + cz)};
  const sf b = -0.3f;
  c.CameraHint(N, {float(b * sf(pose.r[2].x)), float(b * sf(pose.r[2].y)), float(b * sf(pose.r[2].z))});
  d.cam_point = N;
  d.l_cam_point = ToLocal(d, N);
}

WallRunToLedgeRequest NewToLedgeRequest(uint32_t typeId) {
  WallRunToLedgeRequest q;
  std::memset(&q, 0, sizeof q);
  q.type = typeId;
  q.size = 0x58;
  q.normal.z = 1.0f;
  return q;
}

bool TransitionWallRunToLedge(const Vec3& normal, const Vec3& vel_dir, uint32_t typeId, WallRunToLedgeEntryCalls& c) {
  const wallprobe::ContourResult& r = c.ProbeLedge();
  if (!r.ok || sf(0.7f) > sf(vel_dir.y)) return false;
  WallRunToLedgeRequest q = NewToLedgeRequest(typeId);
  q.ledge_ref = c.LedgeRef(r.id);
  q.ledge_t = __builtin_bit_cast(float, r.x4);
  q.ledge_flag = r.x8;
  q.normal = normal;
  q.anim = 0xd26af11c;
  return c.Request(q);
}

void ToLedgeRays(WallRunToLedgeLocal& d, WallRunToLedgeLocalCalls& c) {
  const Mat4 L = ToLedgeFrame(c.RemoteComponent(), c);
  const Vec4 &f = L.r[2], &o = L.r[3];
  float dist[5];
  for (int i = 0; i < 5; ++i) {
    dist[i] = F(0x7149f2ca);
    const void* res = c.CollResult(&d.fx[i]);
    if (!res) continue;
    if (c.CollHit(res)) {
      const Vec3 p = c.CollPosition(res);
      const sf dx = sf(p.x) - sf(o.x), dy = sf(p.y) - sf(o.y), dz = sf(p.z) - sf(o.z);
      dist[i] = float((dx * sf(f.x) + dy * sf(f.y)) + dz * sf(f.z));
    }
    if (i == 1) {
      d.entry_point = c.CollPosition(res);
      d.entry_normal = c.CollNormal(res);
      d.entry_handle = c.CollEntity(res);
    }
  }
  sf spread = 0.0f, far = 0.0f;
  for (int i = 0; i < 5; ++i) {
    const sf a = dist[i];
    far = fmax_sse(a, far);
    for (int j = i; j < 5; ++j) spread = fmax_sse(fabs_bits(a - sf(dist[j])), spread);
  }
  const sf none = F(0x7149f2ca);
  if (spread > sf(0.5f) || !(far < none || far > none))
    d.entry = 0;
  else
    d.entry = far > sf(0.2f) ? 2 : 1;
  for (uint32_t i = 0; i < 5; ++i) {
    const sf h = sf(float(i)) * sf(0.7f) + sf(2.2f);
    const sf k = 0.75f, r = 5.0f;
    const sf ax = sf(o.x) - k * sf(f.x), ay = (h + sf(o.y)) - k * sf(f.y), az = sf(o.z) - k * sf(f.z);
    d.fx[i] = c.IssueRay({float(ax), float(ay), float(az)},
                         {float(r * sf(f.x) + ax), float(r * sf(f.y) + ay), float(r * sf(f.z) + az)});
  }
}

void ToLedgeUpdate(WallRunToLedgeLocal& d, WallRunToLedgeLocalCalls& c) {
  if ((d.batch_flags & 2) || !(d.batch_flags & 1)) return;
  const sf none = F(0x7149f2ca), w = d.window_end;
  if (!(w < none || w > none)) {
    const float e = c.ActorEvent(0x3bff28c9);
    d.window_end = e < 0.0f ? 100.0f : e;
  }
  ToLedgeRays(d, c);
  if (d.alt_found || !c.HasHunter()) return;
  Mat4 L = ToLedgeFrame(c.RemoteComponent(), c);
  const sf b = -0.5f;
  const Vec4 f = L.r[2];
  Vec4& o = L.r[3];
  o = {float(b * sf(f.x) + sf(o.x)), float((sf(0.35f) + sf(o.y)) - sf(0.5f) * sf(f.y)),
       float(b * sf(f.z) + sf(o.z)), float(b * sf(f.w) + sf(o.w))};
  wallprobe::LedgeQuery q = wallprobe::default_query();
  q.basis = L;
  q.include |= 1;
  q.maxBehind = 0.0f;
  q.maxAhead = 2.0f;
  q.maxLateral = 0.2f;
  q.minDy = 0.0f;
  q.maxDy = 5.0f;
  q.keepT = 1;
  q.flat = 1;
  wallprobe::LedgeHit h;
  if (!c.LedgeQuery(q, &h)) return;
  d.alt_handle = c.EntityHandle(h.entity);
  d.alt_flag = h.flag;
  d.alt_t = h.t;
  d.alt_found = 1;
}

}  // namespace msm2::wallrun
