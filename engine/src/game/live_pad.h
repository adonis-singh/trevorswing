// The player's gamepad through SDL3, read as the pad scripts' msm2host::Pad (padfile.cpp: XInput values, triggers
// 0..1, sticks -1..1 with up positive; SDL's stick Y grows downward). No dead zone: MSM2's input update applies its own.
#pragma once
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_events.h>
#include <atomic>
#include <mutex>

#include "traversal.h"
#include "tse/native_xinput.h"

namespace tse {

class LivePad final : public NativeXInputServices {
public:
    LivePad();  // SDL_INIT_GAMEPAD
    ~LivePad();
    // The state of the first connected gamepad after pumping SDL's events; a neutral pad when none is connected.
    msm2host::Pad read();
    // Actual window keyboard focus, independent of XInputEnable's device polling.
    void inputAllowed(bool allowed);
    NativeXInputSnapshot snapshot(uint32_t user) override;
    void rumble(uint32_t user, const NativeXInputVibration& vibration) override;
    void suspend(uint32_t user) override;
    bool resume(uint32_t user) override;
    void disconnect(uint32_t user) override;

private:
    static bool SDLCALL reportEvent(void*, SDL_Event*);
    void publishSample();
    void motors(const NativeXInputVibration& vibration);
    void closeDevice();
    std::mutex mutex_;
    SDL_Gamepad* pad_ = nullptr;
    NativeXInputSnapshot native_{};
    NativeXInputGamepad sampled_{};
    NativeXInputVibration requested_{};
    std::atomic<bool> polling_{true};
    std::atomic<SDL_JoystickID> device_{};
    std::atomic<uint64_t> reports_{};
};

}  // namespace tse
