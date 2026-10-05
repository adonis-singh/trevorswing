// End to end through the gamepad boundary (docs/re/input.md, engine/include/tse/native_xinput.h): every pad state the
// shipped game read in the recordings (in_xpad 0x3221970: raw trigger bytes and stick shorts) is made on an SDL
// virtual gamepad, read by tse::LivePad (the Game's SDL gamepad) and returned by nativeXInputGetState (what the
// program's XInputGetState answers); the exe's own XInputStick/XInputTrigger 0x3221970 (Spider-Man2.exe mapped at
// 0x140000000) then converts those XINPUT_STATE values with the recorded device settings, and its floats and
// return must equal the recorded ones bit for bit.
//
// The SDL axis value for each recorded XInput value comes from sweeping every virtual axis value through the same
// LivePad + nativeXInputGetState path once per axis; a recorded value no SDL value produces fails the test.
//
//   input_pad_boundary <recordings dir> <test set file>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_joystick.h>
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#include "live_pad.h"
#include "pe.h"
#include "recording.h"
#include "tse/native_xinput.h"

#define MSABI __attribute__((ms_abi))

namespace {

[[noreturn]] void die(const std::string& what) {
  std::fprintf(stderr, "input_pad_boundary: %s\n", what.c_str());
  std::exit(1);
}

pe::Image g_exe;
using F_xpad = MSABI bool (*)(void*, int32_t, int16_t, int16_t);

alignas(16) uint8_t g_teb[0x2000];
float Float(const uint8_t* p, size_t at) {
  float v;
  std::memcpy(&v, p + at, 4);
  return v;
}

// The XInput value each SDL virtual axis value becomes, per axis, and back.
struct Axis {
  SDL_GamepadAxis axis;
  int32_t (*field)(const tse::NativeXInputState&);
  std::map<int32_t, int16_t> sdlFor;  // XInput value -> the first virtual value producing it
};

tse::NativeXInputState Read(tse::LivePad& live) {
  live.read();
  tse::NativeXInputState s;
  if (tse::nativeXInputGetState(live, 0, &s) != tse::kXInputSuccess) die("XInputGetState failed on a connected pad");
  return s;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  tse::LivePad live;
  live.inputAllowed(true);
  SDL_VirtualJoystickDesc d;
  SDL_INIT_INTERFACE(&d);
  d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
  d.naxes = SDL_GAMEPAD_AXIS_COUNT;
  d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  d.name = "input_pad_boundary";
  SDL_Joystick* j = SDL_OpenJoystick(SDL_AttachVirtualJoystick(&d));
  if (!j) die("no SDL virtual gamepad");
  SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
  SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
  Read(live);

  std::array<Axis, 6> axes{{
      {SDL_GAMEPAD_AXIS_LEFT_TRIGGER, [](const tse::NativeXInputState& s) { return int32_t(s.gamepad.leftTrigger); }, {}},
      {SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, [](const tse::NativeXInputState& s) { return int32_t(s.gamepad.rightTrigger); }, {}},
      {SDL_GAMEPAD_AXIS_LEFTX, [](const tse::NativeXInputState& s) { return int32_t(s.gamepad.leftX); }, {}},
      {SDL_GAMEPAD_AXIS_LEFTY, [](const tse::NativeXInputState& s) { return int32_t(s.gamepad.leftY); }, {}},
      {SDL_GAMEPAD_AXIS_RIGHTX, [](const tse::NativeXInputState& s) { return int32_t(s.gamepad.rightX); }, {}},
      {SDL_GAMEPAD_AXIS_RIGHTY, [](const tse::NativeXInputState& s) { return int32_t(s.gamepad.rightY); }, {}},
  }};
  for (Axis& a : axes) {
    for (int32_t v = -32768; v <= 32767; ++v) {
      SDL_SetJoystickVirtualAxis(j, a.axis, int16_t(v));
      a.sdlFor.emplace(a.field(Read(live)), int16_t(v));
    }
    const bool trigger = a.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || a.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
    SDL_SetJoystickVirtualAxis(j, a.axis, trigger ? -32768 : 0);
  }
  std::printf("SDL -> XInput: %zu trigger and %zu / %zu stick values reachable\n", axes[0].sdlFor.size(),
              axes[2].sdlFor.size(), axes[3].sdlFor.size());

  std::string home = std::getenv("HOME");
  g_exe = pe::map(home + "/Games/MSM2/Spider-Man2.exe");
  pe::bind_imports(g_exe, [](const std::string&, const std::string&) -> uint64_t { return 0; });
  _mm_setcsr(_mm_getcsr() | 0x8040);
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) die("arch_prctl");
  const auto xpad = (F_xpad)(g_exe.base + 0x3221970);

