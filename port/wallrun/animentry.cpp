// HeroStateWallRunAnimEntry: the request 0x140ee00, the processor's OnEnter 0x140e870, vf20 0x140eac0 and the
// motion 0x140f110 with the batches 0x140ed20 / 0x140ed90; HeroStateWallRunAnimEntryLocal: OnEnter 0x140f740,
// CheckTransitions 0x140f960, OnExit 0x140fad0, vf19 0x140fb20, the event 0x1410100 and the batches 0x140fd90 /
// 0x1410030.
// Every product and sum is in the original's instruction order (operand order decides which NaN survives).
#include <cstring>

#include "msm2/wallrun.h"
#include "msm2/wallrun_animentry.h"
#include "msm2/wallrun_base.h"

namespace msm2::wallrun {

namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

const Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

Vec3 Row(const Vec4& r) { return {r.x, r.y, r.z}; }

// Wall-frame point -> world as the drivers' vf19 orders it: (z r2 + x r0) + (y r1 + r3); x r0 has the matrix
// entry first for x when mx.
Vec3 ToWorldPoint(const Mat4& m, const Vec3& l, bool mx) {
  const sf x = l.x, y = l.y, z = l.z;
  const sf x0 = mx ? sf(m.r[0].x) * x : x * sf(m.r[0].x);
  return {float((z * sf(m.r[2].x) + x0) + (y * sf(m.r[1].x) + sf(m.r[3].x))),
          float((z * sf(m.r[2].y) + x * sf(m.r[0].y)) + (y * sf(m.r[1].y) + sf(m.r[3].y))),
          float((z * sf(m.r[2].z) + x * sf(m.r[0].z)) + (y * sf(m.r[1].z) + sf(m.r[3].z)))};
}

// World point -> wall frame: (dy r1 + dx r0) + dz r2 of the inverse; dx r0.x has the matrix entry first when mx.
Vec3 ToLocal(const WallRunAnimEntryLocal& d, const Vec3& p, bool mx) {
  const Mat4& w = d.to_world;
  const Mat4& q = d.to_local;
  const sf dx = sf(p.x) - sf(w.r[3].x), dy = sf(p.y) - sf(w.r[3].y), dz = sf(p.z) - sf(w.r[3].z);
  const sf x0 = mx ? sf(q.r[0].x) * dx : dx * sf(q.r[0].x);
  return {float((dy * sf(q.r[1].x) + x0) + dz * sf(q.r[2].x)),
          float((dy * sf(q.r[1].y) + dx * sf(q.r[0].y)) + dz * sf(q.r[2].y)),
          float((dy * sf(q.r[1].z) + dx * sf(q.r[0].z)) + dz * sf(q.r[2].z))};
}

}  // namespace

WallRunAnimEntryRequest NewAnimEntryRequest(uint32_t type_id) {
  WallRunAnimEntryRequest q;
  std::memset(&q, 0, sizeof q);
  q.type = type_id;
  q.size = 0x4c;
  q.normal.z = 1.0f;
  return q;
}

void AnimEntryFrames(WallRunAnimEntry& p, WallRunAnimEntryCalls& c) {
  BaseFrame(p, c);
  const Mat4& m = p.to_world;
  const sf x = p.l_point.x, y = p.l_point.y, z = p.l_point.z;
  p.point = {float((z * sf(m.r[2].x) + x * sf(m.r[0].x)) + (y * sf(m.r[1].x) + sf(m.r[3].x))),
             float((z * sf(m.r[2].y) + x * sf(m.r[0].y)) + (y * sf(m.r[1].y) + sf(m.r[3].y))),
             float((z * sf(m.r[2].z) + x * sf(m.r[0].z)) + (y * sf(m.r[1].z) + sf(m.r[3].z)))};
  p.normal = MulDir(m, p.l_normal, kYX, kXY, kYX);
  p.dir = MulDir(m, p.l_dir, kXY, kXY, kYX);
  c.WallInfo(p.normal, p.dir);
}

