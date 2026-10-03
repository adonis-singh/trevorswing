// MSM2's suit cloth against the cloth takes (take.h) on msm2::cloth::Rig with msm2::hcl. Per fill call of the hero's
// cloth record, one rig step from the call's joints, root, record roots and dt, then against MSM2's transform set
// after its step (the next call's pre xf):
//   checked: all next-frame transform matrices, including those the cloth simulates, bitwise;
//   reported: how far the simulated translations are from MSM2's, in metres. A take starting after creation
//   still exposes its missing initial simulation state as mismatches rather than passing only kept transforms.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/assets.h"
#include "msm2/cloth.h"
#include "msm2/cloth_hcl.h"
#include "msm2/image.h"
#include "recording.h"
#include "take.h"

namespace {

std::span<const uint8_t> transforms(uint8_t* set, size_t off) {
  return {*reinterpret_cast<const uint8_t* const*>(set + off), size_t(*reinterpret_cast<uint32_t*>(set + off + 8)) * 64};
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: cloth_take RECORDINGS TESTSET | --take DIR\n");
    return 2;
  }
  ts::set_game_mxcsr();
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  const std::string game = std::string(std::getenv("HOME")) + "/Games/MSM2";
  msm2::hcl::setImage(msm2::loadImage(game));
  const msm2::assets::Archives archives(game);

  ts::Checker ck{"cloth_take"};
  const auto sessions = std::string(argv[1]) == "--take" ? std::vector<std::string>{argv[2]}
                                                        : clothSessions(argv[1], argv[2]);
  for (const std::string& session : sessions)
    for (const ClothTake& take : loadClothTakes(session, archives)) {
      const auto& calls = take.calls;
      std::printf("%s: %s, %zu fill calls\n", session.c_str(), take.model.c_str(), calls.size());
      const msm2::assets::Dat1 d(take.asset);
      std::vector<float> joints(take.joints() * 16);
      const std::span<const uint8_t> first = calls[0].pre_dump("joints");
      if (first.size() != joints.size() * 4) {
        std::fprintf(stderr, "cloth_take: joints dump %zu bytes for %zu joints\n", first.size(), take.joints());
        return 1;
      }
      std::memcpy(joints.data(), first.data(), first.size());
      msm2::cloth::Rig rig(msm2::cloth::lifted(), d, joints.data(), take.joints(),
                           reinterpret_cast<const float*>(calls[0].pre_dump("minst").data()), take.config());
      uint8_t* set = rig.transformSets()[0];
      double worst = 0;
      for (size_t k = 0; k + 1 < calls.size(); k++) {
        const ts::Call& c = calls[k];
        const std::span<const uint8_t> j = c.pre_dump("joints"), filled = c.post_dump("xf");
        const std::span<const uint8_t> next = calls[k + 1].pre_dump("xf");
        if (j.size() != joints.size() * 4 || filled.size() != transforms(set, 0x18).size()) {
          std::fprintf(stderr, "cloth_take: call %zu: joints dump %zu bytes, xf dump %zu bytes for the set's %zu\n", k,
                       j.size(), filled.size(), transforms(set, 0x18).size());
          return 1;
        }
        std::memcpy(joints.data(), j.data(), j.size());
        std::memcpy(rig.record(), c.pre_dump("record").data(), 0x80);
        const float* root = reinterpret_cast<const float*>(c.pre_dump("minst").data());
        take.sources(rig, k);
        rig.step(root, take.dt.at(c.frame));
        const std::span<const uint8_t> ours = transforms(set, 0x18);
        std::vector<uint8_t> keptOurs, kept;
        double far = 0;
        for (size_t t = 0; t < ours.size() / 64; t++) {
          if (!std::memcmp(filled.data() + t * 64, next.data() + t * 64, 64)) {
            keptOurs.insert(keptOurs.end(), ours.begin() + t * 64, ours.begin() + t * 64 + 64);
            kept.insert(kept.end(), next.begin() + t * 64, next.begin() + t * 64 + 64);
            continue;
          }
          const float* a = reinterpret_cast<const float*>(ours.data() + t * 64);
          const float* b = reinterpret_cast<const float*>(next.data() + t * 64);
          double d2 = 0;
          for (int e = 12; e < 15; e++) d2 += std::pow(double(a[e]) - b[e], 2);
          far = std::max(far, std::sqrt(d2));
        }
        ck.eq_bytes(keptOurs, kept, "transforms the step keeps", c.frame);
        ck.eq_bytes(ours, next, "all cloth transforms after the step", c.frame);
        worst = std::max(worst, far);
        if (k % 300 == 0 || k + 2 == calls.size())
          std::printf("  call %zu (frame %llu, dt %.5f): %zu simulated transforms, at most %.4f m from MSM2's\n", k,
                      (unsigned long long)c.frame, take.dt.at(c.frame), ours.size() / 64 - kept.size() / 64, far);
      }
      std::printf("  simulated transforms: at most %.4f m from MSM2's over the take\n", worst);
    }
  return ck.report();
}
