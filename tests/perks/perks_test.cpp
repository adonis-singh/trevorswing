// Host perk set (gta/plugin/src/msm2host/perks.cpp) against the recordings. The hero's component table (dumps
// `ctab` / `comps`, 0x400 entries of {ClassInfo address, component}) must hold exactly the components of the "save"
// preset, and every recorded perk data getter must return the bytes the set builds: 0x15969b0 SwingMomentumBoost
// (trk_bonus), 0x1596290 SwingJumpBoost (fn_1596290), 0x1585840 modifier data (perk_mod), 0x1585f90
// PointLaunchExitSpeed (pl_speedperk), 0x15a13e0 / 0x15a23e0 wings dive boost / steering (ww_perkdata, ww_perkdata2).
#include <cstdio>
#include <cstring>
#include <map>
#include <stdexcept>
#include <tuple>

#include "../state/tree.h"
#include "perks.h"
#include "recording.h"

using namespace msm2host;

namespace {

std::span<const uint8_t> Bytes(const void* p, size_t n) { return {(const uint8_t*)p, n}; }

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  const PerkSet save = PerkSet::parse("save");

  if (PerkSet::parse("").str() != "none" || PerkSet::parse("none,SwingLoop").str() != "SwingLoop" ||
      PerkSet::parse("all,-WingsuitDrag").has(Perk::WingsuitDrag) || !PerkSet::parse("all").has(Perk::TrickCharge) ||
      PerkSet::parse("save,-SwingMomentumBoost2").momentumBonusSum(8) != 0.5f) {
    std::fprintf(stderr, "perk spec parsing broken\n");
    return 1;
  }
  for (const char* bad : {"Nope", "SwingLoop,all", "save,,SwingLoop"}) {
    try {
      PerkSet::parse(bad);
      std::fprintf(stderr, "spec '%s' accepted\n", bad);
      return 1;
    } catch (const std::invalid_argument&) {
    }
  }
  std::printf("save preset: %s\n", save.str().c_str());

  // The table has one entry per class (both SwingMomentumBoost levels share 0xb6b7910); the level count is checked
  // on the tracker's +8 sum, which reads each component once (trk_bonus called from 0xf2fe00 inside trk_update).
  std::map<uint32_t, uint32_t> want;
  for (int i = 0; i < kPerkCount; i++) want[kPerks[i].classInfo] |= save.has(Perk(i));
  const uint32_t momentumLevels = save.has(Perk::SwingMomentumBoost1) + save.has(Perk::SwingMomentumBoost2);

