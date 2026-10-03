// tse::LivePad against an SDL virtual gamepad: every button to its Pad bit, sticks to the pad scripts' sign (up
// positive), triggers 0..1, and a neutral pad once the gamepad is gone.
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_joystick.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "live_pad.h"
#include "boot.h"

namespace {

using msm2host::Pad;

int failures = 0;
int checks = 0;
std::vector<std::pair<uint16_t, uint16_t>> motorWrites;
bool SDLCALL rumble(void*, Uint16 left, Uint16 right) {
    motorWrites.emplace_back(left, right);
    return true;
}

void check(bool ok, const char* what) {
    ++checks;
    if (!ok) std::printf("FAIL %s\n", what), ++failures;
}

uint32_t imported(uint64_t slot, uint32_t user, void* payload) {
    alignas(16) std::byte stack[128]{};
    tse::boot::CallbackRegisters registers{};
    registers.gpr[1] = uint64_t(user) | 0xa5a5a5a500000000ULL;
    registers.gpr[2] = reinterpret_cast<uint64_t>(payload);
    tse::boot::runImportCallback(reinterpret_cast<uint64_t>(stack + 72), slot, registers);
    check(registers.gpr[0] <= UINT32_MAX, "actual boot IAT return zero extends");
    return uint32_t(registers.gpr[0]);
}

}  // namespace

