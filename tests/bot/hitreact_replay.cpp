// Replay of BotStateHitReactGame (port/bot/hit_react.cpp) on a take recorded with re/specs/enemyreact/fight.spec.
//  - OnEnter 0x843cf0 (re_hitreactgame: the params before; the state, the actor's transform rows and the mover after): the port runs on the recorded
//    params and must give the recorded state's bytes that follow from them: +0x78, the direction +0x84, the scales +0x90 / +0x94, the flags' bytes
//    +0x9c .. +0xa2, the blend +0xa4, +0xb0 .. +0xb8, the height +0xbc, +0xc8, the play time +0xd0, the damager +0xd4, the abort's delay and time
//    +0xe0 / +0xe8, +0xf0 bit 0, and the mover's flag words. READ from the dumps: the params, the bot's place. NOT in the take, so read back from the
//    recorded state and compared with themselves: the instance (+0x60) and its markers (+0x64 .. +0x70), the arc's and the pause's handles, the
//    direction tag, the early transition's, the re-react's and the breakout's times, the mover manager's +0xd98, the speed. TRIED over their two
//    values: the bot hit-paused at the entry (the blend), the clip longer than the play time (+0xd0). An entry with a Distance (the clip's root
//    travel would be read) is counted, not replayed.
//  - Update 0x3300690 (ru_hitreactgame: dt in xmm1, the state before and after): the Update writes the state's clock alone (+0xb8, not for a
//    hit-paused bot: TRIED); the step goes to vf21 and the clip's root block is in no take, so the motion is NOT replayed here (the oracle has it).
//  - OnExit 0x32ff920 (rx_hitreactgame: the state): how long each reaction lasted and which of vf7's ends its state shows.
// Usage: bot_hitreact_replay <take>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <utility>

#include "../common/recording.h"
#include "msm2/bot_react.h"
#include "msm2/wam_graph.h"

using namespace msm2;

namespace {
template <class T> T at(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
struct Env final : bot::HitReactEnv {
  const uint8_t* post = nullptr;  // the recorded state after
  uint8_t xf[0x90] = {}, target[0x120] = {}, mover[0x780] = {}, manager[0xdb0] = {}, inst[0x410] = {}, root[0x78] = {};
  bool paused = false, rootAsked = false;
  void Note(uint32_t, uint32_t) override {}
  uint32_t DamagerId(uint64_t) override { return 0; }
  uint8_t* Target() override { return target; }
  void AbortOn(uint32_t) override {}
  float Speed() override { return at<float>(post, bot::kHrSpeed); }
  bool Anim() override { return true; }
  bool Movable() override { return true; }
  void SetFloat(uint32_t, float) override {}
  uint32_t Tag(uint32_t) override { return at<uint32_t>(post, bot::kHrDirTag); }
  uint8_t* Instance(int32_t handle) override { return handle > 0 ? inst : nullptr; }
  void Turn(const float*, const uint8_t*) override {}
  void TurnByTag(const float*, uint32_t) override {}
  void StartAt(const uint8_t*, float) override {}
  float EventOf(const uint8_t*, uint32_t event) override {
    return at<float>(post, event == bot::kEventAllowEarlyTransition ? bot::kHrEarly : event == bot::kEventAnimReReact ? bot::kHrReReact : bot::kHrBreakout);
  }
  float Marker(const uint8_t*, uint32_t event) override {
    return at<float>(post, event == bot::kEventScaleTranslationOn ? bot::kHrScaleOn : event == bot::kEventScaleTranslationOff ? bot::kHrScaleOff
                               : event == bot::kEventScaleRotationOn ? bot::kHrTurnOn : bot::kHrTurnOff);
  }
  void RootBetween(const uint8_t*, float, float, float out[3]) override { rootAsked = true, out[0] = out[1] = out[2] = 0.0f; }
  const uint8_t* Transform() override { return xf; }
  uint8_t* Mover() override { return mover; }
  void BotPosition(float out[3]) override { std::memcpy(out, xf + 0x30, 12); }
  bool ArcWanted(const uint8_t*) override { return at<uint32_t>(post, bot::kHrArc) != 0; }
  uint32_t AddArc(int32_t, float, float, float, bool) override { return at<uint32_t>(post, bot::kHrArc); }
  uint32_t HitPause(float, const float*) override { return at<uint32_t>(post, bot::kHrPause); }
  bool Machine() override { return true; }
  void PauseShare(uint64_t) override {}
  bool HitPaused() override { return paused; }
  float EventTime(uint32_t) override { return 0.0f; }
  void SetTime(float) override {}
  int32_t Playing() override { return at<int32_t>(post, bot::kHrAnim); }
  void Request(uint8_t* st, uint32_t, float) override { std::memcpy(st + bot::kHrAnim, post + bot::kHrAnim, 0x14); }
  uint8_t* Manager() override { return manager; }
  void RootAll(float out[3]) override { out[0] = out[1] = out[2] = 0.0f; }
  void LiftFeet(const float*) override {}
  const uint8_t* RootBlock() override { return root; }
  bool ArcStep(float*) override { return false; }
  void FaceTarget(const float*, float out[3]) override { out[0] = out[1] = out[2] = 0.0f; }
  void Face(float*, const float*, float, float) override {}
  void Move(const float*, const float*, float) override {}
  void SetSpeed(float) override {}
  double Now() override { return 0.0; }
  bool Breakout() override { return false; }
  bool ClipOver() override { return false; }
  double Clock() override { return 0.0; }
};
}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return std::fprintf(stderr, "usage: bot_hitreact_replay <take>\n"), 2;
  ts::Checker k{"bot_hitreact_replay"};
  const ts::Recording rec = ts::Recording::load(argv[1], {"re_hitreactgame", "ru_hitreactgame", "rx_hitreactgame"});
  const std::vector<ts::Call> exits = rec.calls("rx_hitreactgame");

