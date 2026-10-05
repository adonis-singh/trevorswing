#include "msm2/state_run_request.h"

namespace msm2::state {

RunEnterData MakeRunEnterData() {
  RunEnterData d{};
  d.startClip = d.clip2a8 = 0xccf0abb4;
  d.turnClip = 0x6c5e4010;
  d.forcedGait = -1;
  d.gaitIndex = -1;
  return d;
}

bool TransitionRun(const TransitionRunArgs& a, const TransitionManager& tm, float stickMin, TransitionRunEnv& env) {
  if (tm.f7c0 >> 4 & 1) return false;
  if (env.MoverHeld()) return false;
  int32_t mode = a.mode;
  int32_t stopAnim = 0;
  if (const int32_t* t = env.StopTarget()) {
    stopAnim = *t;
    if (stopAnim) mode = 1;
  }
  const bool stick = !(sf(stickMin) >= sf(tm.f7d4)) && env.StickGate(TmGet<Vec3>(tm, 0x760));
  if (!stick && !a.force) return false;
  RunEnterData d = MakeRunEnterData();
  uint16_t f = 0;
  if (mode == 2 && env.HasGraph() && env.GraphTag(0x6341694) == 0xdbbbceafu) mode = 3;
  if (mode > 1) f |= 1;
  if (mode == 4) f |= 0x10;
  else if (mode == 5) f |= 0x20;
  else if (mode == 6) f |= 0x80;
  else if (mode == 3) f |= 4;
  else if (mode == 0) f |= 0x100;
  if (a.a4) f |= 0x40;
  d.startClip = a.startClip;
  d.clip2a8 = a.clip2a8;
  d.turnClip = a.turnClip;
  if (a.a5) f |= 2;
  d.timer = a.timer;
  if (a.a10) f |= 8;
  d.idleAnim = uint32_t(stopAnim);
  if (a.force) {
    d.forcedTime = a.timer;  // 0x1302190
    d.forcedGait = int8_t(a.forcedGait);
    d.forcedSprint = a.forcedSprint;
  }
  if (sf(a.timer) > sf(0.0f)) d.dir = env.ForcedDir();
  d.flags = f;
  return env.Request(d);
}

}  // namespace msm2::state
