// Installed XINPUT1_4 ordinal2/3 ABI; SDK xinput.h and Wine wrapper exports2080/2210.
#pragma once
#include <cstddef>
#include <cstdint>

namespace tse {
struct NativeXInputGamepad {
    uint16_t buttons{};
    uint8_t leftTrigger{}, rightTrigger{};
    int16_t leftX{}, leftY{}, rightX{}, rightY{};
};
struct NativeXInputState {
    uint32_t packet{};
    NativeXInputGamepad gamepad{};
};
struct NativeXInputVibration { uint16_t leftMotor{}, rightMotor{}; };
static_assert(sizeof(NativeXInputGamepad)==12 && sizeof(NativeXInputState)==16);
static_assert(offsetof(NativeXInputState,gamepad)==4 && offsetof(NativeXInputGamepad,leftX)==4);
static_assert(sizeof(NativeXInputVibration)==4 && offsetof(NativeXInputVibration,rightMotor)==2);

struct NativeXInputSnapshot {
    // Handle presence drives SetState; packet0 marks an absent cached input state for GetState.
    // inputAllowed is Wine's focus/input-disable event, separate from XInputEnable device polling.
    bool connected{}, inputAllowed{};
    NativeXInputState state{};
    // Actual physical device capability: native1770 does not read vibration input when absent.
    bool rumbleCapable{};
};
// Runtime owner supplies the actual SDL device's current raw state and packet revision.
// Querying this snapshot must not pump another input frame or advance control/task history.
// Keep the device/service alive through all native callbacks. Vibration retains the requested
// speeds and applies the actual device's capability/polling gates before motor submission.
struct NativeXInputServices {
    virtual ~NativeXInputServices()=default;
    virtual NativeXInputSnapshot snapshot(uint32_t user)=0;
    virtual void rumble(uint32_t user,const NativeXInputVibration& vibration)=0;
    // XInputEnable's separate device polling lifecycle; suspend is idempotent, resume reports
    // actual device-read readiness, and failed resume releases the device and cached state.
    virtual void suspend(uint32_t user)=0;
    virtual bool resume(uint32_t user)=0;
    virtual void disconnect(uint32_t user)=0;
};
constexpr uint32_t kXInputSuccess=0, kXInputBadArguments=160, kXInputDisconnected=1167;
// Pointers are the guest's actual output/input allocation. Valid Get always writes16 cached bytes;
// focus suppression zeroes the whole successful output. Invalid arguments leave output unchanged.
// Connected, input-allowed, rumble-capable Set requires a readable4-byte input.
uint32_t nativeXInputGetState(NativeXInputServices& services,uint32_t user,void* output);
uint32_t nativeXInputSetState(NativeXInputServices& services,uint32_t user,const void* input);
// Installed ordinal5/1990; any nonzero native BOOL enables. Re-reads live device presence in order.
void nativeXInputEnable(NativeXInputServices& services,int32_t enable);
// Wine winebus SDL gamepad descriptor: signed16 sticks, unsigned0..32767 triggers.
// Use the already sampled raw axes, before the MSM2 float/sign conversion; no input polling here.
int16_t nativeXInputSDLStickY(int16_t raw);
uint8_t nativeXInputSDLTrigger(int16_t raw);
} // namespace tse