int main() {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    tse::LivePad live;
    tse::boot::setXInputServices(&live);
    live.inputAllowed(true);
    check(live.read().buttons == 0, "no gamepad: neutral");
    tse::NativeXInputState native;
    std::memset(&native, 0xa5, sizeof native);
    check(tse::nativeXInputGetState(live, 0, &native) == tse::kXInputDisconnected && native.packet == 0 &&
          native.gamepad.buttons == 0, "no gamepad: native cache copied on failure");
    check(!live.snapshot(1).connected && !live.snapshot(3).state.packet, "no manufactured device slots");

    SDL_VirtualJoystickDesc d;
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    d.name = "live_pad_test";
    d.Rumble = rumble;
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
    SDL_Joystick* j = SDL_OpenJoystick(id);
    check(j != nullptr, "virtual gamepad");
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
    live.read();
    check(live.snapshot(0).connected && live.snapshot(0).state.packet == 1, "actual connection starts packet");
    check(live.snapshot(0).rumbleCapable, "actual SDL virtual motor capability is exposed");

    const std::pair<SDL_GamepadButton, uint32_t> buttons[] = {
        {SDL_GAMEPAD_BUTTON_SOUTH, Pad::A},       {SDL_GAMEPAD_BUTTON_EAST, Pad::B},
        {SDL_GAMEPAD_BUTTON_WEST, Pad::X},        {SDL_GAMEPAD_BUTTON_NORTH, Pad::Y},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, Pad::LB}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, Pad::RB},
        {SDL_GAMEPAD_BUTTON_DPAD_UP, Pad::Up},    {SDL_GAMEPAD_BUTTON_DPAD_LEFT, Pad::Left},
        {SDL_GAMEPAD_BUTTON_DPAD_DOWN, Pad::Down}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, Pad::Right},
        {SDL_GAMEPAD_BUTTON_START, Pad::Start},   {SDL_GAMEPAD_BUTTON_BACK, Pad::Back},
        {SDL_GAMEPAD_BUTTON_LEFT_STICK, Pad::LS}, {SDL_GAMEPAD_BUTTON_RIGHT_STICK, Pad::RS}};
    for (const auto& [b, bit] : buttons) {
        SDL_SetJoystickVirtualButton(j, b, true);
        check(live.read().buttons == bit, "button bit");
        check(tse::nativeXInputGetState(live, 0, &native) == tse::kXInputSuccess && native.gamepad.buttons == bit,
              "native button bit from same SDL sample");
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
    check(tse::nativeXInputGetState(live, 0, &native) == tse::kXInputSuccess && native.gamepad.leftX == 32767 &&
          native.gamepad.leftY == 32767 && native.gamepad.rightY == -32768 &&
          native.gamepad.rightTrigger == 255 && native.gamepad.leftTrigger == 127,
          "native integer axes and triggers, no float Pad roundtrip");
    const auto rawState = native;
    std::memset(&native, 0xa5, sizeof native);
    check(imported(0x5121f9c, 0, &native) == tse::kXInputSuccess &&
          std::memcmp(&native, &rawState, sizeof native) == 0,
          "actual boot GetState consumes the same SDL cache");
    const auto before = live.snapshot(0).state;
    for (int query = 0; query < 20; ++query) {
        tse::nativeXInputGetState(live, 0, &native);
        check(std::memcmp(&native, &before, sizeof native) == 0, "GetState does not advance packet or input");
    }
    live.read();
    check(live.snapshot(0).state.packet == before.packet, "unchanged real sample does not advance packet");
    SDL_Event report{};
    report.type = SDL_EVENT_GAMEPAD_UPDATE_COMPLETE;
    report.gdevice.which = id;
    check(SDL_PushEvent(&report) && SDL_PushEvent(&report), "controlled identical completed updates use actual SDL event path");
    const auto unchangedPacket = live.snapshot(0).state.packet;
    live.read();
    check(live.snapshot(0).state.packet == unchangedPacket + 2,
          "two actual SDL report events advance packet despite identical state");
    const auto afterReports = live.snapshot(0).state;
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFTX, -12345);
    tse::nativeXInputGetState(live, 0, &native);
    check(std::memcmp(&native, &afterReports, sizeof native) == 0, "query does not pump pending SDL axis change");
    live.read();
    check(live.snapshot(0).state.packet == afterReports.packet + 1 && live.snapshot(0).state.gamepad.leftX == -12345,
          "packet changes only when existing sample observes real input");
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_GUIDE, true);
    live.read();
    check((live.snapshot(0).state.gamepad.buttons & 0x400) != 0, "raw Guide retained in device snapshot");
    tse::nativeXInputGetState(live, 0, &native);
    check((native.gamepad.buttons & 0x400) == 0, "standard native GetState masks Guide");
    const tse::NativeXInputVibration vibration{0x1357, 0x2468};
    check(imported(0x5121fa4, 0, const_cast<tse::NativeXInputVibration*>(&vibration)) == tse::kXInputSuccess,
          "actual boot SetState routes to live SDL provider");
    check(!motorWrites.empty() && motorWrites.back() == std::pair<uint16_t, uint16_t>{0x1357, 0x2468},
          "native requested levels reach actual SDL rumble callback");
    const auto focused = live.snapshot(0).state;
    const auto focusedOutput = native;  // GetState masks Guide; the raw device cache retains it.
    live.inputAllowed(false);
    tse::nativeXInputGetState(live, 0, &native);
    const tse::NativeXInputState zero{};
    check(std::memcmp(&native, &zero, sizeof native) == 0, "focus suppression zeroes whole successful native output");
    const auto motorCount = motorWrites.size();
    tse::nativeXInputSetState(live, 0, &vibration);
    check(motorWrites.size() == motorCount, "focus suppression submits no rumble");
    live.inputAllowed(true);
    tse::nativeXInputGetState(live, 0, &native);
    check(std::memcmp(&native, &focusedOutput, sizeof native) == 0, "focus return preserves actual cached packet");
    check(SDL_PushEvent(&report), "actual SDK event is pending before suspend");
    tse::nativeXInputEnable(live, 0);
    check(motorWrites.back() == std::pair<uint16_t, uint16_t>{0, 0}, "suspend clears actual motors before polling stops");
    const auto suspended = live.snapshot(0).state;
    check(std::memcmp(&suspended, &focused, sizeof focused) == 0, "suspend preserves cached input");
    const tse::NativeXInputVibration pending{0x3579, 0x468a};
    const auto suspendedMotorCount = motorWrites.size();
    tse::nativeXInputSetState(live, 0, &pending);
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFTX, 12345);
    const Pad whileSuspended = live.read();
    check(whileSuspended.lx > 0, "native suspension leaves MSM2 SDL input sampling live");
    check(live.snapshot(0).state.packet == focused.packet && live.snapshot(0).state.gamepad.leftX == -12345,
          "suspended native polling does not publish new SDL input");
    check(motorWrites.size() == suspendedMotorCount, "suspended motor request is cached without IO");
    tse::nativeXInputEnable(live, -1);
    check(live.snapshot(0).state.packet == focused.packet && live.snapshot(0).state.gamepad.leftX == -12345,
          "nonzero native BOOL resumes device without manufacturing an input report");
    live.read();
    check(live.snapshot(0).state.packet == focused.packet,
          "resume does not publish a completion cancelled by suspend");
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFTX, 23456);
    live.read();
    check(live.snapshot(0).state.packet == focused.packet + 1 && live.snapshot(0).state.gamepad.leftX == 23456,
          "next actual resumed report publishes current input");
    check(motorWrites.size() == suspendedMotorCount, "resume does not submit pending motors while inactive");
    tse::nativeXInputSetState(live, 0, &pending);
    check(motorWrites.back() == std::pair<uint16_t, uint16_t>{0x3579, 0x468a}, "next active request reaches actual motors");

    SDL_CloseJoystick(j);
    SDL_DetachVirtualJoystick(id);
    const Pad gone = live.read();
    check(gone.buttons == 0 && gone.rt == 0 && gone.ly == 0, "gamepad gone: neutral");
    check(!live.snapshot(0).connected && live.snapshot(0).state.packet == 0, "actual SDL detach invalidates native slot");
    check(tse::nativeXInputGetState(live, 0, &native) == tse::kXInputDisconnected, "native disconnected result");
    check(tse::nativeXInputSetState(live, 0, &vibration) == tse::kXInputDisconnected, "no motor submission to lost device");

    // A real SDL device without a rumble callback: native1770 returns before reading its vibration input.
    d.Rumble = nullptr;
    const SDL_JoystickID quietId = SDL_AttachVirtualJoystick(&d);
    SDL_Joystick* quiet = SDL_OpenJoystick(quietId);
    check(quiet != nullptr, "actual SDL device without motors");
    SDL_SetJoystickVirtualButton(quiet, SDL_GAMEPAD_BUTTON_SOUTH, true);
    SDL_SetJoystickVirtualAxis(quiet, SDL_GAMEPAD_AXIS_LEFTX, 12345);
    SDL_UpdateGamepads();  // The SDK has held input before the provider opens this device.
    const auto held = live.read();
    check(held.buttons == Pad::A && live.snapshot(0).state.packet == 1 &&
          live.snapshot(0).state.gamepad.buttons == Pad::A && live.snapshot(0).state.gamepad.leftX == 12345,
          "initial actual SDK cache publishes held input at connection revision");
    check(live.snapshot(0).connected && !live.snapshot(0).rumbleCapable,
          "actual absent rumble capability is exposed");
    check(tse::nativeXInputSetState(live, 0, nullptr) == tse::kXInputSuccess,
          "no-rumble native SetState does not read null input");
    SDL_CloseJoystick(quiet);
    SDL_DetachVirtualJoystick(quietId);
    tse::nativeXInputEnable(live, 1);
    check(!live.snapshot(0).connected && live.snapshot(0).state.packet == 0,
          "native failed resume releases actual detached SDL device and cache");
    tse::boot::setXInputServices(nullptr);

    std::printf("live_pad_test: %d checks/%d failures, %zu actual SDL motor writes\n", checks, failures, motorWrites.size());
    return failures ? 1 : 0;
}
