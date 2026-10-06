// WAM::WAMGraphAttackPicker's words (msm2/wam_picker.h).
#include "msm2/wam_picker.h"

namespace msm2::state {

bool WamPickerActive(const WamPicker& p) { return p.move != 0; }

const float* WamPickerLockOn(const WamPicker& p) { return p.lock.move != 0 ? &p.lock.time : nullptr; }

void WamPickerWindow(WamPicker& p, const TransitionWindow& w, bool follow) {
  p.window = w;
  if (p.lock.follow || follow) p.lock.time = w.start[1];
}

}  // namespace msm2::state
