// Every material the suits draw with (all 90 suits, every colour variant: the parts' models' materials and the material
// overrides, msm2::ResolveSuit) loads (msm2::assets::LoadMaterial), and its graph's pass programs translate with
// dxil-spirv (msm2/programs.h), also through the disk cache. Prints per graph the slots it fills and how many looks use it.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>
#include <string>

#include "msm2/assets.h"
#include "msm2/programs.h"
#include "msm2/suits.h"

using msm2::programs::Slot;

int main() {
  const std::string install = std::string(std::getenv("HOME")) + "/Games/MSM2";
  const msm2::assets::Archives a(install);
  const msm2::assets::Dag dag(install);
  std::map<std::string, std::set<std::string>> graphLooks;
  std::map<std::string, std::string> materialGraph;
  std::set<std::string> graphless;  // no constants (0xF5260180) and no programs of its own: not drawn through a graph
  auto addMaterial = [&](const std::string& material, const std::string& look) {
    if (graphless.contains(material)) return;
    auto [it, fresh] = materialGraph.try_emplace(material);
    if (fresh) {
      const std::vector<uint8_t> b = a.Extract(material);
      const msm2::assets::Dat1 d(b);
      if (!d.Has(0xF5260180) && !d.Has(0xBBFC8900)) {
        materialGraph.erase(it);
        graphless.insert(material);
        return;
      }
      it->second = msm2::assets::LoadMaterial(a, material).graph;
    }
    graphLooks[it->second].insert(look);
  };
  auto addPart = [&](const std::string& part, const std::string& look, auto& self) -> void {
    for (const std::string& d : dag.Dependencies(part)) {
      if (d.ends_with(".material")) addMaterial(d, look);
      if (d.ends_with(".model") || (part.ends_with(".actor") && d.ends_with(".actor"))) self(d, look, self);
    }
  };
  size_t looks = 0;
  for (const msm2::Suit& s : msm2::LoadSuitCatalogue(a)) {
    std::vector<const msm2::SuitVariant*> variants{nullptr};
    for (const msm2::SuitVariant& v : s.variants) variants.push_back(&v);
    for (const msm2::SuitVariant* v : variants) {
      const msm2::SuitLook look = msm2::ResolveSuit(a, s, v);
      const std::string name = s.name + (v ? "/" + v->name : "");
      for (const msm2::SuitPart& p : look.parts)
        if (!p.model.empty()) addPart(p.model, name, addPart);
      for (const msm2::MaterialOverride& o : look.materials)
        if (!o.material.empty()) addMaterial(o.material, name);
      ++looks;
    }
  }
  const std::pair<Slot, const char*> slots[] = {
      {Slot::GBufferVs, "gbuffer-vs"}, {Slot::GBufferPs, "gbuffer-ps"}, {Slot::ForwardVs, "forward-vs"}, {Slot::ForwardPs, "forward-ps"}};
  const std::string cache = "msm2_programs_cache";
  std::filesystem::remove_all(cache);
  size_t translated = 0, gbuffer = 0;
  for (const auto& [graph, users] : graphLooks) {
    std::string filled;
    for (const auto& [slot, name] : slots) {
      if (!msm2::programs::HasProgram(a, graph, slot)) continue;
      const std::vector<uint8_t> dxil = msm2::programs::GraphProgram(a, graph, slot);
      const std::vector<uint32_t> spv = msm2::programs::Translate(dxil);
      if (spv.size() < 5 || spv[0] != 0x07230203) {
        std::printf("FAIL %s %s: not SPIR-V\n", graph.c_str(), name);
        return 1;
      }
      // The first call writes the cache entry (or reads one another graph wrote for the same program), the second reads.
      if (msm2::programs::CachedTranslate(cache, dxil) != spv || msm2::programs::CachedTranslate(cache, dxil) != spv) {
        std::printf("FAIL %s %s: cached translation differs\n", graph.c_str(), name);
        return 1;
      }
      filled += std::string(" ") + name;
      ++translated;
    }
    gbuffer += msm2::programs::HasProgram(a, graph, Slot::GBufferPs);
    std::printf("%4zu looks  %-110s%s\n", users.size(), graph.c_str(), filled.c_str());
  }
  for (const std::string& m : graphless) std::printf("no graph: %s\n", m.c_str());
  std::printf("%zu looks, %zu materials, %zu graphs (%zu with a G-buffer pass), %zu programs translated\nPASS\n", looks,
              materialGraph.size(), graphLooks.size(), gbuffer, translated);
  if (!graphless.empty()) std::printf("%zu materials without a graph\n", graphless.size());
}
