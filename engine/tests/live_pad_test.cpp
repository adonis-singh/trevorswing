// tse::LivePad against an SDL virtual gamepad: every button to its Pad bit, sticks to the pad scripts' sign (up
// positive), triggers 0..1, and a neutral pad once the gamepad is gone.
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_joystick.h>

#include <cmath>
#include <cstdio>

#include "live_pad.h"

namespace {

using msm2host::Pad;

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) std::printf("FAIL %s\n", what), ++failures;
}

}  // namespace

int main() {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    tse::LivePad live;
    check(live.read().buttons == 0, "no gamepad: neutral");

    SDL_VirtualJoystickDesc d;
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    d.name = "live_pad_test";
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
    SDL_Joystick* j = SDL_OpenJoystick(id);
    check(j != nullptr, "virtual gamepad");

    const std::pair<SDL_GamepadButton, uint32_t> buttons[] = {
        {SDL_GAMEPAD_BUTTON_SOUTH, Pad::A},       {SDL_GAMEPAD_BUTTON_EAST, Pad::B},
        {SDL_GAMEPAD_BUTTON_WEST, Pad::X},        {SDL_GAMEPAD_BUTTON_NORTH, Pad::Y},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, Pad::LB}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, Pad::RB},
        {SDL_GAMEPAD_BUTTON_DPAD_UP, Pad::Up},    {SDL_GAMEPAD_BUTTON_DPAD_LEFT, Pad::Left},
        {SDL_GAMEPAD_BUTTON_START, Pad::Start},   {SDL_GAMEPAD_BUTTON_RIGHT_STICK, Pad::RS}};
    for (const auto& [b, bit] : buttons) {
        SDL_SetJoystickVirtualButton(j, b, true);
        check(live.read().buttons == bit, "button bit");
        SDL_SetJoystickVirtualButton(j, b, false);
    }

    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFTY, -32768);
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFTX, 32767);
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_RIGHTY, 32767);
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767);
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 0);  // a virtual trigger's -32768..32767 is 0..1
    const Pad p = live.read();
    std::printf("stick up/right, right stick down, RT full, LT half: lx %.3f ly %.3f ry %.3f rt %.3f lt %.3f\n", p.lx, p.ly,
                p.ry, p.rt, p.lt);
    check(p.ly == 1.0f && p.lx == 1.0f && p.ry == -1.0f, "stick signs");
    check(p.rt == 1.0f && std::fabs(p.lt - 0.5f) < 1e-3f, "triggers");

    SDL_CloseJoystick(j);
    SDL_DetachVirtualJoystick(id);
    const Pad gone = live.read();
    check(gone.buttons == 0 && gone.rt == 0 && gone.ly == 0, "gamepad gone: neutral");

    std::printf(failures ? "live_pad_test FAILED\n" : "live_pad_test PASS\n");
    return failures ? 1 : 0;
}
