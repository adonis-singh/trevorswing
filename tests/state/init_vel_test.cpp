// Differential test of swing InitVelocity 0x13371b0: every recorded call is replayed from the driver pre-state,
// the mover and the SwingPointHunter fields it reads; the driver after the call must match (0x730 bytes).
#include "msm2/state_enter.h"
#include "tree.h"

#include <cstring>
#include <vector>

using namespace msm2;
using namespace msm2::state;

namespace {

struct RecordedEnv final : SwingInitVelEnv {
  const st::Node& c;
  explicit RecordedEnv(const st::Node& c) : c(c) {}
  Vec3 MoverVelocity() override { return state::MoverVelocity(st::load<MoverStandard>(pad(c.pre_dump("mover"))), true); }
  void HunterVelOverride(Vec3* v) override {
    auto h = c.pre_dump("hunt");
    if (st::load<uint8_t>(h, 0xc)) *v = st::load<Vec3>(h, 0);
  }
  float HunterCamTurnBlend() override { return st::load<float>(c.pre_dump("hunt"), 0xfb84 - 0xfa78); }

  // The spec dumps the mover up to +0x460; MoverStandard ends at +0x6e0 (fields past +0x450 are not read).
  static std::vector<uint8_t> pad(std::span<const uint8_t> d) {
    std::vector<uint8_t> b(sizeof(MoverStandard));
    std::memcpy(b.data(), d.data(), d.size());
    return b;
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_init_vel"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_init_vel"};
    st::Tree tree(rec, {"fn_13371b0"});
    for (const st::Node* c : tree.calls("fn_13371b0")) {
      SwingLocal s = st::load<SwingLocal>(c->pre_dump("drv"));
      RecordedEnv env(*c);
      SwingInitVelocity(s, env);
      chk.eq_bytes({(const uint8_t*)&s, sizeof s}, c->post_dump("drv"), "driver post-state", c->frame);
    }
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
