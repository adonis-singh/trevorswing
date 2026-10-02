// WallCrawlTracker reset vf0 0xf5cf40 and frame 0xf5cff0.
#include "msm2/wallcrawl_tracker.h"

#include "util.h"

namespace msm2::wallcrawl {

using namespace util;

void TrackerReset(CrawlTracker& t) {
  t.flags = 2;
  t.ang = t.mag = t.held = t.ref = 0.0f;
}

void TrackerFrame(CrawlTracker& t, float dt) {
  if (t.flags & 2) return;
  if (Eq0(t.held)) {
    t.held = float(sf(t.held) + dt);
    t.ref = t.ang;
    return;
  }
  if (Abs(WrapPi(float(sf(t.ang) - t.ref))) > F(0x3e32b8c2) || F(0x3e800000) > t.mag) {  // .rdata 0x5383988 (10 deg)
    t.held = t.ref = 0.0f;
    return;
  }
  t.held = float(sf(t.held) + dt);
}

}  // namespace msm2::wallcrawl