void AnimEntryOnEnter(WallRunAnimEntry& p, const WallRunAnimEntryRequest& q, WallRunAnimEntryCalls& c) {
  // Base 0x1413870 (its vf20 call is virtual: this one, on the fields of the previous entry); State::OnEnter
  // 0x3673ab0.
  p.state_flags |= 4;
  p.state_e9 = q.f21;
  p.wall_handle = c.ResolveHandle(q.wall_ref);
  AnimEntryFrames(p, c);
  c.MoverWallAttach(p.wall_handle);
  c.MoverFlagsSet();

  p.anim = q.anim;
  p.l_point = q.point;
  p.l_normal = q.normal;
  p.first = 1;
  BaseFrame(p, c);
  p.dir = {0.0f, 1.0f, 0.0f};
  if (q.mode == 1) {
    const Mat4* a = c.ActorMatrix();
    sf x = 0.0f, z = 1.0f;
    if (a) {
      const sf s = c.ActorScaleZ();
      const sf k = s > sf(0.0f) ? sf(1.0f) / s : sf(0.0f);
      x = k * sf(a->r[2].x);
      z = k * sf(a->r[2].z);
    }
    const XZn f = FlatNormal(x, z);
    p.dir = {float(f.x), 0.0f, float(f.z)};
  }
  p.l_dir = MulDir(p.to_local, p.dir, kYX, kXY, kXY);
  AnimEntryFrames(p, c);
  c.AnimRequest(p.anim);
}

void AnimEntryOnExit(WallRunAnimEntryCalls& c) {
  c.ExitA8();
  c.MoverWallDetach();
  c.MoverFlagsClear();
}

void AnimEntryMotion(WallRunAnimEntry& p, float dt, WallRunAnimEntryCalls& c) {
  const sf zero = 0.0f, one = 1.0f, eps = 0.001f;
  if (p.first) {
    p.first = 0;
    const sf len = c.AnimLength();
    p.start = float(fmax_sse(sf(c.ActorEvent(0x3425fd39)), zero));
    const sf e = c.ActorEvent(0xafea2dde);
    p.end = float(e < zero ? len : e);
  }
  const Mat4* am = c.ActorMatrix();
  const Mat4 a = am ? *am : kIdentity;
  const launch::RootDelta fr = c.FrameRoot();
  const Vec3 turned = Rotate(Row(a.r[2]), fr.q);
  const sf t = c.AnimTime();
  Vec3 disp, facing;
  if (!(t > sf(p.start)) || t >= sf(p.end)) {
    disp = {0.0f, Len(fr.t), 0.0f};
    facing = turned;
  } else {
    const sf k = c.HandReach();
    const sf tx = k * sf(p.normal.x) + sf(p.point.x), ty = k * sf(p.normal.y) + sf(p.point.y),
             tz = k * sf(p.normal.z) + sf(p.point.z);
    float clip_len, phase;
    c.PlayingClip(&clip_len, &phase);
    const sf at = sf(clip_len) * sf(phase);
    const sf from = fmax_sse(at, sf(p.start));
    const sf frac = fmin_sse(fmax_sse(sf(dt) / (sf(p.end) - from), zero), one);
    const launch::RootDelta A = c.Root(float(at), p.end);
    const launch::RootDelta B = c.Root(p.start, p.end);
    const sf hA = LenXZ_MaxXZ(A.t.x, A.t.z), hB = LenXZ_MaxXZ(B.t.x, B.t.z);
    const sf fy = fabs_bits(sf(fr.t.y)), ay = fabs_bits(sf(A.t.y)), by = fabs_bits(sf(B.t.y));
    sf sh = frac, sv = frac;
    if (hB >= eps) sh = hA >= eps ? LenXZ_MaxZX(fr.t.x, fr.t.z) / hA : one;
    if (by >= eps) sv = ay >= eps ? fy / ay : one;
    const Vec4& pos = a.r[3];
    disp = {float((tx - sf(pos.x)) * sh), float((ty - sf(pos.y)) * sv), float((tz - sf(pos.z)) * sh)};
    facing = Row(a.r[2]);
  }
  c.Move(disp, facing);
}

void AnimEntryUpdate(WallRunAnimEntry& p, float dt, WallRunAnimEntryCalls& c) {
  if ((p.batch_flags & 2) || !(p.batch_flags & 1)) return;
  AnimEntryMotion(p, float(sf(dt) * sf(p.time_scale)), c);
}

void AnimEntryRefresh(WallRunAnimEntry& p, WallRunAnimEntryCalls& c) {
  if ((p.batch_flags & 2) || !(p.batch_flags & 1)) return;
  AnimEntryFrames(p, c);
}

void AnimEntryDriverFrames(WallRunAnimEntryLocal& d, WallRunAnimEntryLocalCalls& c) {
  BaseFrame(d, c);
  const Mat4& m = d.to_world;
  d.point = ToWorldPoint(m, d.l_point, true);
  d.normal = MulDir(m, d.l_normal, kXY, kXY, kYX);
  d.cam = ToWorldPoint(m, d.l_cam, false);
}

