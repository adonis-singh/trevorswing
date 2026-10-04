// Every material the suits draw with (all 90 suits, every colour variant: the parts' models' materials and the material
// overrides, msm2::ResolveSuit) loads (msm2::assets::LoadMaterial), and its graph's pass programs translate with
// dxil-spirv (msm2/programs.h), also through the disk cache. Prints per graph the slots it fills and how many looks use it.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <stdexcept>
#include <cstring>

#include "msm2/assets.h"
#include "msm2/programs.h"
#include "msm2/suits.h"

using msm2::programs::Slot;

namespace {
std::vector<uint8_t> read(const std::filesystem::path& path) {
  std::ifstream file(path,std::ios::binary);std::vector<uint8_t> bytes(std::filesystem::file_size(path));
  if(!file.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(bytes.size())))throw std::runtime_error("program reference short read");
  return bytes;
}
// References are named raw DXIL independently extracted from the installed PE; source.json retains its SHA256
// and each original table offset/hash. Compare every byte, both lookup orders, and same-size source replacement.
int exe(const std::string& install,const std::filesystem::path& reference) {
  std::vector<std::filesystem::path> files;
  for(const auto& file:std::filesystem::directory_iterator(reference))if(file.path().extension()==".dxil")files.push_back(file.path());
  std::sort(files.begin(),files.end());
  if(files.empty())throw std::runtime_error("no independent DXIL reference programs");
  size_t bytes=0;const auto start=std::chrono::steady_clock::now();
  for(int pass=0;pass<2;++pass) {
    for(const auto& file:files) {
      const auto expected=read(file),actual=msm2::programs::ExeProgram(install,file.stem().string());
      if(actual!=expected)throw std::runtime_error("named native DXIL differs: "+file.stem().string());
      bytes+=actual.size();
    }
    std::reverse(files.begin(),files.end());
  }
  // Copy only into the requested data fixture directory. The user's installed source is never changed.
  const auto copy=reference/"replacement";
  if(std::filesystem::exists(copy))throw std::runtime_error("replacement fixture directory already exists");
  std::filesystem::create_directory(copy);
  const auto source=std::filesystem::path(install)/"Spider-Man2.exe",replacement=copy/"Spider-Man2.exe";
  std::filesystem::copy_file(source,replacement);
  auto expected=read(files.front());const auto name=files.front().stem().string();
  if(msm2::programs::ExeProgram(copy.string(),name)!=expected)throw std::runtime_error("distinct source DXIL differs");
  const auto image=read(replacement);const auto found=std::search(image.begin(),image.end(),expected.begin(),expected.end());
  if(found==image.end()||expected.size()<65)throw std::runtime_error("reference DXIL not found in source copy");
  const auto modified=std::filesystem::last_write_time(replacement);expected[64]^=1;
  { std::fstream file(replacement,std::ios::binary|std::ios::in|std::ios::out);
    file.seekp((found-image.begin())+64);file.put(char(expected[64]));if(!file)throw std::runtime_error("replacement fixture write failed"); }
  std::filesystem::last_write_time(replacement,modified+std::chrono::seconds(1));
  if(msm2::programs::ExeProgram(copy.string(),name)!=expected)throw std::runtime_error("same-size source update reused stale DXIL");
  if(msm2::programs::ExeProgram(install,name)!=read(files.front()))throw std::runtime_error("source caches alias");
  std::filesystem::remove_all(copy);
  std::printf("native programs:%zu names/%zu bytes in both orders, source separation+same-size invalidation PASS (%.3fs)\n",
              files.size(),bytes,std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count());
  return 0;
}
// Independent pre-promotion translation is retained in data, not committed.
// Compare every executable/resource/type instruction; only capability, extension
// and entry-interface metadata may change for core layer-output declarations.
int layer(const std::string& install,const std::filesystem::path& reference) {
  const auto bytes=read(reference);
  if(bytes.size()%4)throw std::runtime_error("layer reference word alignment");
  std::vector<uint32_t> original(bytes.size()/4);std::memcpy(original.data(),bytes.data(),bytes.size());
  const auto dxil=msm2::programs::ExeProgram(install,"VS_DefaultMaterialForward");
  const auto actual=msm2::programs::Translate(dxil);
  auto body=[](const auto& module){std::vector<uint32_t> instructions;
    for(size_t i=5;i<module.size();){const uint32_t n=module[i]>>16,op=module[i]&0xffff;
      if(!n||n>module.size()-i)throw std::runtime_error("invalid module word count");
      if(op!=17&&op!=10&&op!=15)instructions.insert(instructions.end(),module.begin()+i,module.begin()+i+n);
      i+=n;}return instructions;};
  auto caps=[](const auto& module){std::set<uint32_t> out;
    for(size_t i=5;i<module.size();i+=module[i]>>16) {
      if((module[i]&0xffff)==17)out.insert(module[i+1]);
    }return out;};
  if(original.size()<5||actual.size()<5||original[0]!=actual[0]||original[2]!=actual[2]||original[3]!=actual[3]||
     original[4]!=actual[4]||actual[1]<0x10500||body(original)!=body(actual))
    throw std::runtime_error("core layer promotion changed original shader instructions");
  auto expected=caps(original);if(!expected.erase(5254))throw std::runtime_error("reference has no legacy layer capability");
  expected.insert(69);if(expected!=caps(actual))throw std::runtime_error("core layer capability differs");
  const std::string cache="data/scratch/engine-render/programs/layer-cache";
  if(msm2::programs::CachedTranslate(cache,dxil)!=actual||msm2::programs::CachedTranslate(cache,dxil)!=actual)
    throw std::runtime_error("core layer cache differs");
  std::printf("native core layer: %zu original shader instruction words0,coreLayer69/legacy5254 absent,cache MISS/HIT exact\n",body(actual).size());
  return 0;
}

}

