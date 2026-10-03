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
    if(device.inputAllowed) {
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
} // namespace tse
