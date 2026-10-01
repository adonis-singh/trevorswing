// HeroStateWallCrawlIdleLocal.
#include "msm2/wallcrawl.h"

namespace msm2::wallcrawl {

void IdleActivate(IdleLocal& d, const MoveEnv& e, MoveWorld& w) {
  BaseActivate(d.b, e.tm7ff >> 6 & 1, w);
  w.GraphHold(false);
  d.retry = !e.idleGate;
}

void IdleOnEnter(IdleLocal& d, MoveWorld& w) {
  BaseOnEnter(d.b, w);
  BaseMotion(d.b, w);
}

void IdleOnExit(const ExitArgs& x, MoveWorld& w) {
  BaseOnExit(x, w);
  w.GraphHold(true);
}

void IdleFrame(IdleLocal& d, const Mat4& xform, MoveWorld& w) {
  w.AimUpdate();
  const float yaw = w.AimYaw();
  const float pitch = w.AimPitch();
  w.MessageField(0x3cb31d7d, &yaw, 4);
  w.MessageField(0x3ecc7218, &pitch, 4);
  w.SendMessage();
  w.GraphHold(true);
  w.GraphUpdate();
  w.GraphHold(false);
  CameraFade(d.b, xform, w);
}

}  // namespace msm2::wallcrawl
