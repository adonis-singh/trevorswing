// MSM2's own shader programs, read from the player's install at run time and translated to SPIR-V with dxil-spirv as
// vkd3d-proton translates them for the game. Bindings: constant buffers at set 0, SRVs at set 1, the SM6.6 resource
// heap at set 2 binding 0, samplers at set 3, the sampler heap at set 4 binding 0, UAVs at set 5; binding = HLSL
// register; append/consume counters are at set 7, binding = UAV register. Formats in docs/re/webline-render.md (Character shaders).
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "msm2/assets.h"

namespace msm2::programs {

// A material graph's pass slots (section 0x8C049CCA, 24 bytes each: resource mask,
// program descriptor at+8 (native availability word+12), flags+16, IGSH record
// offset+20 in 0xBBFC8900); the slot numbers are the same in every graph.
enum class Slot : uint32_t {
  ForwardPs = 1, ForwardVs = 3, GBufferPs = 8, GBufferVs = 10,
  ShadowPs = 11, ShadowDs = 12, ShadowVs = 13
};
// 2aeedc0 reads the count from BC93FB5E's 0x120-byte records; each pass
// has eighteen 24-byte program descriptors (2aef2e0). Selection clamps as
// 2ae8830 does. These source values do not fabricate placed GPU state handles.
struct GraphPass {
  uint64_t flags;
  uint32_t displacementBits;
  uint32_t shadowResources; // t32/t33 bits from the native OR of slots11/12/13
};
uint32_t GraphPassCount(const assets::Archives& a,std::string_view graph);
GraphPass GraphPassSource(const assets::Archives& a,std::string_view graph,uint32_t passIndex=0);
// 2af0380: installed HS program selected by displacement/curvature/fade flags.
// Empty means no write to the prior hull state, not a replacement shader.
std::string_view GraphHullProgramName(uint64_t flags);

bool HasProgram(const assets::Archives& a, std::string_view graph, Slot slot,uint32_t passIndex=0);
// The DXIL container of a graph's program in that slot (the IGSH record's second container).
std::vector<uint8_t> GraphProgram(const assets::Archives& a, std::string_view graph, Slot slot,uint32_t passIndex=0);
// Native graph +80 compute program: 2427efc4 / 6b98165f / 3974047d's 24-byte program descriptor
// (2aeffaf..2af0086). Empty means the native null program, handled by the generic Uber lighting shader.
std::vector<uint8_t> GraphLightingProgram(const assets::Archives& a, std::string_view graph);
// The DXIL container of the Spider-Man2.exe program called name (the exe's program table). Named DXIL records are
// indexed once per source file size/mtime; the whole executable image is released after indexing.
std::vector<uint8_t> ExeProgram(const std::string& install, std::string_view name);
std::vector<uint32_t> Translate(const std::vector<uint8_t>& dxil);
// Translate through a disk cache: <dir>/<key>.spv, key = FNV-1a 64 of the DXIL, dxil-spirv's version and the layout
// above, so the engine translates each program once per install.
std::vector<uint32_t> CachedTranslate(const std::string& dir, const std::vector<uint8_t>& dxil);

}  // namespace msm2::programs
