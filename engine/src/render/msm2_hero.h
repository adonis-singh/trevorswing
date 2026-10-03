// MSM2's suit assets and draw records, independent of a graphics API. Source layouts: 0x2b22030 (GPU subset),
// CS_ModelSkinning (records), and graph G-buffer VS/PS (scene/material records); docs/re/webline-render.md.
#pragma once

#include <array>
#include <span>
#include <string>
#include <vector>

#include "msm2/assets.h"
#include "msm2/suits.h"
#include "msm2/pose.h"

namespace tse {

using Msm2Matrix = std::array<float, 16>;  // row-vector, MSM2 Y-up, metres

// MaterialManager's placed material (256 B) and graph passes (0x280 B each), read by 0x2ae7140.
// BRDF words are the first 64 B of +0xd8, after 0x2ae6f70 merges graph defaults with the material mask.
struct Msm2MaterialGpuInput {
    uint64_t flags = 0, graphFlags = 0;
    uint32_t runtimeFlags = 0, valueE0 = 0;
    float value70 = 1, value74 = 0, value78 = 0;
    uint8_t valueB8 = 0, fadeStart = 0, fadeEnd = 0;
    int16_t valueF4 = 0;
    struct Pass { uint64_t flags; float value44, value48; };
    std::vector<Pass> passes;
    const std::array<uint32_t, 16>* brdf = nullptr;
};
// The 96-byte MaterialGpu record sent by CS_MaterialRegistry. No graphics API or diagnostic defaults.
std::array<uint32_t, 24> msm2MaterialGpu(const Msm2MaterialGpuInput& input);
// Render material configuration globals at c144158/170/174/178/1d8/1dc, supplied by the scene.
struct Msm2MaterialSettings { float value158, value170, value174, value178, value1D8, value1DC; };
// Asset initialization (0x2ae5dc0), relevant ready-graph fields (0x2ae5160), and BRDF mask merge (0x2ae6f70).
std::array<uint32_t, 24> msm2MaterialGpu(const msm2::assets::Material& asset, const Msm2MaterialSettings& settings);

// The 16 words 0x2b22030 writes, with the managed-buffer offsets still relative to the input record.
std::array<uint32_t, 16> msm2Subset(const std::array<uint32_t, 32>& record);
// Remaps the native entity pose by joint hash into each suit model's order, then applies its inverse bind.
// Uses MSM2's matrix multiply (0x31151c0); a missing joint is an error, including suit helpers/cloth joints.
std::vector<Msm2Matrix> msm2SkinMatrices(const msm2::assets::Model& model, const msm2::pose::Pose& pose);

struct Msm2Mesh {
    std::vector<uint32_t> raw, subsets, skinRecords, skin, vertices, previousVertices;
    std::vector<uint16_t> indices;
    // Copies vertices and optional UV streams into the managed buffer; fixes the subset's offsets to that buffer.
    explicit Msm2Mesh(const msm2::assets::ModelMesh& mesh);
};

struct Msm2Hero {
    struct Material {
        std::string path;
        msm2::assets::Material data;
        std::vector<uint32_t> vs, ps;
        std::vector<msm2::assets::Texture> textures;  // parallel to data.slots
    };
    struct Part {
        std::string path;
        msm2::assets::Model model;
        std::vector<Material> materials;
        std::vector<Msm2Mesh> meshes;
    };
    std::vector<Part> parts;
    // Resolves an actor's primary model and the suit's material mapping overrides. Programs/textures are read
    // from the user's install; modules come through the disk cache. A forward-only material keeps vs/ps empty.
    Msm2Hero(const msm2::assets::Archives& archives, const msm2::SuitLook& look, const std::string& programCache);
};

}  // namespace tse
