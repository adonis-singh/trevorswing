// SwingPointHunter attach point read by TransitionSwing (0xf47550 -> 0xf475b0).
#pragma once
#include "msm2/attach.h"

namespace msm2::attach {

struct AttachPoint {
  Vec3 point;    // line end: selected point pushed toward the hero plus lift (-> swing data +0x2c)
  Vec3 pivot;    // selected anchor when anchorMode, else the raw selected point (-> swing data +0x38)
  Vec3 normal;   // selected normal, replaced by the ideal perpendicular on near-horizontal faces
  uint32_t volId;
};

// 0xf475b0(hunter, H, &point, &pivot, &normal, &volId); H is the hero actor position (0xf47550 passes
// Driver_ActorPosition). Runs SelectBest first when line tests are pending. The outputs are written whenever
// a point is selected; the result is false without one or when the selected record is rejected.
bool get_attach_point(Hunter& h, const Vec3& H, const LineTestService& lines, AttachPoint* out);

}  // namespace msm2::attach
