// OnExit 0x1422f60 with its base 0x1414280.
#include "msm2/wallrun.h"

namespace msm2::wallrun {

void OnExit(const WallRunMove& d, bool has_next, WallRunExitCalls& x) {
  x.BaseExit();
  x.AbilityUnlock();
  x.Cache2d8Exit();
  x.ClearD8870();
  if (d.mover_f18) x.MoverSetFlag(0x40000);
  x.MoverClearFlag(1);
  x.ManagerExit(4.0f);
  x.AbilityUnlock();
  x.CameraExit();
  if (d.f300) x.CameraClearE64();
  if (sf(d.exit_blend) > sf(0.0001f)) x.TrackerJumpBlend(d.exit_blend);
  if (d.jump_exit) x.TrackerJumpExit();
  if (d.exit_contact && has_next) x.ExitSound();
}

}  // namespace msm2::wallrun