  uint64_t sessions = 0, calls = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("in_xpad")) continue;
    ts::Checker chk{"input_pad_boundary " + dir};
    for (auto& c : rec.calls("in_xpad")) {
      auto& r = c.pre_regs();
      const int idx = int(r.rdx);
      // the recorded pad values on the virtual gamepad
      auto put = [&](Axis& a, int32_t value) {
        auto it = a.sdlFor.find(value);
        if (it == a.sdlFor.end()) die(dir + " frame " + std::to_string(c.frame) + ": XInput value " + std::to_string(value) +
                                      " that no SDL axis value produces");
        SDL_SetJoystickVirtualAxis(j, a.axis, it->second);
      };
      if (idx < 2) {
        if (r.r8 > 255) die("trigger value above a byte");
        put(axes[idx], int32_t(r.r8));
      } else {
        put(axes[2 + 2 * (idx - 2)], int16_t(r.r8));
        put(axes[3 + 2 * (idx - 2)], int16_t(r.r9));
      }
      const tse::NativeXInputState s = Read(live);
      int16_t a0, a1 = 0;
      if (idx < 2) {
        a0 = int16_t(idx ? s.gamepad.rightTrigger : s.gamepad.leftTrigger);
        chk.eq_u32(uint32_t(a0), uint32_t(r.r8), "XInputGetState trigger", c.frame);
      } else {
        a0 = idx == 2 ? s.gamepad.leftX : s.gamepad.rightX;
        a1 = idx == 2 ? s.gamepad.leftY : s.gamepad.rightY;
        chk.eq_u32(uint32_t(uint16_t(a0)), uint32_t(uint16_t(r.r8)), "XInputGetState stick x", c.frame);
        chk.eq_u32(uint32_t(uint16_t(a1)), uint32_t(uint16_t(r.r9)), "XInputGetState stick y", c.frame);
      }
      // the exe's conversion of what the boundary returned, with the recorded device settings
      alignas(16) uint8_t dev[0x200] = {};
      auto dz = c.pre_dump("dz");
      std::memcpy(dev + 0xd8, dz.data(), std::min<size_t>(dz.size(), 0x200 - 0xd8));
      const bool moved = xpad(dev, idx, a0, a1);
      auto val = c.post_dump("val");
      if (idx < 2) {
        chk.eq_f32(Float(dev + 0xb8, 4 * idx), ts::at<float>(val, 4 * idx), "trigger value", c.frame);
      } else {
        const int side = idx - 2;
        chk.eq_f32(Float(dev + 0xb8, 8 + 8 * side), ts::at<float>(val, 8 + 8 * side), "stick x", c.frame);
        chk.eq_f32(Float(dev + 0xb8, 12 + 8 * side), ts::at<float>(val, 12 + 8 * side), "stick y", c.frame);
      }
      chk.eq_u32(moved, uint32_t(c.post_regs().rax & 0xff), "moved", c.frame);
      ++calls;
    }
    ++sessions;
    if (chk.report()) return 1;
  }
  if (!calls) die("no in_xpad calls in the test set");
  std::printf("input_pad_boundary: %llu sessions, %llu recorded pad reads through SDL -> LivePad -> XInputGetState -> "
              "0x3221970: pass\n", (unsigned long long)sessions, (unsigned long long)calls);
  return 0;
}