void AnimEntryDriverOnEnter(WallRunAnimEntryLocal& d, const WallRunAnimEntryRequest& q,
                            WallRunAnimEntryLocalCalls& c) {
  BaseOnEnter(d, q.f21, q.wall_ref, q.point, q.normal, c, [&] { AnimEntryDriverFrames(d, c); });
  d.l_point = q.point;
  d.l_normal = q.normal;
  d.reenter_handle = d.wall_handle;
  d.reenter = 0;
  d.window_end = F(0x7149f2ca);
  AnimEntryDriverFrames(d, c);
  d.cam = c.CameraPoint();
  d.l_cam = ToLocal(d, d.cam, false);
  const sf b = 0.3f;
  c.CameraBack({float(b * sf(d.normal.x)), float(b * sf(d.normal.y)), float(b * sf(d.normal.z))});
  const sf k = c.Clearance();
  c.Feet({float(k * sf(d.normal.x)), float(k * sf(d.normal.y)), float(k * sf(d.normal.z))});
  c.RegisterEvent();
}

bool AnimEntryDriverCheckTransitions(WallRunAnimEntryLocal& d, const WallRunProbe& W, const WallRunReentryTm& tm,
                                     WallRunAnimEntryLocalCalls& c) {
  const WallRunAnimEntry& p = c.Remote();
  if (!(sf(p.end) <= sf(c.RemoteTimeInPhase()))) return false;
  WallRunReentryOptions opts;
  opts.dir = p.dir;
  opts.min_speed = float(sf(c.TmF7d4()) * sf(8.0f));
  opts.use_dir = 1;
  if (d.reenter) {
    const Vec3 fwd = {-d.normal.x, -d.normal.y, -d.normal.z};
    if (ReEnter(d.point, d.normal, d.reenter_handle, fwd, &opts, W, tm, c)) return true;
  }
  return c.Fall();
}

void AnimEntryDriverOnExit(WallRunAnimEntryLocalCalls& c) {
  c.BaseExit();
  c.AbilityUnlock();
  c.Cache2d8Exit();
  c.CameraHintClear();
  c.ManagerExit(4.0f);
}

void AnimEntryDriverEvent(WallRunAnimEntryLocal& d, float value, WallRunAnimEntryLocalCalls& c) {
  const sf len = c.AnimLength();
  const sf e = fmin_sse(sf(d.window_end), len) + sf(0.07f);
  const sf t = c.AnimTime();
  const sf r = sf(c.HandReach()) + sf(0.3f);
  const Vec3 target = {float(r * sf(d.normal.x) + sf(d.point.x)), float(r * sf(d.normal.y) + sf(d.point.y)),
                       float(r * sf(d.normal.z) + sf(d.point.z))};
  const Mat4* am = c.ActorMatrix();
  const Vec3 goal = e > t ? target : Row((am ? *am : kIdentity).r[3]);
  const sf rem = fmax_sse(e - t, sf(0.0f));
  const sf f = rem > sf(0.001f) ? fmin_sse(sf(value) / rem, sf(1.0f)) : sf(1.0f);
  const sf cx = d.cam.x, cy = d.cam.y, cz = d.cam.z;
  const Vec3 N = {float((sf(goal.x) - cx) * f + cx), float((sf(goal.y) - cy) * f + cy),
                  float((sf(goal.z) - cz) * f + cz)};
  c.CameraMove(N);
  d.cam = N;
  d.l_cam = ToLocal(d, N, false);
}

void AnimEntryDriverUpdate(WallRunAnimEntryLocal& d, const WallRunProbe& W, WallRunAnimEntryLocalCalls& c) {
  if ((d.batch_flags & 2) || !(d.batch_flags & 1)) return;
  const sf none = F(0x7149f2ca), w = d.window_end;
  if (!(w < none) && !(w > none)) {
    const sf len = c.AnimLength();
    const sf e = c.ActorEvent(0xafea2dde);
    d.window_end = float(e < sf(0.0f) ? len : e);
  }
  d.reenter = W.valid;
  if (!d.reenter) return;
  d.point = W.point;
  d.normal = W.normal;
  d.l_point = ToLocal(d, d.point, true);
  d.l_normal = MulDir(d.to_local, d.normal, kYX, kXY, kXY);
  d.reenter_handle = W.wall_handle;
}

void AnimEntryDriverRefresh(WallRunAnimEntryLocal& d, WallRunAnimEntryLocalCalls& c) {
  if ((d.batch_flags & 2) || !(d.batch_flags & 1)) return;
  AnimEntryDriverFrames(d, c);
}

}  // namespace msm2::wallrun
