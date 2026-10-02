// Slingshot driver HeroStateSlingshotPlantLocal (docs/re/abilities/slingshot.md).
#include "msm2/abilities_slingshot.h"

#include <cstring>

#include "../math/sse.h"
#include "msm2/state_air.h"

namespace msm2::abilities {

using detail::F;

float PerkModify(float base, const PerkModifier& m) {
  switch (m.op) {
    case 0: return m.value;
    case 1: return float(sf(base) + m.value);
    case 2: return float(sf(base) * m.value);
    default: return base;
  }
}

void SlingshotCharge(SlingshotLocal& d, const SlingshotConfig& cfg, float dt, SlingshotChargeEnv& env) {
  const SlingshotSetup& s = d.super ? cfg.Super : cfg.Standard;
  const sf zero = s.ChargeTimeZero, full = s.ChargeTimeFull;
  const bool zip = env.ActionDown(kActionWebZip);
  const bool aim = env.ActionDown(kActionAimMode);
  d.charging = d.charging && (zip || aim);
  const PerkModifier* perk = env.FastChargePerk();
  const sf rate = perk ? PerkModify(1.0f, *perk) : 1.0f;
  sf t = d.chargeTime;
  if (d.charging) t = rate * dt + t;
  d.chargeTime = float(t);
  d.charge = Ramp(float(t), float(zero), float(full));
  d.aimReleased = aim ? 0.0f : float(sf(dt) + d.aimReleased);
  d.aimLetGo = d.aimLetGo || d.aimReleased > F(0x3d8f5c29);
}

bool SlingshotLaunch(SlingshotLocal& d, const SlingshotConfig& cfg, SlingshotLaunchEnv& env) {
  const SlingshotSetup& s = d.super ? cfg.Super : cfg.Standard;
  const sf c = d.charge;
  const sf w = sqrt_ss(c) * c;
  const zip::ExitResult r =
      zip::LaunchVelocity(s.ChargeZero, env.ChargeBoostPerk() ? s.ChargeFullBoosted : s.ChargeFull, float(w), d.aimDir);
  env.TrackerReset();
  env.TrackerLaunch(r.vel);
  env.Lockout(r.lockout);
  state::SwingJumpData jd;
  jd.gravity = r.rise_gravity;
  jd.jumpGravity = r.fall_gravity;
  jd.anim = 0x4087addd;
  jd.f20 = r.ttp;
  jd.f30 = float(fmin_sse(fmax_sse((sf(NegElev(d.aimDir)) - F(0xbfc90fdb)) * F(0x3ea2f983), sf(0.0f)), sf(1.0f)));
  if (!env.RequestSwingJump(r.vel, jd)) return false;
  env.LaunchSound();
  d.launched = 1;
  env.ReleaseBlend(float(sf(r.ttp) * 0.5f), r.ttp);
  const MomentumMoveData& m = s.MomentumReward;
  const sf half = sf(m.DecayDelay) * 0.5f;
  env.MomentumReward(float(c * m.Boost), m.BoostCap, float((sf(m.DecayDelay) - half) * c + half), m.RetriggerDelay);
  env.AeroReward(1.0f, float(sf(s.AeroMeterMax) * c), s.AeroMeterDelay);
  return true;
}

namespace {

const float kRadToDeg = F(0x42652ee0);  // .rdata 0x530c2a0
const float kDegToRad = F(0x3c8efa35);  // .rdata 0x52f850c
const float kInv15 = F(0x3d888889);     // .rdata 0x534c228
const float kInv35 = F(0x3cea0ea1);     // .rdata 0x541b874

// The inline (x, 0, z) normalize of 0x1311330 and 0x1312880: NormXZ_MaxZ0X, unchanged when both are 0.
Vec3 FlatNorm(sf x, sf z) {
  const XZ n = NormXZ_MaxZ0X(x, z);
  return {float(n.x), 0.0f, float(n.z)};
}

// Aim steering: Sat(|distance to the limit the stick pushes toward| / 15).
sf TurnScale(sf toLimit) { return fmin_sse(fmax_sse(fabs_bits(toLimit) * kInv15, sf(0.0f)), sf(1.0f)); }

template <class T>
T ZtGet(const uint8_t (&zt)[0x64], size_t off) {
  T v;
  std::memcpy(&v, zt + off, sizeof v);
  return v;
}
template <class T>
void ZtPut(uint8_t (&zt)[0x64], size_t off, T v) {
  std::memcpy(zt + off, &v, sizeof v);
}

// 0x1393350 / 0x13934b0: world attach point at +off+8, handle +off cleared, flag.
void SetAttachWorld(uint8_t (&zt)[0x64], size_t off, uint32_t flag, const Vec3& p) {
  ZtPut(zt, off + 8, p);
  ZtPut<uint64_t>(zt, off, 0);
  ZtPut(zt, 0x60, ZtGet<uint32_t>(zt, 0x60) | flag);
}

// The angle shaping of 0x111bd60's zip-to-perch aim: kept under 10 degrees, 10..20 up to 45, 0 beyond.
sf ShapeYaw(sf a) {
  const sf m = fabs_bits(a);
  if (!(m >= sf(10.0f))) return a;
  if (!(m >= sf(45.0f))) {
    const sf v = (sf(Ramp(float(m), 10.0f, 45.0f)) + 1.0f) * 10.0f;
    return sf(0.0f) <= a ? v : -v;
  }
  return 0.0f;
}
sf ShapePitch(sf a) {
  const sf m = fabs_bits(a);
  if (!(m >= sf(10.0f))) return a;
  if (!(m >= sf(45.0f))) {
    const sf v = (fmin_sse(fmax_sse((m - 10.0f) * kInv35, sf(0.0f)), sf(1.0f)) + 1.0f) * 10.0f;
    return sf(0.0f) <= a ? v : -v;
  }
  return 0.0f;
}

}  // namespace

bool TransitionSlingshot(state::TransitionManager& tm, uint8_t (&zt)[0x64], uint32_t tdType, SlingshotTransitionEnv& env) {
  if ((TmGet<uint32_t>(tm, 0x7c8) >> 13) & 1) return false;
  if ((uint32_t(tm.f7c0) >> 5) & 1) return false;
  const bool aim = env.ActionDown(kActionAimMode);
  const bool both = env.ActionDown(kActionJump) && aim;
  if (env.CombatBlocked()) return false;
  if (!(ZtGet<uint32_t>(zt, 0x60) & 0x218)) return false;
  const zip::ZipEntry* e = env.Target();
  if (!both) {
    tm.f803 = uint8_t((tm.f803 & ~8) | ((env.TargetingZipComp() & 1) << 3));
    return false;
  }
  if (!e) return false;
  const bool super = e->type == 0x12;
  if (!super && !env.Perk()) return false;
  const Vec3 p = tm.pos;
  if ((e->zp_h[0] | e->zp_h[1]) && env.ZipPointEntity(e->zp_h)) {
    zip::SetZipPoint(zt, e->zp_h, e->zp_t, false, env);
  } else {
    const Vec3 cam = TmGet<Vec3>(tm, 0x740);
    const Vec3 cn = Norm({cam.x, 0.0f, cam.z});
    Vec3 normal{-cn.x, -cn.y, -cn.z};
    Vec3 target{float(sf(cam.x) * 100.0f + p.x), float(sf(100.0f) * cam.y + p.y), float(sf(cam.z) * 100.0f + p.z)};
    if (super) {
      const Mat4 m = env.EntityWorld(e->u9c);
      const Vec3 n = Norm({float((sf(100.0f) * m.r[2].x + e->left.x) - p.x), 0.0f,
                           float((sf(100.0f) * m.r[2].z + e->left.z) - p.z)});
      const Mat3 b = BasisFromDir(n, {0.0f, 1.0f, 0.0f});
      const sf cx = cam.x, cy = cam.y, cz = cam.z;
      const Vec3 local{float((cy * b.r[0].y + cx * b.r[0].x) + cz * b.r[0].z),
                       float((cy * b.r[1].y + cx * b.r[1].x) + cz * b.r[1].z),
                       float((cy * b.r[2].y + cx * b.r[2].x) + cz * b.r[2].z)};
      const sf yaw = sf(Atan2(local.x, local.z)) * kRadToDeg;
      const sf pitch = sf(NegElev(local)) * kRadToDeg;
      const Quat qp = AxisAngle(b.r[0], float(ShapePitch(pitch) * kDegToRad));
      const Quat qy = AxisAngle({0.0f, 1.0f, 0.0f}, float(ShapeYaw(yaw) * kDegToRad));
      const Vec3 v = Rotate(Rotate(n, qp), qy);
      normal = n;
      target = {float(sf(100.0f) * v.x + p.x), float(sf(100.0f) * v.y + p.y), float(sf(v.z) * 100.0f + p.z)};
    }
    ZtPut(zt, 0x38, target);
    ZtPut(zt, 0x44, normal);
    ZtPut(zt, 0x60, ZtGet<uint32_t>(zt, 0x60) & ~6u);
    if (e->has_l || e->has_r) {
      SetAttachWorld(zt, 0x10, 0x1000, e->has_l ? e->left : e->right);
      SetAttachWorld(zt, 0x24, 0x2000, e->has_r ? e->right : e->left);
    }
  }
  if (!env.JumpHeld()) {
    env.Rumble();
    return false;
  }
  SlingshotTD td;
  std::memset(&td, 0, sizeof td);
  td.type = tdType;
  td.size = 0x6c;
  const Vec3 t = ZtGet<Vec3>(zt, 0x38);
  td.dir = Norm({float(sf(t.x) - p.x), float(sf(t.y) - p.y), float(sf(t.z) - p.z)});
  const uint32_t f = ZtGet<uint32_t>(zt, 0x60);
  if ((td.hasRight = (f >> 13) & 1)) td.right = ZtGet<Vec3>(zt, 0x2c);
  if ((td.hasLeft = (f >> 12) & 1)) td.left = ZtGet<Vec3>(zt, 0x18);
  td.super = super;
  const uint64_t rh = env.AttachHandle(e->id_r), lh = env.AttachHandle(e->id_l);
  std::memcpy(td.rightHandle, &rh, 8);
  std::memcpy(td.leftHandle, &lh, 8);
  if (tm.f7d0 & 0x180000) {
    env.Tracker88(td.beamTarget, &td.beamParam);
    td.beam = (tm.f7d0 >> 19) & 1;
    td.perch = (tm.f7d0 >> 20) & 1;
  }
  return env.Request(td);
}

void SlingshotOnEnter(SlingshotLocal& d, const SlingshotTD& td, const SlingshotConfig& cfg, SlingshotEnterEnv& env) {
  env.BaseEnter();
  d.enterDir = td.dir;
  d.aimDir = td.dir;
  d.beam172 = td.beam;
  d.beam173 = td.perch;
  std::memcpy(d.beamTarget, td.beamTarget, 8);
  d.beamParam = td.beamParam;
  d.super = td.super;
  d.startPos = env.ActorPosition();
  d.charge = 0.0f;
  d.chargeTime = 0.0f;
  d.charging = 1;
  d.aimLetGo = 0;
  d.aimReleased = 0.0f;
  d.aimViewNew = 1;
  d.cameraSet = 0;
  d.yaw = 0.0f;
  d.launched = 0;
  if (NegElev(d.enterDir) > 0.0f) {
    const Vec3 f = FlatNorm(d.enterDir.x, d.enterDir.z);
    d.enterDir = f;
    d.aimDir = f;
  }
  env.Rumble();
  env.CameraHold();
  if (!d.cameraSet) {
    uint64_t asset;
    std::memcpy(&asset, reinterpret_cast<const uint8_t*>(&cfg) + 0x1d4, 8);
    if ((asset >> 32 ? asset >> 32 : uint32_t(asset)) != 0) env.CameraBlendIn(cfg);
    d.cameraSet = 1;
  }
  env.EnterSound();
}

void SlingshotAim(SlingshotLocal& d, float dt, SlingshotStepEnv& env) {
  const sf t = dt;
  const sf my = env.Axis(0x73420c96);
  const sf e0 = sf(NegElev(d.enterDir)) * kRadToDeg;
  const sf hi = fmin_sse(e0 + 12.0f, sf(7.0f));
  const sf lo = fmax_sse(fmin_sse(e0, sf(-70.0f)), e0 - 12.0f);
  const sf e = sf(NegElev(d.aimDir)) * kRadToDeg;
  const sf ps = TurnScale(sf(0.0f) < my ? e - lo : e - hi);
  const sf ne = fmin_sse(fmax_sse((my * -2.0f - ps * my * 38.0f) * t + e, lo), hi);
  const Vec3 axis = [&] {
    const XZ n = NormXZ_MaxZ0X(sf(d.enterDir.z), -sf(d.enterDir.x));
    return Vec3{float(n.x), 0.0f, float(n.z)};
  }();
  d.aimDir = Rotate(d.aimDir, AxisAngle(axis, float((ne - e) * kDegToRad)));

  const sf mx = env.Axis(0x4453c00);
  const sf y = d.yaw;
  const sf ys = TurnScale(mx >= sf(0.0f) ? y - 10.0f : y - -10.0f);
  const sf ny = fmin_sse(fmax_sse((ys * mx * (t * 38.0f) + (mx + mx) * t) + y, sf(-10.0f)), sf(10.0f));
  d.yaw = float(ny);
  d.aimDir = Rotate(d.aimDir, AxisAngle({0.0f, 1.0f, 0.0f}, float((ny - y) * kDegToRad)));

  if (d.aimViewNew) {
    d.aimView = env.AimViewRequest(d.aimDir);
    d.aimViewNew = 0;
  } else {
    env.AimViewUpdate(d.aimView, d.aimDir);
  }
}

void SlingshotStep(SlingshotLocal& d, const SlingshotConfig& cfg, float dt, SlingshotStepEnv& env) {
  SlingshotCharge(d, cfg, dt, env);
  SlingshotAim(d, dt, env);
  const Vec3 p = env.ActorPosition();
  const sf dx = sf(p.x) - d.startPos.x, dy = sf(p.y) - d.startPos.y, dz = sf(p.z) - d.startPos.z;
  const XZ side = NormXZ_MaxZ0X(sf(d.enterDir.z), -sf(d.enterDir.x));
  const sf along = (sf(d.enterDir.y) * dy + sf(d.enterDir.x) * dx) + sf(d.enterDir.z) * dz;
  if (fabs_bits(along) > sf(8.0f) || fabs_bits(dx * side.x + dz * side.z) > sf(4.0f)) d.aimLetGo = 1;
}

void SlingshotOnExit(SlingshotLocal& d, bool next, const SlingshotConfig& cfg, SlingshotExitEnv& env) {
  env.BaseExit();
  if (env.HasRumble()) {
    env.RumbleStop();
    if (d.aimLetGo) env.RumbleRelease();
  }
  if (env.HasCamera()) {
    env.CameraRelease();
    if (d.cameraSet) {
      env.CameraBlendOut(cfg);
      d.cameraSet = 0;
    }
    env.CameraShake();
  }
  if (!d.launched && next) env.CancelSound();
}

bool SlingshotCheckTransitions(SlingshotLocal& d, const SlingshotConfig& cfg, SlingshotCheckEnv& env) {
  if (!env.Ready()) return false;
  if (d.aimLetGo && d.charging) {
    if ((d.beam172 || d.beam173) && env.TransitionBeamIdle(d.beamParam)) return true;
    if (env.TransitionIdle()) return true;
  }
  if (d.charging) return false;
  return SlingshotLaunch(d, cfg, env);
}

namespace {

// 0x1310950: look at the anchors' midpoint, and the graph float Pull_Time while the charge or charge-idle clip plays.
void SlingshotLookAt(SlingshotProc& p, float dt, bool reset, SlingshotProcEnv& env) {
  const sf half = 0.5f;
  const Vec3 mid{float((sf(p.right.x) + p.left.x) * half), float((sf(p.right.y) + p.left.y) * half),
                 float((sf(p.right.z) + p.left.z) * half)};
  if (reset) env.LookAtReset();
  env.LookAtLimits(-180.0f, 180.0f);
  env.LookAt(dt, mid);
  p.pull = 0.0f;
  if (p.anim != p.animCharge && p.anim != p.animChargeIdle) return;
  const sf t = sf(dt) + p.pullTime;
  p.pullTime = float(t);
  sf w;
  if (!(t >= half)) {
    w = fmin_sse(fmax_sse(t + t, sf(0.0f)), sf(1.0f)) * F(0x3f0ccccd);
  } else {
    const sf end = fmax_sse(fmax_sse(sf(p.f158), sf(F(0x3f19999a))), sf(3.0f));
    w = sf(Ramp(float(t), 0.5f, float(end))) * F(0x3ee66666) + F(0x3f0ccccd);
  }
  p.pull = float(w);
  env.SetGraphFloat(0x17668e4e, p.pull);  // crc 0x307b620("Pull_Time", 0xedb88320)
}

// The anim sequence of 0x1310860 / 0x1310b20: sling, then charge, then the charge idle, each when the playing one
// is within 0.05 of its end.
void SlingshotAnimStep(SlingshotProc& p, SlingshotProcEnv& env) {
  const bool near = env.NearEnd(0.05f);
  if (p.anim == p.animSling) {
    if (!near) return;
    env.RequestClip(p.animCharge, -1.0f);
    p.anim = p.animCharge;
  } else if (p.anim == p.animCharge) {
    if (!near) return;
    env.RequestClip(p.animChargeIdle, -1.0f);
    p.anim = p.animChargeIdle;
  }
}

}  // namespace

void SlingshotProcOnEnter(SlingshotProc& p, const SlingshotTD& td, SlingshotProcEnv& env) {
  env.BaseEnter();
  p.dir = td.dir;
  p.left = td.left;
  p.right = td.right;
  p.leftId = env.HandleId(td.leftHandle);
  p.rightId = env.HandleId(td.rightHandle);
  p.beamId = env.HandleId(td.beamTarget);
  p.beamParam = td.beamParam;
  p.rightBone = p.leftBone = 0;
  p.face = FlatNorm(p.dir.x, p.dir.z);
  p.macro = env.MacroSet(0x2000);
  p.lineAsset = 0;
  p.lineLeft = p.lineRight = 0;
  p.lineTime = -1.0f;
  p.linesFired = 0;
  p.animSling = 0x4c31f793;
  p.animCharge = 0x836d639f;
  p.animChargeIdle = 0x9b7468c7;
  p.animToJump = 0x86909ff4;
  p.chargeTime = F(0x3eb33333);
  p.f158 = 1.0f;
  p.pullTime = 0.0f;
  p.faceOn = 1;
  p.pull = 0.0f;
  if (td.beam || td.perch) {
    p.animSling = 0x38a076ab;
    p.animCharge = 0x40ed5c06;
    p.animChargeIdle = 0xeea173d1;
    p.animToJump = 0xbd4624c1;
    env.MoverFlags(false, false, true);
  }
  env.RiderAttach(p.beamId);
  env.GraphReset();
  SlingshotLookAt(p, 0.0f, true, env);
  const uint64_t h = env.RequestClip(p.animSling, -1.0f);
  env.SetRate(float(sf(env.ClipLength(h)) / p.chargeTime));
  p.anim = p.animSling;
  env.GraphReset();
  p.lineTime = -1.0f;
  float t;
  uint64_t asset;
  if (env.LineEvent(&t, &asset)) {
    p.lineTime = t;
    p.lineAsset = asset;
  }
  p.lineTime = float(fmax_sse(sf(p.lineTime), sf(0.0f)));
}

void SlingshotProcUpdate(SlingshotProc& p, float dt, SlingshotProcEnv& env) {
  const Vec3 a = env.ActorPosition();
  Vec3 q = a;
  if (!env.BeamComponentPoint(p.beamId, p.beamParam, &q)) {
    Mat4 m;
    Vec3 local;
    if (env.BeamZipPointFrame(p.beamId, p.beamParam, m, local)) q = zip::ZipPointWorld(m, local);
  }
  const Vec3 disp{float(sf(q.x) - a.x), float(sf(q.y) - a.y), float(sf(q.z) - a.z)};
  Vec3 facing = p.face;
  if (p.faceOn) {
    const Mat4 m = env.HeroMatrix();
    const sf ahead = (sf(p.face.y) * m.r[2].y + sf(m.r[2].x) * p.face.x) + sf(p.face.z) * m.r[2].z;
    const wallrun::FacingRequest r{p.face, 100000.0f, 0.0f, env.LayerLength(), uint8_t(ahead > sf(0.0f)), 0, 1};
    env.Facing(&facing, r);
  }
  env.HeroMove(disp, facing, p.faceOn != 0);
  SlingshotAnimStep(p, env);
  SlingshotLookAt(p, dt, false, env);
  env.AnchorFollow(p.leftId, &p.left, &p.leftBone);
  env.AnchorFollow(p.rightId, &p.right, &p.rightBone);
  env.WebLines(false);
  env.WebLinesFire(dt);
}

void SlingshotProcOnExit(SlingshotProc& p, SlingshotProcEnv& env) {
  env.BaseExit();
  env.WebLines(true);
  if (env.HasLineSystem()) {
    env.LineRelease(&p.lineLeft);
    env.LineRelease(&p.lineRight);
  }
  if (p.macro) env.MacroClear(p.macro);
  env.RiderDetach();
  env.GraphReset();
  env.MoverFlags(false, false, false);
}

void SlingshotLinesFire(SlingshotProc& p, float timeInPhase, webline::StateLineCalls& c) {
  if (!(timeInPhase >= p.lineTime) || p.linesFired) return;
  const uint64_t cfg = int32_t(p.lineAsset >> 32) < 0 ? c.RopeAsset(p.lineAsset) : 0;
  if (c.Acquire(&p.lineLeft, 3, 0, cfg, 0x100, 0)) {
    if (p.leftBone) c.FarJoint(p.lineLeft, p.leftId, p.leftBone);
    else c.FarPoint(p.lineLeft, p.left);
  }
  if (c.Acquire(&p.lineRight, 3, 1, cfg, 0x100, 0)) {
    if (p.rightBone) c.FarJoint(p.lineRight, p.rightId, p.rightBone);
    else c.FarPoint(p.lineRight, p.right);
  }
  p.linesFired = 1;
}

}  // namespace msm2::abilities
