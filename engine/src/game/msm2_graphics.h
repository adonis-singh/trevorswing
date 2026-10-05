// MSM2's Nixxes graphics object c1c4910 (3178cd0 -> 3176ac0) as far as the engine runs MSM2's startup: the
// constructor's display blocks (31fba30 into +7a8 and +8b4) and the asset frame's display queries (2c83700: vf32 ->
// +7a8, then 31faa30). Answers come from this host.
//
// Order in the shipped game: WinMain 372ef0 -> 3175880 creates the logger c1c4938, then this object (its 31fba30
// sees no NxSteamImpl, no c1c4910 and no display manager), then the display manager c1c4950 (31e7150, no outputs) and
// NxSteamImpl c1c4998. The NxApp runner 322dfa0 then calls application vf0 373c80 (pre-init 2a6bcd0: FileSystem,
// Localization's blocking load) before vf24 3743e0 (graphics PreInit 317c750, which enumerates adapters and
// outputs) and vf1 373cb0 (init 2a6b420, graphics vf4 3179b50 loads the registry settings). So until PreInit the
// display manager answers 0 outputs and 31faa30 returns the block's RefreshRate.
#pragma once
#include <cstdint>
#include <memory>

namespace tse {
class Msm2Graphics final {
public:
    Msm2Graphics();  // 3176ac0's display part; needs SDL video for GetSystemMetrics (throws when unavailable)
    ~Msm2Graphics();
    const uint8_t* liveDisplay() const;              // vf32 31792c0: +7a8 (0x10c bytes)
    uint32_t refreshRate(const uint8_t* display);    // 31faa30
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}  // namespace tse
