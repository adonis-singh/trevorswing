// HeroStateWallCrawl OnExit: Move vf13 0x13eadf0 and the base OnExit 0x13dbd60.
#include "msm2/wallcrawl.h"

namespace msm2::wallcrawl {

void BaseOnExit(const ExitArgs& x, BaseWorld& w) {
  w.StateOnExit();
  if (x.next) {
    // WallCrawlBase, WallCrawlEnter, WebYankEnviroCrawl, InteractWallCrawl, ProximityPickup, PlayScriptedAnim
    for (uint32_t ci : {0xb259fe0u, 0xb25a4e0u, 0xb240fb0u, 0xb233850u, 0xb234b10u, 0xb24e450u})
      if (w.NextIsA(ci)) return;
    if (w.NextIsA(0xb251ae0) && x.data24 == 3) return;  // Observe
  }
  w.CameraExit();
  w.ResetLook();
  w.TrackerRelease();
}

void OnExit(const ExitArgs& x, MoveWorld& w) {
  if (x.next != kCornerLocal) w.TrackerStop();
  w.ObjSetup(true);
  BaseOnExit(x, w);
}

}  // namespace msm2::wallcrawl
