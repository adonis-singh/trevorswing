// GTA's pad layout as GTA control values, native-free so the plugin's injection (SET_CONTROL_VALUE_NEXT_FRAME) and
// tse_game's CControl (.data 0x3d7ec30, docs/re-gta/locomotion.md) get the same values from one pad row.
// Action ids from GTA's control list; its UD axes are +down. On foot: move 30/31, look 1/2, attack 24 (RT), aim 25
// (LT), enter 23 (Y), select weapon 37 (LB, the weapon wheel; the right stick picks its slot through weapon wheel UD 12 /
// LR 13), phone 27 (D-pad up), character wheel 19 (D-pad down). In a vehicle: steer 59, lean 60, look 1/2, throttle 71 (RT), brake 72 (LT), handbrake 76
// (RB), exit 75 (Y). The ground jump (22) is the padscript's (A, msm2host/padscript.cpp).
#pragma once
#include "traversal.h"

namespace msm2host {

struct ControlValue {
    int action;
    float value;
};

struct GtaControls {
    ControlValue v[12];
    int n;
};

inline GtaControls gtaControls(const Pad& p, bool inVehicle) {
    auto button = [&](uint32_t b) { return (p.buttons & b) ? 1.0f : 0.0f; };
    if (inVehicle)
        return {{{59, p.lx}, {60, -p.ly}, {1, p.rx}, {2, -p.ry}, {71, p.rt}, {72, p.lt}, {76, button(Pad::RB)},
                 {75, button(Pad::Y)}},
                8};
    return {{{30, p.lx}, {31, -p.ly}, {1, p.rx}, {2, -p.ry}, {24, p.rt}, {25, p.lt}, {23, button(Pad::Y)},
             {37, button(Pad::LB)}, {27, button(Pad::Up)}, {19, button(Pad::Down)}, {12, -p.ry}, {13, p.rx}},
            12};
}

}  // namespace msm2host
