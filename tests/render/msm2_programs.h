// MSM2's own shader programs for the differential tests, read from the install and translated to SPIR-V with
// dxil-spirv as vkd3d-proton runs them, bound as the ported and lifted engine shaders declare theirs: constant
// buffers at set 0, SRVs at set 1, the SM6.6 resource heap at set 2 binding 0, samplers at set 3, the sampler heap at
// set 4 binding 0, UAVs at set 5; binding = HLSL register.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "msm2/assets.h"

namespace msm2test {

[[noreturn]] void Fail(const char* what);

// The DXIL container of the exe program called name (Spider-Man2.exe's program table, docs/re/webline-render.md).
std::vector<uint8_t> ExeProgram(const std::string& install, const char* name);
// DXBC container `index` of a material graph's programs (section 0xBBFC8900).
std::vector<uint8_t> GraphProgram(const msm2::assets::Archives& a, const char* graph, uint32_t index);
std::vector<uint32_t> Translate(const std::vector<uint8_t>& dxil);
// Every float add, subtract, multiply, divide and dot product decorated NoContraction, so the driver evaluates both
// programs operation by operation instead of fusing different multiply-add pairs in the two code shapes.
std::vector<uint32_t> Precise(std::vector<uint32_t> m);

}  // namespace msm2test