  int enters = 0, entersRoot = 0, entersPaused = 0, cut = 0;
  for (const ts::Call& c : rec.calls("re_hitreactgame")) {
    const auto p = c.pre_dump("p").first(bot::kHitReactParamsSize);
    const auto post = c.post_dump("st");
    const auto mv = c.post_dump("mv");
    const uint32_t flags = at<uint32_t>(p.data(), bot::kHpFlags);
    bool matched = false, root = false;
    uint8_t st[bot::kHitReactStateSize];
    Env env;
    // Tried: the bot hit-paused at the entry or not; the clip longer than the play time or not.
    for (int paused = 0; paused < 2 && !matched; ++paused)
      for (int longer = 0; longer < 2 && !matched; ++longer) {
        env = Env();
        env.post = post.data(), env.paused = paused;
        std::memcpy(env.xf, c.post_dump("xf").data(), 0x40);
        for (size_t off = 0x70; off < 0x7c; off += 4) std::memcpy(env.xf + off, "\0\0\x80\x3f", 4);  // the scale is not in the dump: 1
        std::memcpy(env.mover, mv.data(), sizeof env.mover);
        // The mover's flag words before the entry are not in the take: the bits the entry clears are set, the one it sets is cleared.
        const uint32_t w154 = at<uint32_t>(mv.data(), 0x154) | 0x11c00u, w77c = at<uint32_t>(mv.data(), 0x77c) & ~0x10000000u;
        std::memcpy(env.mover + 0x154, &w154, 4), std::memcpy(env.mover + 0x77c, &w77c, 4);
        std::memcpy(env.manager + 0xd98, post.data() + bot::kHrLift, 4);
        const float length = longer ? 1e9f : 0.0f;
        std::memcpy(env.inst + 0x400, &length, 4);
        std::memcpy(st, post.data(), sizeof st);
        // What the entry always writes is wiped first (the padding and the handles it writes only with their flags stay).
        for (const auto& [lo, hi] : {std::pair<size_t, size_t>{0x78, 0x79}, {0x84, 0xa3}, {0xa4, 0xcc}, {0xd0, 0xe4}, {0xe8, 0xf0}}) std::memset(st + lo, 0xaa, hi - lo);
        st[bot::kHrFlagsF0] ^= 1;
        bot::HitReactEnter(st, p.data(), env);
        root = env.rootAsked;
        matched = !std::memcmp(st + 0x60, post.data() + 0x60, 0xf1 - 0x60);
        if (matched) entersPaused += paused, cut += at<float>(st, bot::kHrEnd) > 0.0f;
      }
    if (root) {
      ++entersRoot;
      continue;
    }
    ++enters;
    k.eq_u32(matched, 1, "OnEnter: the port gives the recorded state", c.frame);
    if (!matched) k.eq_bytes({st + 0x60, 0xf1 - 0x60}, {post.data() + 0x60, 0xf1 - 0x60}, "OnEnter: the state", c.frame);
    // The mover's words: what the entry writes is in the recorded ones.
    const uint32_t want154 = (flags & 8) ? 0x10000u : 0x11c00u;
    k.eq_u32(at<uint32_t>(mv.data(), 0x154) & want154, 0, "OnEnter: mover +0x154's cleared bits", c.frame);
    k.eq_u32(at<uint32_t>(mv.data(), 0x77c) & 0x10000000u, 0x10000000u, "OnEnter: mover +0x77c bit 28", c.frame);
    k.eq_u32(at<uint32_t>(env.target, 0x10c), 0x40, "OnEnter: the WAMTarget's bit 6", c.frame);
    k.eq_u32(at<uint32_t>(p.data(), 0), wam::Crc32Name("BotStateHitReactGame"), "the params' state class", c.frame);
    // The exit of this entry: the next rx record with the same anim instance.
    const ts::Call* exit = nullptr;
    for (const ts::Call& x : exits)
      if (!exit && x.frame >= c.frame && at<int32_t>(x.pre_dump("st").data(), bot::kHrAnim) == at<int32_t>(post.data(), bot::kHrAnim)) exit = &x;
    std::printf("frame %llu: OnEnter class %08x custom %08x level %d flags %05x / %x pause %.3f blend %.3f -> %.3f start %.3f play %.3f (+0xd0 %.3f) lengths %.3f / "
                "%.3f Distance %.2f scale %.2f abort %d; markers %.3f .. %.3f, early %.3f, re-react %.3f, breakout %.3f, arc %x",
                static_cast<unsigned long long>(c.frame), at<uint32_t>(p.data(), bot::kHpClass), at<uint32_t>(p.data(), bot::kHpCustomClass),
                at<int32_t>(p.data(), bot::kHpLevel), flags, at<uint32_t>(p.data(), bot::kHpFlags84), at<float>(p.data(), bot::kHpPause),
                at<float>(p.data(), bot::kHpShake), at<float>(post.data(), bot::kHrBlend), at<float>(p.data(), bot::kHpStartTime),
                at<float>(p.data(), bot::kHpPlayTime), at<float>(post.data(), bot::kHrEnd), at<float>(p.data(), bot::kHpLength),
                at<float>(p.data(), bot::kHpLength + 4), at<float>(p.data(), bot::kHpDistance), at<float>(p.data(), bot::kHpScale), p[bot::kHpAbort],
                at<float>(post.data(), bot::kHrScaleOn), at<float>(post.data(), bot::kHrScaleOff), at<float>(post.data(), bot::kHrEarly),
                at<float>(post.data(), bot::kHrReReact), at<float>(post.data(), bot::kHrBreakout), at<uint32_t>(post.data(), bot::kHrArc));
    if (exit) {
      const auto xs = exit->pre_dump("st");
      std::printf("; exit %llu frames later: clock %.3f s, over %d, ended %d, re-reacted %d\n", static_cast<unsigned long long>(exit->frame - c.frame),
                  at<float>(xs.data(), bot::kHrClock), xs[bot::kHrOver], xs[bot::kHrEnded], xs[bot::kHrReReacted]);
    } else {
      std::printf("; no exit in the take\n");
    }
  }

