// Replay of AddFocus / SpendFocus 0x10f1ed0 (port/finisher/focus.cpp) on the take data/recordings/dev/finisher-4 (re/specs/enemyreact/focus.spec):
// the calls of the take (the hits' AddFocus and the finishers' SpendFocus, hook focus_spend: the manager's first 0x120 bytes before and after, the
// amount in xmm1, the flags in r8d). Per call the recorded pre image goes to the port and the bars, the open bar, the used count and the full bars
// (+0xe8..+0x11f) must equal the recorded post image. The config is the install's (LoadFocusConfig), the clock the recorded post stamp (+0xc8).
// Answers the take does not record, so supplied: no rage mode, no perk components, the hero's focus factor 1 (0xbeac40), the engine messages and
// the damage / rage / cooldown component writes (counted, not checked), whether the fight is engaged (no bonus events: +0x128 is read from the image).
// Needs the game files. Usage: finisher_focus_replay <recordings dir> <test set file> [session, default dev/finisher-4]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "msm2/finisher_config.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::finisher;

namespace {
struct Replay final : FocusEnv {
  FocusConfig cfg;
  double clock = 0;
  FocusEvent event[16] = {};
  int posted = 0, damageMods = 0, created = 0, rage = 0, cooldown = 0;
  uint8_t dm[8] = {};
  double Clock() override { return clock; }
  double Clock2() override { return 0; }
  const FocusConfig& Config() override { return cfg; }
  bool RageActive() override { return false; }
  bool PerkBonus(float*) override { return false; }
  bool PerkScale(float*) override { return false; }
  float FocusScale() override { return 1.0f; }
  Obj ResolveDamageMod(uint32_t h) override { return h ? dm : nullptr; }
  Obj CreateDamageMod(uint32_t* h) override { return ++created, *h = 1, dm; }
  void SetDamageMod(Obj, float) override { ++damageMods; }
  void SetRageMeterMultiplier(float) override { ++rage; }
  void SetCooldownRate(float) override { ++cooldown; }
  bool Engaged() override { return false; }
  FocusEvent& Post(uint32_t) override { return event[posted++ & 15] = {}, event[(posted - 1) & 15]; }
  void ActorEvent(uint32_t) override {}
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const std::string dir = std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + (argc > 3 ? argv[3] : "dev/finisher-4");
  const char* game = std::getenv("MSM2_DIR");
  const assets::Archives archives(game ? std::string(game) : std::string(std::getenv("HOME")) + "/Games/MSM2");
  const LoadedFocusConfig loaded = LoadFocusConfig(archives);
  ts::Checker k{"finisher_focus_replay"};
  const ts::Recording rec = ts::Recording::load(dir, {"focus_spend"});
  size_t calls = 0, spends = 0, adds = 0;
  for (const auto& c : rec.calls("focus_spend")) {
    const auto pre = c.pre_dump("mgr"), post = c.post_dump("mgr");
    alignas(16) Focus m = {};
    std::memcpy(m.b, pre.data(), std::min(sizeof m.b, pre.size()));
    Replay r;
    r.cfg = loaded.view();
    r.clock = ts::at<double>(post, Focus::kStamp);
    const float amount = c.pre_regs().xmm_f(1);
    const uint32_t flags = uint32_t(c.pre_regs().r8);
    AddFocus(m, amount, flags, r);
    for (size_t off = Focus::kBars; off + 4 <= 0x120; off += 4)
      if (off != Focus::kStamp && off != Focus::kStamp + 4) k.eq_u32(ts::at<uint32_t>({m.b, sizeof m.b}, off), ts::at<uint32_t>(post, off), "manager after the call", c.frame);
    k.eq_u32(ts::at<uint32_t>({m.b, sizeof m.b}, Focus::kStamp), ts::at<uint32_t>(post, Focus::kStamp), "stamp", c.frame);
    std::fprintf(stderr, "frame %llu amount %g flags %u: bars", (unsigned long long)c.frame, amount, flags);
    for (int b = 0; b < 3; b++) std::fprintf(stderr, " %g", ts::at<float>(post, Focus::kBars + 8 * b));
    std::fprintf(stderr, " full %u open %u, %d messages\n", ts::at<uint32_t>(post, Focus::kFull), ts::at<uint32_t>(post, Focus::kOpen), r.posted);
    (amount < 0 ? spends : adds) += 1;
    ++calls;
  }
  std::fprintf(stderr, "%zu AddFocus calls replayed (%zu gains, %zu spends)\n", calls, adds, spends);
  return k.report();
}
