// MSM2's camera shake manager 0x149efee10 (port/camerashake, docs/re/camera-shake.md) on the host's one viewport:
// the 16 instances at [0x149efeed0] and their handle table [0x149efeec8], spawn 0x2987410 (as HeroCameraManager
// vf+0xc0 0x1059ff0 -> 0x3361a80 calls it), resolve 0x2986730, release 0x29876d0 and the update 0x2987820. The
// configs are the CameraShakingConfig assets (data/gta/tuning/camerashake.tcs, gta/plugin/tools/camera_shakes.py).
// No shake has a source entity on the host, and viewport 0 is the manager's only viewport (manager +0xf8 bit 0).
// MSM2 space; call inside GameMxcsr. No GTA natives.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>

#include "msm2/camera_shake.h"

namespace msm2host {

class HostShakes {
public:
    // rng: the state of Xorshift128 0x307ec20 (image 0xc149df8), which the reset draws the base offset from.
    HostShakes(const std::string& path, uint32_t (&rng)[4]);
    // Mode entry: no shakes.
    void reset();
    // 0x1059ff0: with stopPrev, stops the shake in HeroCameraManager +0x218 (0x298a130); 0x2987410(mask -1, the
    // asset's data, params {1, -1, -1, no source, flag}); with stopPrev and a looping shake (0x2989f40), +0x218 =
    // the new handle. Returns the handle, 0 when all 16 instances are live.
    uint32_t spawn(uint64_t asset, bool stopPrev, bool flag);
    bool has(uint64_t asset) const { return configs_.count(asset) != 0; }  // the baked set holds the asset
    // 0x2986730: the handle's instance, or null when it was released.
    msm2::camerashake::Instance* resolve(uint32_t handle);
    // 0x1062330: Stop(fadeout) when the handle is live.
    void stop(uint32_t handle, float fadeout);
    // 0x2987820 after the camera's frame: ticks every live instance (releasing the finished ones), then shakes
    // `camera` (the rendered transform) with each live instance in slot order. fov: radians.
    void update(float dt, uint32_t frame, msm2::Mat4& camera, float fov);

private:
    void release(uint32_t handle);  // 0x29876d0

    std::unordered_map<uint64_t, msm2::camerashake::Data> configs_;
    uint32_t (&rng_)[4];
    std::array<uint32_t, 16> handles_{};
    std::array<msm2::camerashake::Instance, 16> pool_{};
    uint32_t frame_ = 0;  // manager +0xfc
    uint32_t replaceable_ = 0;  // HeroCameraManager +0x218
};

}  // namespace msm2host
