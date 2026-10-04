// GTA's fragType resource placement, FragmentStore callback 0x4dac40; docs/re-gta/vehicles.md.
#pragma once
#include <cstdint>

namespace tse::veh {

// GPU addresses are a render-backend service (GTA calls ID3D12Resource::GetGPUVirtualAddress at 0x1e88742).
struct FragmentBuffers {
    virtual ~FragmentBuffers() = default;
    virtual uint64_t gpuAddress(uint64_t buffer) const = 0;
};

// Map built by bounds::buildResourceMap from the .yft's raw RSC7 pages. Returns the placed root.
// Caller owns the stack at entry rsp (at least 0x10000 below, 0x1000 above), actual TEB/TLS and
// TrafficServiceScope. The translated boot supplies GTA's physics/render managers through G(rva).
// The borrowed GPU provider is restored on normal and exceptional exits.
uint64_t placeFragment(uint64_t rsp, uint64_t map, const FragmentBuffers& buffers);

}  // namespace tse::veh
