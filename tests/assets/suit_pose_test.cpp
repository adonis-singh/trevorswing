// Installed catalogue creation/swap lifetime through the simulation-owned API.
// Numerical binding/cloth comparison lives in skin_binding_oracle/cloth_oracle.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>

#include "msm2/animgraph.h"
#include "msm2/cloth_hcl.h"
#include "msm2/suit_pose.h"
#include "tse/simd.h"

int main() {
  tse::simd::setcsr(0x9fc0);
  const msm2::assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  const auto catalogue = msm2::LoadSuitCatalogue(archives);
  msm2::pose::Matrix actor{};
  for (size_t i = 0; i < 4; ++i) actor.m[i][i] = 1;
  size_t looks = 0, parts = 0, cloth = 0;
  for (const auto& suit : catalogue) {
    const std::string hero = suit.hero == msm2::Hero::Peter ? "peter" : "miles";
    const auto model = msm2::animgraph::HeroModel(hero);
    const auto assetId = msm2::assets::AssetId(model);
    const auto physics = msm2::cloth::LoadPhysicsConfig(archives, msm2::animgraph::HeroActor(hero));
    for (size_t v = 0; v <= suit.variants.size(); ++v) {
      const auto look = msm2::ResolveSuit(archives, suit, v ? &suit.variants[v-1] : nullptr);
      const size_t before = msm2::hcl::liveAllocations();
      {
        auto source = std::make_unique<msm2::pose::Rig>(archives.Extract(assetId), assetId);
        msm2::pose::Commands bind(0x2000, 0x32, 0); bind.Empty(0, 0); bind.Finish();
        const auto pose = msm2::pose::Run(bind, *source, actor);
        msm2::pose::SuitPose state(archives, *source, look, pose.model, actor, physics,
                                   msm2::cloth::HeroGravityModelsPlaced());
        source.reset();  // Actual hero graph can be replaced before the next draw.
        if (state.SourceAssetId() != assetId || state.Parts() != look.parts.size())
          throw std::runtime_error("suit pose: catalogue/source ownership");
        for (int frame = 0; frame < 2; ++frame) {
          std::vector<std::vector<msm2::pose::Matrix>> prior;
          for (size_t p = 0; p < state.Parts(); ++p)
            prior.emplace_back(state.Part(p).Current().begin(), state.Part(p).Current().end());
          actor.m[3][0] = float(frame) * .02f;
          state.Advance(pose.model, actor, 1.f/60, std::nullopt, {}, &actor);
          for (size_t p = 0; p < state.Parts(); ++p) {
            const auto& part = state.Part(p);
            const auto path = look.parts[p].model.ends_with(".actor")
                ? msm2::assets::ActorModel(archives, look.parts[p].model) : look.parts[p].model;
            if (state.Path(p) != path || part.ModelRig().AssetId() != msm2::assets::AssetId(path) ||
                part.Current().size() != part.ModelRig().Joints() ||
                part.Previous().size_bytes() != prior[p].size()*sizeof(prior[p][0]) ||
                std::memcmp(part.Previous().data(), prior[p].data(), part.Previous().size_bytes()))
              throw std::runtime_error("suit pose: installed part/prior continuity");
          }
        }
        for (size_t p = 0; p < state.Parts(); ++p) cloth += state.Part(p).HasCloth();
        parts += state.Parts();
        ++looks;
      }
      if (msm2::hcl::liveAllocations() != before)
        throw std::runtime_error("suit pose: heap retained after swap");
    }
  }
  std::printf("suit pose: %zu installed looks/%zu parts/%zu cloth parts, source replacement/prior/heap PASS\n",
              looks, parts, cloth);
}
