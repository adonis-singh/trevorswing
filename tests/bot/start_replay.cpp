// Replay of the synced reaction's start (0x4ba8e0, msm2::bot::SyncedStart) and the generic death's dead test (0x4bc180, msm2::bot::GenericDeathDue) on a take
// recorded with re/specs/enemyreact/kill.spec (dev/kill-1: one synced start on a living hunter, one generic death probe that leaves it).
//  - bot_syncstart: the port runs on the recorded slot and node def. Its env answers from the take: the manager is the hero's image of that frame's sam_solve
//    (its mode +0xbc0, its damage hash through ManagerAction, the bot among its participants, the bot's guest class through ManagerClass); a plug's connection
//    is the hunter's react graph's (the plug ids of the recorded node def); the stay-out test is msm2::bot::Unsynced on the bot's WAMTarget (wt_upd of that
//    frame), its Health (the dead test), the manager and the participant's flags. NOT in the take, answered as said: the move (an image with no flag set: a
//    ground move, AllowUnsyncedDeathReaction on), the packet's custom data 0x96f689f2 (none), the bot's graph has the class (yes).
//    Checked: the result (post al), and for a start the params BotStateSyncedHitReact's OnEnter got on that frame (re_syncedhitreact: the guest class +0x30, the
//    air mode +0x40, +0x46, +0x4a).
//  - bot_death: GenericDeathDue on the dl argument and the recorded Health against the result: not due, the function answered 0.
// Usage: bot_start_replay <session dir> <react graph .twam>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include "../common/recording.h"
#include "msm2/bot_react.h"

using namespace msm2;