  int updates = 0, pausedN = 0, unexplained = 0;
  for (const ts::Call& c : rec.calls("ru_hitreactgame")) {
    const auto pre = c.pre_dump("st");
    const auto post = c.post_dump("st");
    const float dt = c.pre_regs().xmm_f(1);
    ++updates;
    bool matched = false;
    for (int paused = 0; paused < 2 && !matched; ++paused) {
      Env env;
      env.post = post.data(), env.paused = paused;
      std::memcpy(env.xf, c.pre_dump("xf").data(), 0x40);
      const float length = 1.0f;
      std::memcpy(env.inst + 0x400, &length, 4);
      uint8_t st[bot::kHitReactStateSize];
      std::memcpy(st, pre.data(), sizeof st);
      bot::HitReactUpdate(st, dt, env);
      matched = !std::memcmp(st + 0x60, post.data() + 0x60, 0xf1 - 0x60);
      if (matched) pausedN += paused;
    }
    k.eq_u32(matched, 1, "Update: the port gives the recorded state", c.frame);
    unexplained += !matched;
  }
  if (!enters && !entersRoot && !updates) throw std::runtime_error("the take has no BotStateHitReactGame record");
  std::printf("%s: OnEnter %d replayed (%d explained as hit-paused, %d with the clip cut to the play time; %d with a Distance: not replayed); Update %d "
              "replayed (%d hit-paused), %d not explained\n",
              argv[1], enters, entersPaused, cut, entersRoot, updates, pausedN, unexplained);
  return k.report();
}
