// What the follow camera does on the recordings, for the host camera: per FollowController::Update 0xf7ee30
// call the mode / override selected (fc_cd10 / fc_d710 results), the pivot mode, the camera config address,
// and the hero state classes SwingCam::Update read that frame (swingcam_states). Prints per-session
// histograms and every mode or override change with the hero state around it.
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <tuple>

#include "inputs.h"

using namespace msm2;
using namespace msm2::camera;

namespace {
std::string hero_state(const camtest::Hook& sc, const camtest::Hook& st, const ts::Recording& rec, const ts::Call& upd) {
  const ts::Call* s = sc.in(rec, upd);
  if (!s) return "-";
  const ts::Call* k = st.in(rec, *s);
  if (!k) return "inactive";
  const ts::Regs& r = k->pre_regs();
  uint32_t hf = ts::at<uint32_t>(k->pre_dump("hflags"), 0);
  std::string o;
  if (r.r14) o += "swing ";
  if (r.r15) o += "jump ";
  if (r.rbx) o += ts::at<uint8_t>(k->pre_dump("fall"), 0) ? "fall_dive " : "fall ";
  if (ts::at<uint64_t>(k->pre_dump("wsg"), 0)) o += "glide ";
  if (r.r13) o += "wallrun_idle ";
  if (r.r12 || r.rsi) o += "corner ";
  if (hf & 4) o += "air ";
  if (hf & (1u << 28)) o += "wingsuit ";
  if (o.empty()) o = "ground ";
  o.pop_back();
  return o;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  std::map<std::tuple<int, int, std::string>, uint64_t> all;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("fc_cd10")) {
      std::printf("  no fc_cd10\n");
      continue;
    }
    camtest::Hook cd{rec, "fc_cd10"}, d7{rec, "fc_d710"}, sc{rec, "swingcam"}, st{rec, "swingcam_states"};
    std::map<std::tuple<int, int, std::string>, uint64_t> hist;  // (mode, override, hero state)
    std::map<int, std::set<uint64_t>> cfgs;
    std::map<int, uint64_t> pivots;
    int prev_mode = -1, prev_ovr = -1;
    std::string prev_hs;
    int printed = 0;
    for (auto& c : rec.calls("fc_update")) {
      auto pre = camtest::load<FollowController>(c.pre_dump("ctrl"));
      const ts::Call* k = cd.in(rec, c);
      const ts::Call* o = d7.in(rec, c);
      if (!k || !o) continue;
      auto ck = camtest::load<FollowController>(k->post_dump("ctrl"));
      auto ok = camtest::load<FollowController>(o->post_dump("ctrl"));
      bool mchg = (k->post_regs().rax & 0xff) != 0, ochg = (o->post_regs().rax & 0xff) != 0;
      int mode = ck.mode, ovr = ok.override;
      std::string hs = hero_state(sc, st, rec, c);
      hist[{mode, ovr, hs}]++;
      all[{mode, ovr, hs}]++;
      cfgs[mode].insert(ck.cfg);
      pivots[pre.pivot_mode]++;
      if ((mchg || ochg || mode != prev_mode || ovr != prev_ovr) && printed < 60) {
        std::printf("  frame %u: mode %d -> %d%s, override %d -> %d%s, hero %s (prev frame %s), cfg %llx h28 %x\n",
                    c.frame, prev_mode, mode, mchg ? " (changed)" : "", prev_ovr, ovr, ochg ? " (changed)" : "",
                    hs.c_str(), prev_hs.c_str(), (unsigned long long)ck.cfg, ck.h_28);
        printed++;
      }
      prev_mode = mode;
      prev_ovr = ovr;
      prev_hs = hs;
    }
    for (auto& [key, n] : hist)
      std::printf("  mode %2d override %d  %-28s %llu\n", std::get<0>(key), std::get<1>(key), std::get<2>(key).c_str(),
                  (unsigned long long)n);
    for (auto& [m, s] : cfgs) {
      std::printf("  mode %d configs:", m);
      for (auto a : s) std::printf(" %llx", (unsigned long long)a);
      std::printf("\n");
    }
    for (auto& [p, n] : pivots) std::printf("  pivot mode %d: %llu\n", p, (unsigned long long)n);
  }
  std::printf("== all sessions\n");
  for (auto& [key, n] : all)
    std::printf("  mode %2d override %d  %-28s %llu\n", std::get<0>(key), std::get<1>(key), std::get<2>(key).c_str(),
                (unsigned long long)n);
  return 0;
}
