// WAM::WAMGraphAttackPicker ([cache+0x208], vtable from 0xfc4d70; constructor 0xfc6590): the words the melee
// driver's CheckTransitions 0x1249e80 and the anim transition windows 0x11a0420 / 0x119fb80 read and write. The picker
// starts a move at 0xfca200 (its +0x68 and +0x6c become the move); the lock-on entry +0x2f8 is set by 0xfc6630 and
// 0xfca200's 0xfc5e30, cleared by 0xfc5da0 and 0xfca200.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/transition_window.h"

namespace msm2::state {

struct WamPicker {
  uint8_t pad0[0x68];
  uint32_t move;             // +0x68 the current move handle (0xfbe2c0), 0 from the constructor
  uint8_t pad6c[0xb8 - 0x6c];
  TransitionWindow window;   // +0xb8 the melee window 0xfcabf0 copies in
  uint8_t padE8[0x2f8 - 0xe8];
  uint32_t lockTarget;       // +0x2f8 the lock-on entry: its target (0 none)
  uint8_t pad2fc[8];
  float lockTime;            // +0x304 the entry's time (0xfc8c30's result points here, +0xc into the entry)
  uint8_t lockFollow;        // +0x308 the entry follows the window's start[1]
  uint8_t pad309[0x340 - 0x309];
};
static_assert(offsetof(WamPicker, move) == 0x68 && offsetof(WamPicker, window) == 0xb8 &&
              offsetof(WamPicker, lockTarget) == 0x2f8 && offsetof(WamPicker, lockTime) == 0x304 &&
              offsetof(WamPicker, lockFollow) == 0x308);

// 0xfc9d20: a move is current.
bool WamPickerActive(const WamPicker& p);
// 0xfc8c30: the lock-on entry's time (+0x304 through the entry +0x2f8 + 0xc), null without a lock-on target.
const float* WamPickerLockOn(const WamPicker& p);
// 0xfcabf0(p, w, follow): the window copied in; with +0x308 or follow the entry's time becomes start[1].
void WamPickerWindow(WamPicker& p, const TransitionWindow& w, bool follow);

}  // namespace msm2::state
