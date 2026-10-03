// GTA5 Enhanced 1.0.1158.13 gameplay camera boundary: docs/re-gta/camera.md.
#pragma once
#include <cstdint>
#include <cstring>
#include <optional>

namespace msm2host {

// camThirdPersonCamera vf51 0x1cbe50: the current native pitch bias, including FollowPed vf52 metadata/zoom
// blend (0x2144d0). The camera position chain adds it at 0x1c5d53; SET_RELATIVE_PITCH supplies the other term.
inline std::optional<float> gameplayPitchBias(uintptr_t image) {
    if (!image) return std::nullopt;
    auto pointer = [](uintptr_t address) {
        uintptr_t value;
        std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof value);
        return value;
    };
    const uintptr_t director = pointer(image + 0x2e97778);
    if (!director) return std::nullopt;
    const uintptr_t camera = pointer(director + 0x3c0);
    if (!camera) return std::nullopt;
    const uintptr_t vtable = pointer(camera);
    if (!vtable) return std::nullopt;
    const uintptr_t getter = pointer(vtable + 0x198);
    if (getter != image + 0x1cbe50) return std::nullopt;
#if defined(_WIN32)
    using Getter = float (*)(const void*);
#else
    using Getter = float (__attribute__((ms_abi)) *)(const void*);
#endif
    return reinterpret_cast<Getter>(getter)(reinterpret_cast<const void*>(camera));
}

} // namespace msm2host
