#include "input.h"

#include <cstdint>
#include <cstring>
#include <windows.h>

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
// The phone's own select and cancel (INPUT_CELLPHONE_SELECT 176, _CANCEL 177), bound to A and B on a pad: injected
// with the buttons above so a test pad works the phone as a real one does.
constexpr ButtonAction kPhoneButtons[] = {{Pad::A, 176}, {Pad::B, 177}};

// The player's CControl (.data 0x3d7ec30, docs/re-gta/vehicles.md) holds one 0x48-byte rage::ioValue per input id
// from +0x9fe0, value +0x00 and scale +0x04 (docs/re-gta/locomotion.md, port-gta/include/gta/input.h). Its
// GET_*_CONTROL_NORMAL natives are ioValue::GetNorm 0x6d7ee0 with a 0.25 dead zone on each axis, which zeroes every
// axis under a quarter deflection (a light steer while pulling back reads 0) where MSM2 has one radial dead zone on
// the raw stick (docs/re/input.md). The host reads value * scale, before any dead zone: the pad's 8-bit axis (ioPad
// 0x6d9858 keeps XInput's high byte) or the value SET_CONTROL_VALUE_NEXT_FRAME injected.
constexpr uintptr_t kPlayerControl = 0x3d7ec30, kIoValues = 0x9fe0, kIoValueSize = 0x48;

float axis(int action) {
    static const uintptr_t control = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr)) + kPlayerControl;
    float v[2];
    std::memcpy(v, reinterpret_cast<const void*>(control + kIoValues + action * kIoValueSize), sizeof v);
    return v[0] * v[1];
}

}  // namespace

Pad readPad() {
    Pad p;
    const bool vehicle = PED::IS_PED_IN_ANY_VEHICLE(PLAYER::PLAYER_PED_ID(), false);
    // Read the same active control context that gtaControls injects; foot attack is zero while driving.
    p.lx = axis(vehicle ? 59 : 30);
    p.ly = -axis(vehicle ? 60 : 31);
    p.rx = axis(1);
    p.ry = -axis(2);
    p.rt = axis(vehicle ? 71 : kInputAttack);
    p.lt = axis(vehicle ? 72 : kInputAim);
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
    for (const ButtonAction& b : kPhoneButtons)
        PAD::SET_CONTROL_VALUE_NEXT_FRAME(kFrontend, b.action, (p.buttons & b.bit) ? 1.0f : 0.0f);
}

}  // namespace msm2host
