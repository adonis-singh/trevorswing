// 0x28b6680 lookup objects from anim_modifier: compare hero modifiers rebuilt from the install, including the
// sparse index prefix captured by the 0x90-byte dump. Pointer values are process-local and are compared as
// offsets.
#include <cstring>
#include <memory>

#include "msm2/animgraph.h"
#include "recording.h"
namespace {
uint64_t read64(const uint8_t* p) {
  uint64_t v;
  std::memcpy(&v, p, 8);
  return v;
}
}  // namespace
int main(int, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker ck{"anim_modifier"};
  msm2::assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  std::vector<std::unique_ptr<msm2::pose::Rig>> rigs;
  std::vector<std::unique_ptr<msm2::pose::Modifier>> mods;
  for (const char* hero : {"peter", "miles"}) {
    const auto path = msm2::animgraph::HeroModel(hero);
    rigs.push_back(std::make_unique<msm2::pose::Rig>(archives.Extract(path), msm2::assets::AssetId(path)));
    for (const auto& set : msm2::animgraph::Animsets(archives, hero))
      mods.push_back(std::make_unique<msm2::pose::Modifier>(*rigs.back(), archives.Extract(set)));
  }
  uint64_t other = 0, nulls = 0;
  for (const auto& dir : ts::testset(argv[1], argv[2])) {
    const auto rec = ts::Recording::load(dir, {"anim_modifier"});
    for (const auto& c : rec.calls("anim_modifier")) {
      const auto& dump = c.post->dumps[0];
      if (!dump.ok) {
        if (ts::at<uint32_t>(c.pre_dump("id"), 0) != 0) ++ck.failed;
        ++nulls;
        continue;
      }
      const auto object = dump.data;
      if (object.size() != 0x90) {
        ++ck.failed;
        continue;
      }
      const msm2::pose::Modifier* mod = nullptr;
      for (const auto& m : mods)
        if (!m->Empty() && read64(m->Record() + 0x18) == read64(object.data() + 0x18) &&
            read64(m->Record() + 0x4c) == read64(object.data() + 0x4c) &&
            read64(m->Record() + 0x54) == read64(object.data() + 0x54)) {
          mod = m.get();
          break;
        }
      if (!mod) {
        ++other;
        continue;
      }
      std::vector<uint8_t> want(object.begin(), object.end()), got(mod->Record(), mod->Record() + 0x90);
      for (int p : {0x30, 0x38}) {
        const uint64_t base = dump.addr;
        const uint64_t ours = read64(mod->Record() + p) - uint64_t(mod->Record());
        const uint64_t theirs = read64(object.data() + p) - base;
        std::memcpy(got.data() + p, &ours, 8);
        std::memcpy(want.data() + p, &theirs, 8);
      }
      ck.eq_bytes(got, want, "hero modifier object and sparse indices", c.frame);
    }
  }
  std::printf("other model modifiers %llu, null/unreadable %llu\n", (unsigned long long)other,
              (unsigned long long)nulls);
  return ck.report();
}