  st::SessionChecks all{"perks"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir, {"zip_launchvel", "HeroStateFall_OnEnter", "HeroStateFall_OnExit", "trk_bonus",
                                         "fn_1596290", "perk_mod", "pl_speedperk", "ww_perkdata", "ww_perkdata2"});
    ts::Checker chk{"perks " + st::session_name(dir)};
    uint64_t nTab = 0, nData = 0;
    for (auto& [id, h] : rec.hooks) {
      std::string label;
      for (auto& d : h.dumps)
        if (d.phase == 0 && (d.label == "ctab" || d.label == "comps")) label = d.label;
      if (label.empty()) continue;
      for (auto& c : rec.calls(h.name)) {
        std::map<uint32_t, uint32_t> got;
        for (auto& [ci, n] : want) got[ci] = 0;
        auto tab = c.pre_dump(label);
        for (size_t o = 0; o + 16 <= tab.size(); o += 16) {
          uint64_t key = st::load<uint64_t>(tab, o), comp = st::load<uint64_t>(tab, o + 8);
          if (comp && key >= rec.image_base && got.count(uint32_t(key - rec.image_base))) got[uint32_t(key - rec.image_base)]++;
        }
        for (auto& [ci, n] : want) chk.eq_u32(got[ci], n, ("components of ClassInfo " + std::to_string(ci)).c_str(), c.frame);
        nTab++;
      }
    }
    if (rec.hook_by_name("trk_bonus")) {
      st::Tree tree(rec, {"trk_bonus"});
      const PerkSet one = PerkSet::parse("none,SwingMomentumBoost1");
      std::map<uint64_t, uint32_t> sums8, sumsC;  // helper calls per frame by the +8 / +0xc sum
      for (auto* b : tree.calls("trk_bonus")) {
        uint64_t ret = st::load<uint64_t>(b->pre_dump("ret")) - rec.image_base;
        (ret >= 0xf2fe00 && ret < 0xf2feda ? sums8 : sumsC)[b->frame]++;
        auto d = b->dump(1, "comp");
        if (!d) continue;
        chk.eq_f32(st::load<float>(*d, 0), one.momentumBonusSum(8), "SwingMomentumBoost BasePercentBoost", b->frame);
        chk.eq_f32(st::load<float>(*d, 4), one.momentumBonusSum(0xc), "SwingMomentumBoost FullPercentBoost", b->frame);
        nData++;
      }
      // Each sum reads every component once, so a frame's helper calls are a multiple of the level count. The
      // recording can stop inside its last frame, between a sum's calls.
      const uint64_t last = rec.frames.back().index;
      for (auto* m : {&sums8, &sumsC})
        for (auto [frame, n] : *m)
          if (frame != last) chk.eq_u32(n % momentumLevels, 0, "SwingMomentumBoost components summed", frame);
    }
    if (rec.hook_by_name("fn_1596290"))
      for (auto& c : rec.calls("fn_1596290")) {
        if (!c.post_regs().rax) continue;
        const float* speed = save.swingJumpSpeed();
        chk.eq_u32(speed != nullptr, 1, "SwingJumpBoostPerk data present", c.frame);
        if (speed) {
          chk.eq_f32(st::load<float>(c.post_dump("perk")), *speed, "SwingJumpBoost SpeedBoostScale", c.frame);
          chk.eq_f32(st::load<float>(c.post_dump("perkm")), save.swingJumpMomentum(), "SwingJumpBoost MomentumBoostScale",
                     c.frame);
        }
        nData++;
      }
    if (rec.hook_by_name("perk_mod"))
      for (auto& c : rec.calls("perk_mod")) {
        auto d = c.pre_dump("data");
        const msm2::abilities::PerkModifier* m = save.slingshotFastCharge();
        if (!m) m = save.chargeJumpFastCharge();
        chk.eq_u32(m != nullptr, 1, "fast charge perk modifier present", c.frame);
        if (m) chk.eq_bytes(Bytes(&m->op, 8), d.subspan(0x20, 8), "perk modifier type and value", c.frame);
        nData++;
      }
    if (rec.hook_by_name("pl_speedperk"))
      for (auto& c : rec.calls("pl_speedperk")) {
        const auto* e = save.exitSpeed();
        chk.eq_u32(e != nullptr, c.post_regs().rax != 0, "PointLaunchExitSpeedPerk present", c.frame);
        if (e && c.post_regs().rax) chk.eq_bytes(Bytes(&e->BaseSpeedBump, 12), c.post_dump("perk").subspan(8, 12),
                                                 "PointLaunchExitSpeed data", c.frame);
        nData++;
      }
    for (auto [hook, ci, n] : {std::tuple{"ww_perkdata", msm2::abilities::kPerkWingsDiveBoost, 0x20u},
                               std::tuple{"ww_perkdata2", msm2::abilities::kPerkWingsSteer, 0xcu}}) {
      if (!rec.hook_by_name(hook)) continue;
      for (auto& c : rec.calls(hook)) {
        chk.eq_bytes(Bytes(save.wingsData(ci).b + 8, n), c.post_dump("pd").subspan(8, n), hook, c.frame);
        nData++;
      }
    }
    std::printf("%s: %llu component tables, %llu perk data reads\n", st::session_name(dir).c_str(),
                (unsigned long long)nTab, (unsigned long long)nData);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
