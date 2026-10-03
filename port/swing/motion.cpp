#include "motion.h"

#include "../math/sse.h"
#include "arc.h"
#include "common.h"

namespace msm2 {

using detail::sqrt_ss;

namespace {

Vec3 Xyz(const Vec4& v) { return {v.x, v.y, v.z}; }

// vucomiss + je: equal or unordered.
bool EqualOrNaN(float a, float b) { return !(a < b || a > b); }

float StateNow(const SwingStateValue& sv, const SwingMotionEnv& e, SwingMotionWorld& w) {
  if (sv.flags & 0xe) return w.StateClock(sv);
  return (float)e.now;
}

// 0x3676910: the time is stamped on every set, the previous value only kept when the value changes.
void SetState(SwingStateValue& sv, uint8_t v, const SwingMotionEnv& e, SwingMotionWorld& w) {
  float t = StateNow(sv, e, w);
  if (sv.value != v) sv.prev = sv.value;
  sv.flags |= 1;
  sv.time = t;
  sv.value = v;
}

// 0x3676890
float StateAge(const SwingStateValue& sv, const SwingMotionEnv& e, SwingMotionWorld& w) {
  return fmax_sse(StateNow(sv, e, w) - sv.time, 0.0f);
}

// 0x132c260
void AnimRequestLoop(SwingProcessor& p) {
  p.anim_req = 0xd82aaf8c;
  p.anim_req_arg = 0;
  p.anim_flag0 = 1;
  p.anim_req_set = 1;
  p.anim_req_set2 = 1;
}

// 0x132c230
void AnimRequestHigh(SwingProcessor& p) {
  p.anim_req = 0x9413ffd2;
  p.anim_req_arg = 0;
  p.anim_flag0 = 1;
  p.anim_req_set = 1;
  p.anim_req_set2 = 1;
}

// Driver snapshot + 0x132c160(proc, hash, flags).
void AnimRequest(SwingDriver& d, SwingProcessor& p, uint32_t hash, uint32_t flags) {
  d.anim_xf = d.actor_xf;
  p.anim_hash = hash;
  p.anim_flag0 = flags & 1;
  p.anim_flag1 = (flags >> 1) & 1;
  p.anim_flag2 = (flags >> 2) & 1;
}

// 0x350f0e0 MoverStandard_GetVelocity(mover, out, withOffset).
Vec3 SwingMotionWorld::MoverVelocity(const MoverStandard& m, bool withOffset) {
  float inv = 1.0f / m.step_dt;
  float k = 0.0f < m.step_dt ? inv : 0.0f;
  Vec3 d = {m.pos.x - m.prev_pos.x, m.pos.y - m.prev_pos.y, m.pos.z - m.prev_pos.z};
  if (withOffset) d = {d.x - m.offset.x, d.y - m.offset.y, d.z - m.offset.z};
  return {d.x * k, d.y * k, d.z * k};
}

// 0x133b020: yaw rate of the velocity heading (+0x634) and the camera swing turn.
void YawRate(SwingDriver& d, SwingMotionWorld& w) {
  float a0 = Atan2(d.prev_vel.x, d.prev_vel.z);
  float a1 = Atan2(d.vel.x, d.vel.z);
  float r = (WrapPi(a1 - a0) * 57.295776f) / d.last_dt;
  d.facing_in = r;
  if (!(Len2(d.prev_vel) >= 0.01f)) {
    d.facing_in = 0.0f;
    r = 0.0f;
  }
  const Vec3 h = Swing_NormXZ(d.vel.x, d.vel.z);
  float wt = d.stick_mag;
  if (d.stick_mag > 0.1f) {
    float c = h.z * d.stick_dir.x - h.x * d.stick_dir.z;
    if ((c > 0.0f) != (r > 0.0f))
      wt = 0.0f;
    else
      wt = fmin_sse(fmax_sse(AngleBetween(d.stick_dir, h) * 1.9098593f - 0.6666667f, 0.0f), 1.0f);
  }
  float a = d.facing_in;
  float t = fmin_sse(fmax_sse((fabs_bits(a) - 14.0f) * 0.04761905f, 0.0f), 1.0f);
  w.CameraSwingTurn(a * t, wt);
}

// 0x133a500: facing mode and swing animation stage.
void AnimState(SwingDriver& d, SwingMotionEnv& e, SwingMotionWorld& w) {
  const Vec3 Bw = Swing_WorldAttachAlt(d, d.attach_b);
  const Vec3 P = Xyz(d.actor_xf.r[3]);
  const SwingArc sa = Swing_ArcAngles(Bw, P, d.tan_dir, false);
  SwingProcessor& proc = *e.proc;
  const Vec3 Aw = Swing_WorldAttachAlt(d, d.attach_a);
  const Vec3 B = Swing_WorldAttachB(d);
  auto hanging = [&] { return !(w.CharacterByte(0xa0) & 1) || (w.CharacterByte(0xa8) & 1); };
  auto highAbove = [&] { return NegElev(Norm(P - B)) * 57.295776f > 70.0f; };

  switch ((int8_t)d.facing_mode.value) {
    case 0:
      break;
    case 1:
      if (hanging()) {
        SetState(d.facing_mode, 0, e, w);
        d.anim_hash = 0;
        AnimRequest(d, proc, 0, 0);
      }
      return;
    case 2:
      if (hanging()) {
        SetState(d.facing_mode, 3, e, w);
        d.anim_hash = 0x72d1384e;
        AnimRequest(d, proc, 0x72d1384e, 1);
      }
      return;
    default:
      return;
  }

  if (d.mode != 0) {
    if (0.0f > d.tan_dir.y && !(0.0f > d.prev_tan.y)) {
      const Vec3 n = Norm({d.tan_dir.x, 0.0f, d.tan_dir.z});
      const Vec4& f = d.actor_xf.r[2];
      float dot = (n.y * f.y + n.x * f.x) + n.z * f.z;
      if (dot >= 0.3f && Len2(d.vel) >= 1.0f) {
        uint8_t s = d.anim_stage.value;
        if (s == 0) {
          AnimRequestLoop(proc);
          s = 1;
        } else if (s == 1 && highAbove()) {
          AnimRequestHigh(proc);
          s = 2;
        }
        SetState(d.anim_stage, s, e, w);
      } else {
        int8_t s = (int8_t)d.anim_stage.value;
        uint8_t ns;
        if (s == 0) {
          AnimRequestLoop(proc);
          d.anim_hash = 0xf70f28b4;
          if (proc.f2e2 != 0)
            d.anim_hash = 0xbd08b51b;
          else
            d.anim_hash = proc.f2e1 != 0 ? 0xfc3030fa : 0x19190e18;
          ns = 1;
        } else if (s == 1 && highAbove()) {
          AnimRequestHigh(proc);
          d.anim_hash = 0xa5f21c32;
          ns = 2;
        } else {
          d.anim_hash = s == 2 ? 0x5740ae03 : 0xf70f28b4;
          ns = (uint8_t)s;
        }
        SetState(d.facing_mode, 1, e, w);
        SetState(d.anim_stage, ns, e, w);
        AnimRequest(d, proc, d.anim_hash, 7);
      }
    } else if (d.anim_stage.value == 0) {
      const Vec3 nd = Norm(P - Aw);
      const Vec3 hz = Norm({nd.x, 0.0f, nd.z});
      float k = d.vel.z * hz.z + d.vel.x * hz.x;
      Vec3 R = {d.vel.x - k * hz.x, -(k * hz.y), d.vel.z - k * hz.z};
      float e1 = NegElev(nd), e2 = NegElev(d.tan_dir);
      if (!(e1 * 57.295776f >= 50.0f) && !(fabs_bits(e2 * 57.295776f) >= 20.0f) && Len(R) > 4.0f) {
        AnimRequestLoop(proc);
        SetState(d.anim_stage, 1, e, w);
      }
    }
  }

  const float hd = float(LenXZ_MaxZX(P.x - Aw.x, P.z - Aw.z));
  if (!(fabs_bits(90.0f - sa.arc) >= 5.0f) && !(Len(d.vel) >= 3.0f) && !(hd >= 3.0f) &&
      StateAge(d.facing_mode, e, w) > 0.5f) {
    SetState(d.facing_mode, 2, e, w);
    d.anim_hash = 0x1289f384;
    AnimRequest(d, proc, 0x1289f384, 1);
  }
}

// 0x133c7e0: tangent pitch category and its message on change.
void PitchCategory(SwingDriver& d, const SwingEnv& e, SwingMotionWorld& w) {
  float el = NegElev(d.tan_dir) * -57.295776f;
  const HeroSwingConfig& c = *e.cfg;
  uint8_t cat;
  if (!(el >= c.PitchCat1))
    cat = 0;
  else if (!(el >= c.PitchCat2))
    cat = 1;
  else
    cat = el > c.PitchCat3 ? 3 : 2;
  if (d.pitch_cat != 0xff && d.pitch_cat != cat) {
    static const uint32_t kHash[4] = {0xb0a6aa82, 0xf0651261, 0x1dfd3d84, 0x32177c49};
    w.PostPitch(kHash[cat]);
  }
  d.pitch_cat = cat;
}

}  // namespace

void Swing_UpdateMotion(SwingDriver& d, SwingMotionEnv& e, SwingMotionWorld& w, float dt) {
  const Mat4& xf = **static_cast<const Mat4* const*>(d.actor);
  const Mat4 M = BasisFromDirPos(Xyz(xf.r[3]), Xyz(xf.r[2]), {0.0f, 1.0f, 0.0f});
  w.SetActorMatrix(M);
  d.volume_obj = w.VolumeObject(Xyz(M.r[3]));
  w.GravityVolumes(&d.volume_grav, &d.up_grav_scale);

  const Vec3 A0 = Swing_WorldAttachA(d);
  const Vec3 B = Swing_WorldAttachAlt(d, d.attach_b);
  d.attach_a = e.proc->attach_local;
  const Vec3 dB = B - d.attach_b_prev;
  d.attach_b_prev = B;
  const float invdt = 1.0f / dt;
  d.attach_speed = dt >= 0.0001f ? Len(dB) * invdt : 0.0f;

  const SwingArc sa = Swing_ArcAngles(B, Xyz(d.actor_xf.r[3]), d.tan_vel, false);
  const float prevArc = EqualOrNaN(d.prev_arc, 1e30f) ? sa.arc : d.arc;
  const bool firstRate = EqualOrNaN(d.prev_arc_rate, 1e30f);
  d.first_tilt = d.first_tilt == 1e30f ? sa.tilt : d.first_tilt;
  d.tilt = sa.tilt;
  d.prev_arc = prevArc;
  const float rate = (WrapPi(sa.arc * 0.017453292f - prevArc * 0.017453292f) * 57.295776f) * invdt;
  d.arc = sa.arc;
  d.prev_arc_rate = firstRate ? rate : d.arc_rate;
  d.arc_rate = rate;
  d.ang_speed = (57.295776f / Len(A0 - Xyz(M.r[3]))) * Len(d.tan_vel);

  attach::ColliderInput ci{};
  ci.vel = d.vel;
  ci.ownerX = d.actor_xf.r[3].x;
  ci.ownerZ = d.actor_xf.r[3].z;
  ci.moverVel = w.MoverVelocity(*e.mover, false);
  ci.timeInState = TimeInState(d, e);
  attach::collider_update(d.collider, dt, ci, w.Collisions());
  Swing_UpdateInputAndConfig(d, e, w, dt);
  uint8_t flag = 0;
  Vec3 disp = Swing_Physics(d, e, dt);
  const Vec3 face = Swing_Facing(d, w, dt, &flag);

  if (1.0f > d.entry_blend) {
    const Vec3 mv = w.MoverVelocity(*e.mover, true);
    const float b = d.entry_blend;
    const float nb = MoveTowards(b, 1.0f, 2.0f, dt);
    const float mx = dt * mv.x, mz = dt * mv.z;
    d.entry_blend = nb;
    const float k = fmin_sse(fmax_sse((nb - b) / (1.0f - b), 0.0f), 1.0f);
    disp.x = (disp.x - mx) * k + mx;
    disp.z = (disp.z - mz) * k + mz;
  }

  YawRate(d, w);
  if (0.0f > d.f57c) d.f57c = fmin_sse(fmax_sse((d.vel.y - -5.0f) * 0.11111111f, 0.0f), 1.0f);

  float t0, t1, c0, c1;
  if (w.CameraBlendRange(&t0, &t1, &c0, &c1)) {
    const float k = TimeInState(d, e) < 0.33f ? d.f57c : 0.0f;
    const float x0 = t0 - (t0 + 50.0f) * k;
    const float x1 = t1 - (t1 + 50.0f) * k;
    const float r0 = MoveTowards(c0, x0, 100.0f, dt);
    const float r1 = MoveTowards(c1, x1, 100.0f, dt);
    w.SetCameraBlendRange(r0, r1);
  }

  bool steep = false;
  if (!e.g279a63) {
    const float el = NegElev(d.tan_dir);
    steep = d.mode == 1 && el * -57.295776f > 45.0f;
  }
  w.SetSteepUpswing(steep);

  AnimState(d, e, w);
  w.PostAction({disp, face, d.vel, d.tan_dir, d.facing_in, flag});
  d.last_dt = dt;
  PitchCategory(d, e, w);
}

}  // namespace msm2
