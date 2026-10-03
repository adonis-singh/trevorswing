#include "take.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace {
constexpr uint32_t kClothRemapSection = 0x5A39FAB7, kSkeletonSection = 0x90CDB60C;
}

size_t ClothTake::joints() const {
  return reinterpret_cast<const uint16_t*>(msm2::assets::Dat1(asset).Section(kSkeletonSection).data())[1];
}

std::vector<std::string> clothSessions(const std::string& recordings, const std::string& testset) {
  std::vector<std::string> dirs = ts::testset(recordings, testset);
  for (auto& e : std::filesystem::directory_iterator(std::filesystem::path(recordings) / "dev"))
    if (e.path().filename().string().rfind("cloth", 0) == 0) dirs.push_back(e.path().string());
  std::vector<std::string> out;
  for (const std::string& dir : dirs) {
    std::ifstream spec(dir + "/spec.spec");
    const std::string text{std::istreambuf_iterator<char>(spec), {}};
    if (text.find("hook cl_fill ") != std::string::npos && std::filesystem::exists(dir + "/rec.bin"))
      out.push_back(dir);
  }
  return out;
}

std::vector<ClothTake> loadClothTakes(const std::string& session, const msm2::assets::Archives& archives) {
  auto rec = std::make_shared<ts::Recording>(ts::Recording::load(session, {"cl_fill", "cl_step"}));
  std::map<uint64_t, float> dt;
  for (const ts::Call& c : rec->calls("cl_step")) dt[c.frame] = c.pre_regs().xmm_f(3);
  std::map<uint64_t, std::vector<ts::Call>> byRecord;
  for (const ts::Call& c : rec->calls("cl_fill")) byRecord[c.pre_regs().rcx].push_back(c);
  std::vector<std::string> suits;
  std::ifstream list(std::string(TS_SOURCE_DIR) + "/re/cloth/suits.txt");
  for (std::string line; std::getline(list, line);) suits.push_back(line);

  std::vector<ClothTake> out;
  for (auto& [record, calls] : byRecord) {
    const std::span<const uint8_t> dump = calls[0].pre_dump("remap");
    for (const std::string& s : suits) {
      std::vector<uint8_t> asset = archives.Extract(s);
      const std::span<const uint8_t> remap = msm2::assets::Dat1(asset).Section(kClothRemapSection);
      if (remap.size() < dump.size() || std::memcmp(remap.data(), dump.data(), dump.size()) != 0) continue;
      out.push_back({session, s, std::move(asset), std::move(calls), dt, rec});
      break;
    }
  }
  return out;
}

RootWind::RootWind(const float root[16]) {
  std::memcpy(&prev_, root, sizeof prev_);
  msm2::cloth::HeroWindInit(wind_, prev_);
  wind_.flags |= 1;
}

void RootWind::apply(msm2::cloth::Rig& rig, const float root[16], float dt) {
  msm2::cloth::HeroWindInput in{};
  std::memcpy(&in.world, root, sizeof in.world);
  in.mover = true;
  in.velocity = {(in.world.r[3].x - prev_.r[3].x) / dt, (in.world.r[3].y - prev_.r[3].y) / dt,
                 (in.world.r[3].z - prev_.r[3].z) / dt};
  in.strength = 10.0f;
  prev_ = in.world;
  bool sleep;
  rig.setWind(0, msm2::cloth::HeroWindUpdate(wind_, in, dt, &sleep));
}
