// Vulkan execution of the API-independent MSM2 hero records. Global scene buffers/images are supplied by the
// renderer in MSM2's recorded layout, so the same path can replay a capture and draw the hero in the GTA world.
#pragma once
#include "msm2_hero.h"
#include "vk_programs.h"

namespace tse::vk {

struct HeroFrame {
    uint32_t width, height;
    Programs::Resources globals;  // viewport b0, world b6, volume b7, noise t107 and weather volume bits t81
    std::vector<uint32_t> materials, objects, dynamics;  // 24/32/12 words each, as the graph programs read
    std::vector<std::vector<Msm2Matrix>> skinMatrices;  // each part's model joint order, inverseBind * entity
    std::vector<std::vector<Msm2Matrix>> previousSkinMatrices;  // empty only for a first/static frame
};
struct HeroTargets {
    std::array<std::vector<uint32_t>, 5> colour;
    std::vector<uint32_t> depth;
    Programs::Targets* resident = nullptr;  // optional GPU targets; colour/depth stay empty until explicit readTargets
};

std::unique_ptr<Programs::Targets> createHeroTargets(Programs& gpu, uint32_t width, uint32_t height);

// CS_ModelSkinning on the mesh's own records. Input matrices are the model's skin matrices in row-vector order.
void skinHeroMesh(Programs& gpu, const std::vector<uint32_t>& program, Msm2Mesh& mesh, std::span<const Msm2Matrix> matrices,
                  bool previous = false);
void setHeroPose(HeroFrame& frame, const Msm2Hero& hero, const msm2::pose::Pose& current, const msm2::pose::Pose* previous);
// Indexed G-buffer draw; targets preserve colour/depth across meshes. materialIndex selects the scene's MaterialView
// record (the material's graph constants/textures come from material). The caller supplies every referenced global.
void drawHeroMesh(Programs& gpu, Msm2Mesh& mesh, const Msm2Hero::Material& material, HeroFrame& frame,
                  HeroTargets& targets, uint32_t materialIndex, uint32_t objectIndex = 0);
// All parts of the chosen suit through their runtime-translated G-buffer programs. Returns the number of drawn
// meshes; forward-only materials await the forward pass and are not included in that count.
uint32_t drawHero(Programs& gpu, const std::vector<uint32_t>& skinProgram, Msm2Hero& hero, HeroFrame& frame, HeroTargets& targets);

}  // namespace tse::vk
