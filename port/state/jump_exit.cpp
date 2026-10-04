// HeroStateJumpLocal vf26 0x12e9dc0, vf27 0x12e9f30 and their layer-0 clip queries.
#include "msm2/state_jump_exit.h"

namespace msm2::state {

void JumpAction(FallProc& p, JumpActionEnv& env) {
  float scale = 1.0f;
  Vec3 disp{}, facing{};
  env.ReadField(0x71e819a6, &scale, 4);
  env.ReadField(0xcb86ef8f, &disp, 12);
  env.ReadField(0xb37847ee, &facing, 12);
  const bool direction = env.ReadField(0xd2e3b6dc, &p.f418, 12);
  p.flags474 = (p.flags474 & 0xf7) | (uint8_t(direction) << 3);
  env.ReadField(0xfcf6daa4, p.pad424, 12);
  float gravity = 0.0f;
  if (env.ReadField(0x5bf7469f, &gravity, 4)) p.f3b8 = gravity;
  env.FacingRates(scale, facing);
  uint8_t turn = 0;
  env.ReadField(0x7a248ff0, &turn, 1);
  const sf dt = env.StateDt();
  const sf inverse = sf(1.0f) / dt;
  const sf halfGravity = (dt * p.f3b8) * 0.5f;
  const sf vy = inverse * disp.y, vz = inverse * disp.z;
  p.vy = float(vy - halfGravity);
  p.vel = {float(inverse * disp.x), float(vy), float(vz)};
  env.Move(disp, facing, turn, false);
  p.flags474 &= 0xfd;
}

bool JumpVf26(const JumpLocal& d, const AirEntity* clip, uint8_t processorFlags,
              float surfaceNormalY, float contactTime) {
  const float clipTime = clip ? float(sf(clip->f400) * clip->f3f4) : 5.0f;
  if (d.f278 >= 0.0f && !(clipTime >= d.f278)) return false;
  const bool signChanged = (d.vy >= 0.0f) != (surfaceNormalY >= 0.0f);
  bool contactCheck = signChanged;
  if (contactCheck && (processorFlags & 0x40) && !(d.f278 >= 0.0f)) {
    const float duration = clip ? clip->f400 : 0.01f;
    contactCheck = clipTime > float(sf(duration) - 0.05f);
  }
  if (!contactCheck)
    contactCheck = (clip && (clip->flags & 4)) || uint32_t(d.type - 0xb) <= 1u || d.type == 0x38 ||
                   (d.gravity == 0.0f || d.gravity != d.gravity);
  // Native vcomiss(0, contactTime)/setbe also preserves the unordered edge.
  return contactCheck && !(0.0f > contactTime);
}

bool JumpVf27(JumpLocal& d, JumpExitEnv& env) {
  if (d.type - 0xb <= 1 || d.type == 0x38) return false;
  if (!(env.TimeInState() >= 0.05f)) return false;
  const FallProc& p = env.Processor();
  const float t = env.ClipTime();
  const bool late = d.f374 && t >= d.f298;
  if (!(t >= d.f268) && !late) return false;
  if (!(0.0f > env.MoverVy())) return false;
  const float wait = fmax_sse(d.f2a0, d.f294);
  const HeroObj50& h = env.Hero50();
  if ((p.flags474 & 0x40) && !late) {
    float end = d.f278;
    if (!(end > 0.0f)) end = env.ClipDuration();
    const float rate = env.ProcessorRate();
    const float left = rate > 0.0f ? float(fmax_sse(sf(end) - t, sf(0.0f)) / rate) : 1e30f;
    if ((h.fa0 & 1) && !(h.fa8 & 1)) {
      if (left >= p.timeToLand) return false;
      if (!(t > wait)) return false;
    }
    d.f36b = 0;
    return true;
  }
  if (!(wait >= 0.0f && t > wait) && !late && (h.fa0 & 1) && !(h.fa8 & 1)) return false;
  d.f36b = !env.ClipEndsWithin(0.1f);
  return true;
}

bool JumpVf29(const JumpLocal& d, JumpFallEnv& env) {
  Vec3 vel = env.Velocity();
  vel.y = float(sf(0.0f) + (d.f374 ? fmin_sse(d.vy, -4.0f) : d.vy));
  const uint32_t id = env.ClipEntityId();
  FallRequest r = DefaultFallRequest();
  r.anim = d.f36b ? id : 0;
  r.f10 = id;
  r.f58 = d.type;
  r.minStartY = d.startY;
  r.f60 = d.f254;
  r.jumpGravity = d.f250;
  r.f74 = d.f180;
  r.flags98 = (r.flags98 & 0xf9) | (d.f364 & 1) << 1;
  r.flags98 = (r.flags98 & 0xbf) | (d.f373 & 1) << 6;
  r.flags99 = (r.flags99 & 0xfe) | (d.f374 & 1);
  return env.Fall(vel, r);
}

float JumpProcessorRate(const FallProc& p) { return (p.flags474 & 0x40) ? 0.5f : 0.8f; }

void JumpVf30(const FallProc& p, JumpRateEnv& env) {
  const ClipClock& c = env.Clip();
  const float t0 = ClipTime(c);
  bool ok = c.present && !(c.flags & 4) && p.type != 0xb && env.LayerTime() > p.phaseLimit && 0.0f > p.f3d4 &&
            env.LayerTime() >= p.f3d0;
  float span, want;
  if (p.vy > 0.0f) {
    if (!(p.vy > 1e-4f) || !(p.f3b8 > 1e-4f) || !ok) return env.SetRate(1.0f);
    const float apex = p.vy / p.f3b8;
    span = fmax_sse(0.0f > p.f3bc ? apex : p.f3bc - env.TimeInState(), apex);
    want = (p.f3c0 - t0) / span;
  } else {
    if (!ok) return env.SetRate(1.0f);
    if (p.flags474 & 0x40) {
      const float ttl = env.TimeToLand(), lo = env.LandMinRate(), hi = env.LandMaxRate();
      const float end = p.f3c4 > 0.0f ? p.f3c4 : env.LayerDuration();
      const float left = end - env.LayerTime();
      const float fit = ttl > 1e-4f ? left / ttl : hi;
      const float cur = env.LayerRate();
      float r = fmin_sse(fmax_sse(0.01f < ttl ? fit : cur, lo), hi);
      if (!(-1e-4f >= p.f3c8) && r <= fmax_sse(lo, 0.33f)) r = 1.0f;
      return env.SetRate(r);
    }
    if (0.0f >= p.f3bc || env.TimeInState() >= p.f3bc || t0 >= p.f3c0) return env.SetRate(1.0f);
    span = p.f3bc - env.TimeInState();
    want = (p.f3c0 - t0) / span;
  }
  const float cur = env.LayerRate(), lo = env.MinRate(), hi = env.MaxRate();
  env.SetRate(fmin_sse(hi, fmax_sse(0.01f < span ? want : cur, lo)));
}

Vec3 JumpFacingRates(const FallProc& p) {
  const bool swing = p.type == 0x11 || (p.type == 0xb && p.subtype == 0x11);
  if (swing) return {FloatFromBits(0xbf99999a), -33.0f, FloatFromBits(0x40fb53d1)};
  return {FloatFromBits(0xbf970a3d), -18.0f, FloatFromBits(0x41278d36)};
}

Vec3 FallFacingRates(const FallProc& p, float x) {
  if (!p.b4d6) return JumpFacingRates(p);
  const float k = fmax_sse(x, FloatFromBits(0x3dcccccd));
  return {k * FloatFromBits(0xbeb33333), k * -40.0f, k * FloatFromBits(0x3f9c61aa)};
}

Vec3 MeleeAirFacingRates() { return {-10.0f, -50.0f, 1440.0f}; }

float ClipTime(const ClipClock& c) { return c.present ? float(sf(c.duration) * c.phase) : 0.0f; }

float ClipDuration(const ClipClock& c) { return c.present ? c.duration : 0.0f; }

bool ClipEndsWithin(const ClipClock& c, float t) {
  if (c.present && ((c.flags >> 2) & 1)) return false;
  const sf left = sf(ClipDuration(c)) - ClipTime(c);
  return sf(c.present ? c.rate : 1.0f) * t >= left;
}

}  // namespace msm2::state
