// FollowController mode selection 0xf7cd10 (fc_cd10) with the mode change 0xf7da10: recorded pre controller, dt
// (xmm1) and hold (r8b) in, with the engine reads of the mid-function hooks inside the call (ms_a: macro bits,
// tracker, state and drag queries; ms_b: aim / transition / weapon / config manager queries and the config
// holder; ms_vol: camera volume config; ms_wpn: weapon vf 0x428) and the blend table (ms_bd / ms_be, the first
// recorded); return value and the whole controller compared bit for bit with the post state.
#include <cstdio>
#include <map>

#include "camera_common.h"
#include "msm2/camera.h"

using namespace msm2;
using namespace msm2::camera;

namespace {

const ts::Call* inner(const ts::Recording& rec, const camtest::Nested& n, const ts::Call& outer) {
  for (auto& [i, k] : n.all_inside(rec, outer))
    if (k->pre->tid == outer.pre->tid) return k;
  return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker total{"modesel"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("ms_a")) {
      std::printf("  no mode selection hooks in this session\n");
      rc = 1;
      continue;
    }
    const bool has_wpn = rec.hook_by_name("ms_wpn") != nullptr;
    auto sel = rec.calls("fc_cd10"), a = rec.calls("ms_a"), b = rec.calls("ms_b"), vol = rec.calls("ms_vol"),
         bd = rec.calls("ms_bd"), be = rec.calls("ms_be");
    std::vector<ts::Call> wpn = has_wpn ? rec.calls("ms_wpn") : std::vector<ts::Call>{};
    auto n_a = camtest::nested(rec, a), n_b = camtest::nested(rec, b), n_vol = camtest::nested(rec, vol),
         n_wpn = camtest::nested(rec, wpn);
    // The blend table: the first mode change's data and entries.
    ModeBlendTable table{};
    const ModeBlendTable* blend = nullptr;
    if (!bd.empty()) {
      const ts::Call& d = bd.front();
      auto dump = d.pre_dump("d");
      table.gain = ts::at<float>(dump, 0x38);
      table.damp = ts::at<float>(dump, 0x3c);
      table.speed = ts::at<float>(dump, 0x40);
      const uint32_t n = ts::at<uint32_t>(dump, 0x50);
      size_t from = camtest::pre_index(rec, d);
      for (auto& e : be)
        if (table.e.size() < n && camtest::pre_index(rec, e) > from) table.e.push_back(camtest::load<ModeBlend>(e.pre_dump("e")));
      if (table.e.size() != n) {
        std::fprintf(stderr, "blend table: %zu of %u entries recorded\n", table.e.size(), n);
        return 1;
      }
      blend = &table;
    }
    ts::Checker chk{"modesel"};
    std::map<std::pair<int32_t, int32_t>, uint64_t> changes;
    uint64_t latch = 0;
    for (auto& c : sel) {
      const ts::Regs& r = c.pre_regs();
      auto ctrl = camtest::load<FollowController>(c.pre_dump("ctrl"));
      const ts::Call* ka = inner(rec, n_a, c);
      const ts::Call* kb = inner(rec, n_b, c);
      ModeSelectGame g{};
      const ts::Regs& ra = ka->pre_regs();
      auto sa = ka->pre_dump("s");
      auto a0 = ka->pre_dump("a0");
      g.macro = ts::at<uint32_t>(ka->pre_dump("mac"), 0);
      g.indoor = sa[5] != 0;
      g.trk_3ec = (ra.r15 & 0xff) != 0;
      g.trk_3f0 = (ra.r14 & 0xff) != 0;
      g.state_8 = (ra.rdi & 0xff) != 0;
      g.trk_770 = sa[0xf];
      g.drag = a0[0] ? 1 : a0[0x18] ? 2 : 0;
      const ts::Regs& rb = kb->pre_regs();
      auto sb = kb->pre_dump("s");
      g.aim = (rb.rbp & 0xff) != 0;
      g.transition = (rb.r14 & 0xff) != 0;
      g.weapon_a = (rb.r13 & 0xff) != 0;
      g.cfg_554 = sb[0xd] != 0;
      g.weapon_b = sb[0xe] != 0;
      g.weapon = rb.r15 != 0;
      g.anim = ts::at<uint32_t>(sb, 0x10);
      auto holder = kb->pre_dump("h");
      g.holder = reinterpret_cast<const uint64_t*>(holder.data());
      g.default_cfg = rec.image_base + 0xb1f6c40;
      g.blend = blend;
      if (const ts::Call* k = inner(rec, n_vol, c)) g.volume = k->pre_regs().rax != 0;
      // Without ms_wpn (sessions before it) the weapon test is false: it would have picked mode 0x14.
      if (const ts::Call* k = inner(rec, n_wpn, c)) g.weapon_aim = (k->pre_regs().rax & 0xff) != 0;
      const int32_t from = ctrl.mode;
      bool ret = FollowController_ModeSelect(ctrl, r.xmm_f(1), (r.r8 & 0xff) != 0, g);
      if (ret) changes[{from, ctrl.mode}]++;
      latch += ctrl.eb9;
      bool want = (c.post_regs().rax & 0xff) != 0;
      chk.checked++;
      if (ret != want) {
        chk.failed++;
        if (chk.failed <= 10)
          std::printf("  frame %llu: returned %d, game %d\n", (unsigned long long)c.frame, ret, want);
      }
      camtest::eq_words(chk, ctrl, camtest::load<FollowController>(c.post_dump("ctrl")), "ctrl", c.frame);
    }
    std::printf("  %zu selections (%llu with the airborne latch), blend table %s (%zu entries), changes:", sel.size(),
                (unsigned long long)latch, blend ? "recorded" : "absent", table.e.size());
    for (auto& [k, n] : changes) std::printf(" %d->%d x%llu", k.first, k.second, (unsigned long long)n);
    std::printf("\n");
    chk.report();
    total.checked += chk.checked;
    total.failed += chk.failed;
    if (chk.failed) rc = 1;
  }
  std::printf("== total\n");
  total.report();
  return rc;
}
