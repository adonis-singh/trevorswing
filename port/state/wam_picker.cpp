// WAM::WAMGraphAttackPicker's words (msm2/wam_picker.h).
#include "msm2/wam_picker.h"

namespace msm2::state {

bool WamPickerActive(const WamPicker& p) { return p.move != 0; }

const float* WamPickerLockOn(const WamPicker& p) { return p.lockTarget != 0 ? &p.lockTime : nullptr; }

void WamPickerWindow(WamPicker& p, const TransitionWindow& w, bool follow) {
  p.window = w;
  if (p.lockFollow || follow) p.lockTime = w.start[1];
}

}  // namespace msm2::state