namespace {
constexpr uint64_t kHunterGraph = 0x8354eb3574d2f8fcull;  // Enm_kraven_melee_reacts.botreact.nodegraph

std::vector<uint8_t> ReadFile(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) throw std::runtime_error("cannot read " + p);
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

struct TakeEnv final : bot::SyncedStartEnv {
  const wam::Graph& graph;
  std::span<const uint8_t> manager, target, health;
  uint32_t bot = 0;
  uint8_t move[0x200] = {}, def[0x300] = {}, app[0x30] = {};
  uint8_t params[bot::kSyncedParamsSize] = {};
  bool started = false, asked = false, followUp = false;
  explicit TakeEnv(const wam::Graph& g) : graph(g) {
    const uint8_t* d = def;
    const uint8_t* a = app;
    std::memcpy(move + 0x90, &d, 8);
    std::memcpy(def + 0x268 + 0x28, &a, 8);
    app[0x28] = 1;
  }
  uint32_t participantFlags() const {
    for (int32_t i = 0; i < ts::at<int32_t>(manager, 0xa18); ++i)
      if (ts::at<uint32_t>(manager, 0x4c + 0x344 * size_t(i)) == bot) return ts::at<uint32_t>(manager, 0x4c + 0x344 * size_t(i) + 0x340);
    return 0;
  }
  const uint8_t* DamagerManager(const uint8_t*) override { return manager.empty() ? nullptr : manager.data(); }
  bool Guest(const uint8_t* m) override {  // 0x36a0db0: a participant of the manager
    for (int32_t i = 0; i < ts::at<int32_t>(manager, 0xa18); ++i)
      if (ts::at<uint32_t>(manager, 0x4c + 0x344 * size_t(i)) == bot) return m == manager.data();
    return false;
  }
  bool ManagerAction(const uint8_t* m, uint32_t hash) override { return bot::ManagerAction(m, hash); }
  bool Connected(const uint8_t* plug) override {
    uint64_t id;
    std::memcpy(&id, plug + 8, 8);
    for (const auto& [from, to] : graph.conns)
      if (id && from == id) return followUp = true;
    return false;
  }
  bool Unsynced(uint32_t, const uint8_t* m) override {
    asked = true;
    bot::UnsyncedIn in;
    in.move = move;
    in.synced = app;
    in.target = target.data();
    in.dead = bot::GenericDeathDue(false, ts::at<float>(health, 0xd0), 0);
    in.manager = m;
    in.guest = true;
    in.guestFlag20 = (participantFlags() & 0x20) != 0;
    return bot::Unsynced(in);
  }
  void ParamsInit(uint8_t* p) override { std::memset(p, 0, bot::kSyncedParamsSize); }
  uint64_t DamagerHandle(const uint8_t*) override { return 0; }
  uint32_t ManagerClass(const uint8_t* m) override { return bot::ManagerClass(m, bot); }
  bool HasClass(uint32_t) override { return true; }
  bool Custom(const uint8_t*, uint32_t, uint8_t*, uint32_t) override { return false; }
  const uint8_t* Move(uint32_t) override { return move; }
  void SetState(const uint8_t* p) override { std::memcpy(params, p, sizeof params), started = true; }
  void Started(const uint8_t*, uint32_t, uint8_t) override {}
  void WallReaction(const uint8_t*, uint64_t, bool) override {}
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc != 3) return std::fprintf(stderr, "usage: bot_start_replay <session dir> <react graph .twam>\n"), 2;
  ts::Checker k{"bot_start_replay"};
  const wam::Graph g(ReadFile(argv[2]), kHunterGraph);
  const ts::Recording rec = ts::Recording::load(argv[1], {"bot_syncstart", "bot_death", "re_syncedhitreact", "sam_solve", "wt_upd"});
  const auto solves = rec.calls("sam_solve"), targets = rec.calls("wt_upd"), enters = rec.calls("re_syncedhitreact");
  int starts = 0, started = 0, asked = 0, followUps = 0, deaths = 0, due = 0;
  for (const ts::Call& c : rec.calls("bot_syncstart")) {
    ++starts;
    const auto slot = c.pre_dump("slot"), node = c.pre_dump("node");
    TakeEnv env(g);
    env.bot = ts::at<uint32_t>(slot, 0x2c);
    env.health = c.pre_dump("health");
    // The hero's manager: the last solve of this frame before the start (the one that holds the slot's damager as its first participant).
    for (const ts::Call& s : solves)
      if (s.frame == c.frame && s.pre < c.pre && ts::at<uint32_t>(s.pre_dump("mgr"), 0x4c) == ts::at<uint32_t>(slot, 0x298)) env.manager = s.post_dump("mgr");
    // The bot's WAMTarget of this frame: the one whose actor is the Health's (+0x10).
    for (const ts::Call& t : targets)
      if (t.frame == c.frame && ts::at<uint64_t>(t.pre_dump("c"), 0x10) == ts::at<uint64_t>(env.health, 0x10)) env.target = t.pre_dump("c");
    if (env.target.empty()) {
      std::printf("frame %llu: no wt_upd of the bot\n", (unsigned long long)c.frame);
      k.eq_u32(0, 1, "the bot's WAMTarget recorded", c.frame);
      continue;
    }
    bool generic = false;
    const bool got = bot::SyncedStart(slot.data(), uint32_t(c.pre_regs().r8), node.data(), &generic, env);
    const bool want = (c.post_regs().rax & 0xff) != 0;
    k.eq_u32(got, want, "0x4ba8e0's result", c.frame);
    asked += env.asked, followUps += env.followUp;
    if (!got || !want) continue;
    ++started;
    const ts::Call* enter = nullptr;
    for (const ts::Call& e : enters)
      if (e.frame == c.frame && c.post < e.pre && !enter) enter = &e;
    if (!enter) {
      k.eq_u32(0, 1, "BotStateSyncedHitReact entered on the start's frame", c.frame);
      continue;
    }
    const auto p = enter->pre_dump("p");
    k.eq_u32(ts::at<uint32_t>(p, 0), 0xc294e5d3u, "the params' state class", c.frame);
    k.eq_u32(ts::at<uint32_t>({env.params, sizeof env.params}, bot::kSpClass), ts::at<uint32_t>(p, bot::kSpClass), "params +0x30 (the guest class)", c.frame);
    k.eq_u32(ts::at<uint32_t>({env.params, sizeof env.params}, bot::kSpAirMode), ts::at<uint32_t>(p, bot::kSpAirMode), "params +0x40 (the air mode)", c.frame);
    k.eq_u32(env.params[bot::kSpWallOff], p[bot::kSpWallOff], "params +0x46", c.frame);
    k.eq_u32(env.params[bot::kSpFlag4a], p[bot::kSpFlag4a], "params +0x4a", c.frame);
  }
  for (const ts::Call& c : rec.calls("bot_death")) {
    ++deaths;
    const auto health = c.pre_dump("health");
    const bool d = bot::GenericDeathDue((c.pre_regs().rdx & 0xff) != 0, ts::at<float>(health, 0xd0), health[0x100]);
    due += d;
    // A due death can still leave by the function's other early outs (the behavior's +0x498 bit 2, an attached bot): only "not due" fixes the result.
    if (!d) k.eq_u32(uint32_t(c.post_regs().rax & 0xff), 0, "0x4bc180's result for a bot that is not due", c.frame);
  }
  std::printf("bot_start_replay: %d starts (%d started, %d asked the stay-out test, %d with a follow-up), %d generic deaths (%d due)\n", starts, started, asked,
              followUps, deaths, due);
  if (!starts || !deaths) k.eq_u32(0, 1, "the take has a synced start and a generic death call", 0);
  return k.report();
}
