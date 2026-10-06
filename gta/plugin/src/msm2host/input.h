// MSM2 pad from GTA's control system: the axes are the player's control values before GTA's dead zone (input.cpp),
// the buttons are read with the *_DISABLED_* natives so they are available while the host disables GTA's own use of
// the same actions.
//
// Mapping (GTA control action ids from the game's control list):
//   sticks   left = INPUT_MOVE_LR/UD (30/31), right = INPUT_LOOK_LR/UD (1/2); GTA's UD is +down, negated here
//   RT       INPUT_ATTACK (24): the swing trigger. On foot and not aiming, the host disables 24 and the melee
//            attacks so GTA does not punch or hip-fire with it; while aiming (INPUT_AIM held) RT stays GTA's.
//   LT       INPUT_AIM (25)
//   buttons  frontend actions, which are bound to the physical pad buttons: A 201, B 202, X 203, Y 204,
//            LB 205, RB 206, LS 209, RS 210, dpad 172-175, Start 199, Back 217 (keyboard: GTA's frontend keys)
#pragma once
#include "traversal.h"

namespace msm2host {

inline constexpr int kInputJump = 22;
inline constexpr int kInputAttack = 24;
inline constexpr int kInputAim = 25;

Pad readPad();

// Test injection from the control channel: the pad's GTA control values (gtaControls, on foot or in a vehicle) and
// its frontend buttons fed to SET_CONTROL_VALUE_NEXT_FRAME every frame, so they travel through GTA's control system
// and are read back by readPad() like a real pad.
struct PadInject {
    bool active = false;
    Pad pad;
};
extern PadInject g_inject;
void applyInjection();

}  // namespace msm2host
