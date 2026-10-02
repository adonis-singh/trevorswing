#include "live_pad.h"

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <stdexcept>
#include <string>

namespace tse {

namespace {

using msm2host::Pad;

float stick(Sint16 v) { return std::max(-1.0f, static_cast<float>(v) / 32767.0f); }

}  // namespace

LivePad::LivePad() {
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) throw std::runtime_error(std::string("SDL gamepad: ") + SDL_GetError());
}

LivePad::~LivePad() {
    if (pad_) SDL_CloseGamepad(pad_);
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

Pad LivePad::read() {
    SDL_UpdateGamepads();
    if (pad_ && !SDL_GamepadConnected(pad_)) SDL_CloseGamepad(pad_), pad_ = nullptr;
    if (!pad_) {
        int n = 0;
        SDL_JoystickID* ids = SDL_GetGamepads(&n);
        if (n > 0) pad_ = SDL_OpenGamepad(ids[0]);
        SDL_free(ids);
        if (!pad_) return {};
    }
    static const std::pair<SDL_GamepadButton, uint32_t> buttons[] = {
        {SDL_GAMEPAD_BUTTON_DPAD_UP, Pad::Up},        {SDL_GAMEPAD_BUTTON_DPAD_DOWN, Pad::Down},
        {SDL_GAMEPAD_BUTTON_DPAD_LEFT, Pad::Left},    {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, Pad::Right},
        {SDL_GAMEPAD_BUTTON_START, Pad::Start},       {SDL_GAMEPAD_BUTTON_BACK, Pad::Back},
        {SDL_GAMEPAD_BUTTON_LEFT_STICK, Pad::LS},     {SDL_GAMEPAD_BUTTON_RIGHT_STICK, Pad::RS},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, Pad::LB},  {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, Pad::RB},
        {SDL_GAMEPAD_BUTTON_SOUTH, Pad::A},           {SDL_GAMEPAD_BUTTON_EAST, Pad::B},
        {SDL_GAMEPAD_BUTTON_WEST, Pad::X},            {SDL_GAMEPAD_BUTTON_NORTH, Pad::Y}};
    Pad p;
    for (const auto& [b, bit] : buttons)
        if (SDL_GetGamepadButton(pad_, b)) p.buttons |= bit;
    p.lt = static_cast<float>(SDL_GetGamepadAxis(pad_, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)) / 32767.0f;
    p.rt = static_cast<float>(SDL_GetGamepadAxis(pad_, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) / 32767.0f;
    p.lx = stick(SDL_GetGamepadAxis(pad_, SDL_GAMEPAD_AXIS_LEFTX));
    p.ly = -stick(SDL_GetGamepadAxis(pad_, SDL_GAMEPAD_AXIS_LEFTY));
    p.rx = stick(SDL_GetGamepadAxis(pad_, SDL_GAMEPAD_AXIS_RIGHTX));
    p.ry = -stick(SDL_GetGamepadAxis(pad_, SDL_GAMEPAD_AXIS_RIGHTY));
    return p;
}

}  // namespace tse
