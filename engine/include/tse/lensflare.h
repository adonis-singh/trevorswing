// CLensFlare::Draw (GTA5_Enhanced 0xb602b0): CPU-generated screen-space strips and atlas quads.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace tse {

struct FlareVertex {
    float x, y, z, u, v;
    uint32_t argb;
};
static_assert(sizeof(FlareVertex) == 24);
struct FlareBatch {
    uint32_t first, count, topology, texture, screenSpace;
    float intensity;
    std::array<float, 4> scale, bias;
};
struct FlareGeometry {
    std::vector<FlareVertex> vertices;
    std::vector<FlareBatch> batches;
};
// Draw's GTA-layout inputs. The selected hero's source-type array is relocated into `object` by the adapter;
// effects are 0x3c-byte CLensFlareFX records, rectangles are the graphics atlas's subgroup UV windows.
struct FlareDraw {
    std::array<uint8_t, 0x1b0> object{};
    std::vector<std::array<uint8_t, 0x3c>> effects;
    std::vector<std::array<float, 4>> rectangles;
    std::array<std::array<uint8_t, 0x38>, 3> textures{};
    std::array<bool, 3> texturePresent{};
    std::array<float, 4> screen{};
    uint32_t sourceType = 0, color = 0xffffffff, timeMs = 0;
    float intensity = 0, dt = 0, aspect = 1;
};
// Updates effect scroll phases in place, as the original draw does.
FlareGeometry lensFlareGeometry(FlareDraw& draw);
// The original recurrence (0xccde50), used by the sky and the flare rings (176 vec4 directions).
std::array<std::array<float, 4>, 176> lensFlareDirections();

}  // namespace tse
