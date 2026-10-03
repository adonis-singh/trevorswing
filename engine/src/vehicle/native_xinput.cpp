#include "tse/native_xinput.h"
#include <cstring>

namespace tse {
uint32_t nativeXInputGetState(NativeXInputServices& services,uint32_t user,void* output) {
    if(!output || user>=4)return kXInputBadArguments;
    auto device=services.snapshot(user);
    // Wine5ee0 copies the cached state even when packet0 reports a disconnected device.
    if(!device.state.packet) {
        std::memcpy(output,&device.state,sizeof device.state);
        return kXInputDisconnected;
    }
    if(!device.inputAllowed)device.state={};
    // Standard GetState2080 masks Guide; the separate GetStateEx2150 retains it.
    device.state.gamepad.buttons &= uint16_t(~0x0400u);
    std::memcpy(output,&device.state,sizeof device.state);
    return kXInputSuccess;
}
uint32_t nativeXInputSetState(NativeXInputServices& services,uint32_t user,const void* input) {
    if(user>=4)return kXInputBadArguments;
    const auto device=services.snapshot(user);
    if(!device.connected)return kXInputDisconnected;
    // Wine2210 checks the enabled event before reading or submitting either motor value.
    if(device.inputAllowed && device.rumbleCapable) {
        NativeXInputVibration vibration;
        std::memcpy(&vibration,input,sizeof vibration);
        services.rumble(user,vibration);
    }
    return kXInputSuccess;
}
void nativeXInputEnable(NativeXInputServices& services,int32_t enable) {
    // Wine1990 iterates four live handle slots, not a manufactured process-wide input flag.
    for(uint32_t user=0;user<4;++user) {
        if(!services.snapshot(user).connected)continue;
        if(!enable)services.suspend(user);
        else if(!services.resume(user))services.disconnect(user);
    }
}
int16_t nativeXInputSDLStickY(int16_t raw) {
    // winebus.sys/bus_sdl.c uses -value-1 to match XUSB/GIP, including the asymmetric end points.
    return int16_t(-int32_t(raw)-1);
}
uint8_t nativeXInputSDLTrigger(int16_t raw) {
    // Native scale_value5560 rejects values outside authored0..32767; MulDiv rounds to nearest.
    if(raw<0)return 0;
    return uint8_t((int32_t(raw)*255+16383)/32767);
}
} // namespace tse
