// The host's TopCrest request (gta/plugin/src/msm2host/overledge.cpp) over every recorded TransitionWallRunTopCrest
// 0x1129d30 (HTM +0x608): HostOverLedge::topCrest with the .tsol snapshot (TopCrest block, rows, type id) on the
// recorded ledge reference (rdx), speed (xmm2), force (r9b), hero height (tm +0x714) and SSM +0xe38. The hero answers
// (jump button, tracker momentum) come from the recorded callees, which must come in the recorded order with the
// recorded arguments. Checked: the result, the snapshot's block and rows against every recorded read, the release
// blend, the request data (0xb0 bytes but those the constructors leave unwritten) and its state. The tracker setters 0xf332d0 / 0xf32840 / 0xf32890 / 0xf33280
// are not hooked. Sessions recorded without air_crest.spec's crestx hooks are skipped.
//
//   overledge_host <recordings> <testset> <.tsol>
#include <array>
#include <cstring>

#include "../abilities/kids.h"
#include "overledge.h"

using namespace msm2;
using ab::Kids;

namespace {

constexpr uint64_t kTopCrestClass = 0xb25f8c0;  // HeroStateWallRunTopCrest ClassInfo (request rdx)
// The hero's callees, in recorded order. The block and row reads (crestx_cfg, crestx_row) are the snapshot's and the
// request (crestx_req) is HostOverLedge's; those are checked apart.
const std::set<std::string> kKids = {"crestx_pressed", "crestx_mom", "crestx_release", "crestx_consume"};

// The request data with the bytes the constructors leave unwritten (stack contents in the recording) zeroed.
std::array<uint8_t, 0xb0> Written(const void* p) {
  std::array<uint8_t, 0xb0> d;
  std::memcpy(d.data(), p, d.size());
  for (size_t b : {0x1d, 0x1e, 0x1f, 0x20, 0x23, 0x93, 0x9b, 0xab}) d[b] = 0;
  d[0x9a] &= 3;
  return d;
}

struct Hero final : msm2host::OverLedgeHero {
  Kids& k;
  uint8_t e38;
  Hero(Kids& k, uint8_t e38) : k(k), e38(e38) {}

  bool jumpPressed() override {
    auto* q = k.take("crestx_pressed");
    if (!q) return false;
    k.u32(q, 0xd69724b0, uint32_t(q->pre_regs().rdx), "button");
    return q->post_regs().rax & 0xff;
  }
  void consumeJump() override {
    auto* q = k.take("crestx_consume");
    if (q) k.u32(q, 0xd69724b0, uint32_t(q->pre_regs().rdx), "button");
  }
  bool heroE38() override { return e38; }
  float trackerMomentum() override {
    auto* q = k.take("crestx_mom");
    return q ? q->post_regs().xmm_f(0) : 0.0f;
  }
  void releaseBlend(float a, float b) override {
    auto* q = k.take("crestx_release");
    if (!q) return;
    k.f32(q, a, q->pre_regs().xmm_f(1), "a");
    k.f32(q, b, q->pre_regs().xmm_f(2), "b");
  }
  void setF3d0(float) override {}
  void setF3d4(float) override {}
  void setF3d8(float) override {}
  void jumpBlend(float, float) override {}
  float heroGravity() override { throw std::logic_error("TopCrest reads no hero gravity"); }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) return 2;
  ts::set_game_mxcsr();
  const auto tun = msm2host::loadOverLedgeTuning(argv[3]);
  st::SessionChecks all{"overledge_host"};
  int sessions = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    std::set<std::string> keep = kKids;
    keep.insert({"crestx", "crestx_cfg", "crestx_row", "crestx_req"});
    auto rec = ts::Recording::load(dir, keep);
    if (!rec.hook_by_name("crestx")) {
      std::printf("%s: recorded without the crestx hooks, skipped\n", dir.c_str());
      continue;
    }
    sessions++;
    st::Tree tree(rec);
    ts::Checker chk{"overledge_host " + st::session_name(dir)};
    msm2host::HostOverLedge host(*tun);
    int n = 0, requested = 0;
    for (auto* c : tree.calls("crestx")) {
      // The snapshot against every recorded read of the block and the rows (their pointers excluded).
      for (auto* q : c->kids) {
        if (q->name() == "crestx_cfg")
          chk.eq_bytes({reinterpret_cast<const uint8_t*>(&tun->cfg) + 0x10, 0x2c}, q->post_dump("cfg").subspan(0x10),
                       "snapshot TopCrest block", c->frame);
        if (q->name() == "crestx_row") {
          const uint32_t i = uint32_t(q->pre_regs().rdx);
          if (i >= 3) chk.eq_u32(i, 0, "row index past the snapshot", c->frame);
          else
            chk.eq_bytes({reinterpret_cast<const uint8_t*>(&tun->rows[i]) + 8, 0x10}, q->post_dump("row").subspan(8),
                         "snapshot TopCrest row", c->frame);
        }
      }
      Kids k(*c, kKids, chk);
      const state::LedgeRef ref = st::load<state::LedgeRef>(c->pre_dump("ref"));
      Hero hero(k, st::load<uint8_t>(c->pre_dump("e38")));
      const auto& r = c->pre_regs();
      const bool got = host.topCrest(st::load<float>(c->pre_dump("heroy")), ref, r.xmm_f(2), r.r9 & 0xff, hero);
      chk.eq_u32(got, c->post_regs().rax & 0xff, "TopCrest result", c->frame);
      if (got) {
        requested++;
        chk.eq_u32(uint32_t(host.kind()), uint32_t(msm2host::HostOverLedge::Kind::TopCrest), "requested state",
                   c->frame);
        for (auto* q : c->kids)
          if (q->name() == "crestx_req") {
            chk.eq_u32(uint32_t(q->pre_regs().rdx - rec.image_base), uint32_t(kTopCrestClass), "request class",
                       c->frame);
            const auto got = Written(&host.request()), want = Written(q->pre_dump("data").data());
            chk.eq_bytes(got, want, "request data", c->frame);
          }
      }
      k.done();
      n++;
    }
    std::printf("%s: %d TopCrest calls, %d requests\n", dir.c_str(), n, requested);
    all.add(chk, st::session_name(dir));
  }
  if (!sessions) std::printf("overledge_host: no session has the crestx hooks\n");
  return all.report();
}
