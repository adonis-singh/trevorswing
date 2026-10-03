#include "input.h"

#include <cmath>

#include "gta_controls.h"
#include "natives.h"

namespace msm2host {

PadInject g_inject;

namespace {

constexpr int kPlayer = 0, kFrontend = 2;

struct ButtonAction {
    uint32_t bit;
    int action;
};
constexpr ButtonAction kButtons[] = {
    {Pad::A, 201}, {Pad::B, 202}, {Pad::X, 203}, {Pad::Y, 204}, {Pad::LB, 205}, {Pad::RB, 206},
    {Pad::LS, 209}, {Pad::RS, 210}, {Pad::Up, 172}, {Pad::Down, 173}, {Pad::Left, 174}, {Pad::Right, 175},
    {Pad::Start, 199}, {Pad::Back, 217},
};

// GTA reports axes as (|raw| - 0.25) / 0.75 with a 0.25 dead zone (measured, gta/harness/padsweep.py); this
// undoes it so the port gets raw device values. Raw values inside the dead zone read as 0.
constexpr float kGtaDeadZone = 0.25f;

float axis(int group, int action) {
    float v = PAD::GET_DISABLED_CONTROL_NORMAL(group, action);
    if (v == 0.0f) return 0.0f;
    return std::copysign(kGtaDeadZone + (1.0f - kGtaDeadZone) * std::fabs(v), v);
}

}  // namespace

Pad readPad() {
    Pad p;
    const bool vehicle = PED::IS_PED_IN_ANY_VEHICLE(PLAYER::PLAYER_PED_ID(), false);
    // Read the same active control context that gtaControls injects; foot attack is zero while driving.
    p.lx = axis(kPlayer, vehicle ? 59 : 30);
    p.ly = -axis(kPlayer, vehicle ? 60 : 31);
    p.rx = axis(kPlayer, 1);
    p.ry = -axis(kPlayer, 2);
    p.rt = axis(kPlayer, vehicle ? 71 : kInputAttack);
    p.lt = axis(kPlayer, vehicle ? 72 : kInputAim);
    for (const ButtonAction& b : kButtons)
        if (PAD::IS_DISABLED_CONTROL_PRESSED(kFrontend, b.action)) p.buttons |= b.bit;
    return p;
}

void applyInjection() {
    if (!g_inject.active) return;
    const Pad& p = g_inject.pad;
    const GtaControls c = gtaControls(p, PED::IS_PED_IN_ANY_VEHICLE(PLAYER::PLAYER_PED_ID(), false));
    for (int i = 0; i < c.n; ++i) PAD::SET_CONTROL_VALUE_NEXT_FRAME(kPlayer, c.v[i].action, c.v[i].value);
    for (const ButtonAction& b : kButtons)
        PAD::SET_CONTROL_VALUE_NEXT_FRAME(kFrontend, b.action, (p.buttons & b.bit) ? 1.0f : 0.0f);
}

}  // namespace msm2host
