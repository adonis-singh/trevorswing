#include "input.h"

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

float axis(int group, int action) { return PAD::GET_DISABLED_CONTROL_NORMAL(group, action); }

}  // namespace

Pad readPad() {
    Pad p;
    p.lx = axis(kPlayer, 30);
    p.ly = -axis(kPlayer, 31);
    p.rx = axis(kPlayer, 1);
    p.ry = -axis(kPlayer, 2);
    p.rt = axis(kPlayer, kInputAttack);
    p.lt = axis(kPlayer, kInputAim);
    for (const ButtonAction& b : kButtons)
        if (PAD::IS_DISABLED_CONTROL_PRESSED(kFrontend, b.action)) p.buttons |= b.bit;
    return p;
}

void applyInjection() {
    if (!g_inject.active) return;
    const Pad& p = g_inject.pad;
    PAD::SET_CONTROL_VALUE_NEXT_FRAME(kPlayer, 30, p.lx);
    PAD::SET_CONTROL_VALUE_NEXT_FRAME(kPlayer, 31, -p.ly);
    PAD::SET_CONTROL_VALUE_NEXT_FRAME(kPlayer, 1, p.rx);
    PAD::SET_CONTROL_VALUE_NEXT_FRAME(kPlayer, 2, -p.ry);
    PAD::SET_CONTROL_VALUE_NEXT_FRAME(kPlayer, kInputAttack, p.rt);
    PAD::SET_CONTROL_VALUE_NEXT_FRAME(kPlayer, kInputAim, p.lt);
    for (const ButtonAction& b : kButtons)
        PAD::SET_CONTROL_VALUE_NEXT_FRAME(kFrontend, b.action, (p.buttons & b.bit) ? 1.0f : 0.0f);
}

}  // namespace msm2host
