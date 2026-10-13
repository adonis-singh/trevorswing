// Replay of the ground generic hit react 0x4b5c70 (msm2::bot::GenericHitReact) on a take recorded with re/specs/enemyreact/fight.spec: each call
// (rq_4b5c70: registers only) and the BotStateHitReactGame params the state's OnEnter got on the same frame (re_hitreactgame's p). The take does not hold
// the slot, so the inputs the function only copies are taken back from the recorded params: the slot's level (+0x50), its +0x13c (+0x4c), the packet's
// HitPauseTime (+0x60), the packet's direction block and tags (+0x24 .. +0x3f, kept only where the function does not write its own), the damager's
// handle. The direction is checked as a unit vector on the ground plane, not against positions. Two inputs are in neither: the slot's hit type (+0x140)
// and whether the move's own react class applied; the port must give the recorded params for one of the hit types 0 .. 5 with the class the take has.
// So this checks the constructor's values, the class crc, the flags and the shake of the take's calls; the exe oracle checks the function.
// Usage: bot_genericreact_replay <take>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>

#include "../common/recording.h"
#include "msm2/bot_react.h"

using namespace msm2;

namespace {
struct Env final : bot::GenericReactEnv {
  std::span<const uint8_t> want;  // the recorded params
  uint8_t got[bot::kHitReactParamsSize] = {};
  bool own = false;
  uint8_t move[0x100] = {}, def[0x200] = {}, cls[0x28] = {}, target[0x110] = {};
  void HitReactInit(uint8_t* p) override { std::memset(p, 0, bot::kHitReactParamsSize), bot::HitReactParamsInit(p); }
  void KnockUpInit(uint8_t*) override { throw std::logic_error("not the air react"); }
  void PacketDirection(uint8_t* block, const uint8_t*) override { std::memcpy(block, want.data() + bot::kHpDir, 0x1c); }
  void Custom(const uint8_t*, uint32_t hash, uint8_t* out) override {
    const size_t off = hash == 0xa0fb18ac ? bot::kHpPause : bot::kHpCustomClass;
    if (ts::at<uint32_t>(want, off)) std::memcpy(out, want.data() + off, 4);
  }
  const uint8_t* Move(uint32_t) override { return move; }
  bool MoveSynced(const uint8_t*) override { return own; }
  const uint8_t* Damager(uint32_t) override { return move; }
  void Position(const uint8_t*, float out[3]) override { out[0] = out[1] = out[2] = 0.0f; }
  void BotPosition(float out[3]) override { std::memcpy(out, want.data() + bot::kHpDir, 12); }  // the recorded direction from a damager at the origin
  const uint8_t* Transform(const uint8_t*) override { return nullptr; }
  const uint8_t* Target() override { return target; }
  bool TargetNearGround(const uint8_t*, float, bool*) override { return false; }
  bool HasClass(uint32_t) override { return true; }
  bool Parry(const uint8_t*, bool*) override { return false; }
  uint64_t Handle(uint32_t) override { return ts::at<uint64_t>(want, bot::kHpDamager); }
  const uint8_t* Mover() override { return nullptr; }
  void MoverVelocity(float[3]) override {}
  float ActorRate() override { return 1.0f; }
  double FrameTime() override { return 0.0; }
  uint32_t Xorshift() override { return 0; }
  bool ConfigFlag() override { return false; }
  void SetState(bool, const uint8_t* p) override { std::memcpy(got, p, sizeof got); }
  void Started(const uint8_t*, uint32_t, uint32_t) override {}
  bool ReleaseHeld() override { return false; }
  void Settled() override {}
  void WallReaction(const uint8_t*, Wall) override {}
  int32_t FlagIndex(uint32_t) override { return -1; }
};
}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return std::fprintf(stderr, "usage: bot_genericreact_replay <take>\n"), 2;
  ts::Checker k{"bot_genericreact_replay"};
  const ts::Recording rec = ts::Recording::load(argv[1], {"rq_4b5c70", "re_hitreactgame"});
  const auto enters = rec.calls("re_hitreactgame");
  int calls = 0;
  for (const ts::Call& c : rec.calls("rq_4b5c70")) {
    const ts::Call* enter = nullptr;
    for (const ts::Call& e : enters)
      if (e.frame == c.frame && c.pre < e.pre && !enter) enter = &e;
    if (!enter) throw std::runtime_error("a 0x4b5c70 call without BotStateHitReactGame's OnEnter on its frame");
    ++calls;
    const auto p = enter->pre_dump("p").first(bot::kHitReactParamsSize);
    k.eq_u32(ts::at<uint32_t>(p, 0), wam::Crc32Name("BotStateHitReactGame"), "the params' state class", c.frame);
    const float dx = ts::at<float>(p, bot::kHpDir), dy = ts::at<float>(p, bot::kHpDir + 4), dz = ts::at<float>(p, bot::kHpDir + 8);
    const bool fromDamager = ts::at<uint32_t>(p, bot::kHpType) == 1;  // the function wrote the direction itself (a slot +0x13c of 1)
    if (fromDamager) k.eq_u32(uint32_t(dy == 0.0f && std::fabs(dx * dx + dz * dz - 1.0f) < 1e-5f), 1, "the direction is a unit vector on the ground plane", c.frame);
    bool matched = false;
    for (uint32_t hitType = 0; hitType < 6 && !matched; ++hitType) {
      Env env;
      env.want = p;
      // The own class: only when the take's class is neither React_Knockback nor React_Knockdown.
      const uint32_t cls = ts::at<uint32_t>(p, bot::kHpClass);
      env.own = cls != bot::kClassReactKnockback && cls != bot::kClassReactKnockdown;
      const uint8_t* defp = env.def;
      const uint8_t* clsp = env.cls;
      std::memcpy(env.move + 0x90, &defp, 8), std::memcpy(env.move + 0x98, &clsp, 8);
      if (env.own) std::memcpy(env.cls + 0x24, &cls, 4);
      uint8_t behavior[0x4c0] = {}, slot[0x2e8] = {};
      std::memcpy(slot + 0x2a4, p.data() + bot::kHpLevel, 4), std::memcpy(slot + 0x13c, p.data() + bot::kHpType, 4), std::memcpy(slot + 0x140, &hitType, 4);
      bot::GenericHitReact(behavior, slot, 0, env);
      // Bytes the constructor does not write hold what the stack had; +5 .. +0x10 are the state change's own (the bot's place, by the take's values).
      bool same = true;
      for (size_t i = 0; i < bot::kHitReactParamsSize; ++i) {
        if ((i >= 5 && i <= 0x10) || (i >= 0x1d && i <= 0x23) || (i >= 0x41 && i <= 0x43) || i >= 0x91) continue;
        same &= env.got[i] == p[i];
      }
      matched = same;
      if (matched) std::printf("frame %llu: class %08x level %d, the slot's hit type %u gives the take's params\n", static_cast<unsigned long long>(c.frame), cls, ts::at<int32_t>(p, bot::kHpLevel), hitType);
    }
    k.eq_u32(matched, 1, "the port gives the recorded params for one hit type", c.frame);
  }
  if (!calls) throw std::runtime_error("the take has no 0x4b5c70 call");
  return k.report();
}
