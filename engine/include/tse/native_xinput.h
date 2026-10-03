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
    bool connected{}, enabled{};
    NativeXInputState state{};
};
// Runtime owner supplies the actual SDL device's current raw state and packet revision.
// Querying this snapshot must not pump another input frame or advance control/task history.
// Keep the device/service alive through all native callbacks; rumble must reach its real motors.
struct NativeXInputServices {
    virtual ~NativeXInputServices()=default;
    virtual NativeXInputSnapshot snapshot(uint32_t user)=0;
    virtual void rumble(uint32_t user,const NativeXInputVibration& vibration)=0;
};
constexpr uint32_t kXInputSuccess=0, kXInputBadArguments=160, kXInputDisconnected=1167;
// Pointers are the guest's actual output/input allocation. A successful Get writes16 bytes;
// failure leaves them unchanged. Connected, enabled Set requires a readable4-byte input.
uint32_t nativeXInputGetState(NativeXInputServices& services,uint32_t user,void* output);
uint32_t nativeXInputSetState(NativeXInputServices& services,uint32_t user,const void* input);
} // namespace tse
