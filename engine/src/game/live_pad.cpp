#include "live_pad.h"

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>

namespace tse {

namespace {

using msm2host::Pad;

float stick(Sint16 v) { return std::max(-1.0f, static_cast<float>(v) / 32767.0f); }
struct JoystickLock {
    JoystickLock() { SDL_LockJoysticks(); }
    ~JoystickLock() { SDL_UnlockJoysticks(); }
};

}  // namespace

LivePad::LivePad() {
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) throw std::runtime_error(std::string("SDL gamepad: ") + SDL_GetError());
    if (!SDL_AddEventWatch(reportEvent, this)) {
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
        throw std::runtime_error(std::string("SDL gamepad report watch: ") + SDL_GetError());
    }
}

LivePad::~LivePad() {
    SDL_RemoveEventWatch(reportEvent, this);
    closeDevice();
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

Pad LivePad::read() {
    const std::lock_guard lock(mutex_);
    const JoystickLock joystickLock;
    SDL_UpdateGamepads();
    if (pad_ && !SDL_GamepadConnected(pad_)) closeDevice();
    bool connectedThisRead = false;
    if (!pad_) {
        int n = 0;
        SDL_JoystickID* ids = SDL_GetGamepads(&n);
        if (n > 0) {
            reports_ = 0;
            device_ = ids[0];
            polling_ = true;
            pad_ = SDL_OpenGamepad(ids[0]);
        }
        SDL_free(ids);
        if (!pad_) { device_ = 0; return {}; }
        native_.connected = true;
        native_.rumbleCapable = SDL_GetBooleanProperty(SDL_GetGamepadProperties(pad_),
                                                      SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false);
        native_.state = {};
        native_.state.packet = 1;
        connectedThisRead = true;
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
    std::array<Sint16, SDL_GAMEPAD_AXIS_COUNT> axes;
    for (size_t axis = 0; axis < axes.size(); ++axis)
        axes[axis] = SDL_GetGamepadAxis(pad_, static_cast<SDL_GamepadAxis>(axis));
    p.lt = static_cast<float>(axes[SDL_GAMEPAD_AXIS_LEFT_TRIGGER]) / 32767.0f;
    p.rt = static_cast<float>(axes[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER]) / 32767.0f;
    p.lx = stick(axes[SDL_GAMEPAD_AXIS_LEFTX]);
    p.ly = -stick(axes[SDL_GAMEPAD_AXIS_LEFTY]);
    p.rx = stick(axes[SDL_GAMEPAD_AXIS_RIGHTX]);
    p.ry = -stick(axes[SDL_GAMEPAD_AXIS_RIGHTY]);
    sampled_ = {static_cast<uint16_t>(p.buttons),
                nativeXInputSDLTrigger(axes[SDL_GAMEPAD_AXIS_LEFT_TRIGGER]),
                nativeXInputSDLTrigger(axes[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER]),
                axes[SDL_GAMEPAD_AXIS_LEFTX], nativeXInputSDLStickY(axes[SDL_GAMEPAD_AXIS_LEFTY]),
                axes[SDL_GAMEPAD_AXIS_RIGHTX], nativeXInputSDLStickY(axes[SDL_GAMEPAD_AXIS_RIGHTY])};
    if (SDL_GetGamepadButton(pad_, SDL_GAMEPAD_BUTTON_GUIDE)) sampled_.buttons |= 0x0400;
    // SDL may have cached held input before this device opened, with no new completion event.
    // Transfer that actual initial SDK sample once; Wine's neutral-open/first-HID-report timing is unavailable.
    if (connectedThisRead) native_.state.gamepad = sampled_;
    if (polling_) publishSample();
    return p;
}

void LivePad::publishSample() {
    // Actual SDL completed-update events; snapshots and display/input-loop ticks never manufacture reports.
    // SDL coalesces hardware reports and suppresses unchanged controls; HID-report parity remains unavailable.
    const uint64_t count = reports_.exchange(0);
    if (count) {
        native_.state.packet = uint32_t((uint64_t(native_.state.packet) - 1 + count) % SDL_MAX_UINT32 + 1);
        native_.state.gamepad = sampled_;
    }
}

bool SDLCALL LivePad::reportEvent(void* owner, SDL_Event* event) {
    auto& live = *static_cast<LivePad*>(owner);
    if (event->type == SDL_EVENT_GAMEPAD_UPDATE_COMPLETE && event->gdevice.which == live.device_ && live.polling_)
        ++live.reports_;
    return true;
}

void LivePad::inputAllowed(bool allowed) {
    const std::lock_guard lock(mutex_);
    native_.inputAllowed = allowed;
}

NativeXInputSnapshot LivePad::snapshot(uint32_t user) {
    const std::lock_guard lock(mutex_);
    return user == 0 ? native_ : NativeXInputSnapshot{};
}

void LivePad::motors(const NativeXInputVibration& vibration) {
    if (!native_.rumbleCapable) return;
    // XInput has no duration; use SDL's maximum effect lifetime, cancelled by native zero/suspend/close.
    if (!SDL_RumbleGamepad(pad_, vibration.leftMotor, vibration.rightMotor, SDL_MAX_UINT32))
        throw std::runtime_error(std::string("SDL gamepad rumble: ") + SDL_GetError());
}

void LivePad::rumble(uint32_t user, const NativeXInputVibration& vibration) {
    const std::lock_guard lock(mutex_);
    if (user != 0 || !pad_) throw std::runtime_error("native rumble has no SDL device");
    requested_ = vibration;
    if (polling_) motors(vibration);
}

void LivePad::suspend(uint32_t user) {
    const std::lock_guard lock(mutex_);
    if (user != 0 || !pad_ || !polling_) return;
    // Installed Wine2d80: clear requested motors while still active, then stop polling; cached input survives.
    requested_ = {};
    motors(requested_);
    polling_ = false;
    reports_ = 0;  // Cancel pending SDK completions with the suspended native read.
}

bool LivePad::resume(uint32_t user) {
    const std::lock_guard lock(mutex_);
    if (user != 0 || !pad_ || !SDL_GamepadConnected(pad_)) return false;
    if (!polling_) {
        // Wine2e10 calls the motor helper while inactive, so no pending vibration is submitted on resume.
        polling_ = true;
    }
    return true;
}

void LivePad::closeDevice() {
    device_ = 0;
    reports_ = 0;
    if (pad_) {
        if (SDL_GamepadConnected(pad_) && polling_ && (requested_.leftMotor || requested_.rightMotor)) motors({});
        SDL_CloseGamepad(pad_);
        pad_ = nullptr;
    }
    native_.connected = false;
    native_.rumbleCapable = false;
    native_.state = {};
    sampled_ = {};
    requested_ = {};
}

void LivePad::disconnect(uint32_t user) {
    const std::lock_guard lock(mutex_);
    if (user == 0) closeDevice();
}

}  // namespace tse