int main(int argc,char** argv) {
  const std::string install = std::string(std::getenv("HOME")) + "/Games/MSM2";
  if(argc==3&&std::string(argv[1])=="--exe")return exe(install,argv[2]);
  if(argc==3&&std::string(argv[1])=="--layer")return layer(install,argv[2]);
  const msm2::assets::Archives a(install);
  if(argc==4&&std::string(argv[1])=="--graph-lighting") {
    const auto actual=msm2::programs::GraphLightingProgram(a,argv[2]),expected=read(argv[3]);
    if(actual!=expected)throw std::runtime_error("native graph compute descriptor differs from independent DXIL");
    const auto translated=msm2::programs::Translate(actual);
    if(translated.size()<5||translated[0]!=0x07230203)throw std::runtime_error("native graph compute translation failed");
    std::printf("native graph lighting: %zu independent DXIL bytes/0, translation PASS\n",actual.size());return 0;
  }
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
      {Slot::GBufferVs, "gbuffer-vs"}, {Slot::GBufferPs, "gbuffer-ps"}, {Slot::ForwardVs, "forward-vs"}, {Slot::ForwardPs, "forward-ps"},
      {Slot::ShadowVs,"shadow-vs"},{Slot::ShadowPs,"shadow-ps"},{Slot::ShadowDs,"shadow-ds"}};
  const std::string cache = "data/scratch/engine-render/programs/translation-check";
  std::filesystem::remove_all(cache);
  size_t translated = 0, gbuffer = 0,passes=0,displaced=0,shadowPrograms=0;
  for (const auto& [graph, users] : graphLooks) {
    std::string filled;
    const auto lighting=msm2::programs::GraphLightingProgram(a,graph);
    if(!lighting.empty()) {
      const auto spv=msm2::programs::Translate(lighting);
      if(msm2::programs::CachedTranslate(cache,lighting)!=spv)
        throw std::runtime_error("cached graph lighting differs: "+graph);
      filled+=" lighting-cs";++translated;
    }
    const uint32_t count=msm2::programs::GraphPassCount(a,graph);passes+=count;
    for(uint32_t pass=0;pass<count;++pass) {
      const auto source=msm2::programs::GraphPassSource(a,graph,pass);
      displaced+=(source.flags&0xc0)!=0;
      if(pass==count-1) {
        const auto last=msm2::programs::GraphPassSource(a,graph,UINT32_MAX);
        if(last.flags!=source.flags||last.displacementBits!=source.displacementBits||last.shadowResources!=source.shadowResources)
          throw std::runtime_error("graph source pass clamp differs: "+graph);
      }
      for (const auto& [slot, name] : slots) {
        if (!msm2::programs::HasProgram(a, graph, slot,pass)) continue;
        const std::vector<uint8_t> dxil = msm2::programs::GraphProgram(a, graph, slot,pass);
        if(pass==count-1 && msm2::programs::GraphProgram(a,graph,slot,UINT32_MAX)!=dxil)
          throw std::runtime_error("graph program pass clamp differs: "+graph);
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
        shadowPrograms+=slot==Slot::ShadowVs||slot==Slot::ShadowPs||slot==Slot::ShadowDs;
      }
    }
    gbuffer += msm2::programs::HasProgram(a, graph, Slot::GBufferPs);
    std::printf("%4zu looks  %-110s%s\n", users.size(), graph.c_str(), filled.c_str());
  }
  for (const std::string& m : graphless) std::printf("no graph: %s\n", m.c_str());
  std::printf("%zu looks, %zu materials, %zu graphs (%zu with a G-buffer pass), %zu programs translated\nPASS\n", looks,
              materialGraph.size(), graphLooks.size(), gbuffer, translated);
  if (!graphless.empty()) std::printf("%zu materials without a graph\n", graphless.size());
  std::printf("native indexed passes:%zu/%zu displaced,%zu shadow programs; source/program last-pass clamps PASS\n",
              passes,displaced,shadowPrograms);
}
