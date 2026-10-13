// Replay of BotStateKnockUp (port/bot/knock_up.cpp) on a take recorded with re/specs/enemyreact/fight.spec.
//  - OnEnter 0x8484f0 (re_knockup: the params before, the state, the actor's transform rows and the mover after): the port runs on the recorded
//    params and must give the recorded state's +0x78 .. +0x16c and the mover's two flag words. Read from the dumps: the params, the forward row, the
//    place. NOT in the take, so read back from the recorded state and compared with themselves: the anim instance (+0x60), the communicator's, the
//    AirCombatMotion's and the base's handles (+0x110, +0x114, +0x11c), the peak event's time (+0x120), the phase's clock (+0x108), the facing
//    (+0x148) unless params +0x89 bit 1 makes it the forward, an AirLauncherDamageModifier's time (taken when +0xdc is not the params'). The
//    transform's scale is not in the 0x40 bytes dumped: taken as 1. An entry whose flags would read the clip's root travel is counted, not replayed.
//  - Update 0x8497e0 (ru_knockup: dt in xmm1, the state and the mover before, the state after): the port runs on the recorded state and mover and
//    must give the recorded state's params, phase, times left, gravities, velocities. Three answers are not in the take and are TRIED over their few
//    values, the first that gives the recorded state counted: the bot hit-paused or not, the communicator's state (none, 2, 4), the setting
//    0x2daf300 at its two ends (the descent's step is dt or dt / 2). Not compared: the facing when the clip turns it, the pull's height, the loop's
//    instance. Frames where the AirCombatMotion may give the height (flag 0x40 with a handle) are replayed on a take that holds ku_airstep
//    (re/specs/enemyreact/knockup_env.spec: 0xfaa950's answer and height step, the call inside the Update by its thread and time) and counted apart
//    on a take without it; frames where the clip's root gives the travel are counted apart.
// Usage: bot_knockup_replay <take>
#include <cstdio>
#include <cstring>
#include <stdexcept>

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
struct Env final : bot::KnockUpEnv {
  const uint8_t* post = nullptr;  // the recorded state after
  uint8_t xf[0x90] = {}, comm[0x90] = {}, target[0x120] = {}, modifier[0x80] = {}, mover[0x780] = {}, root[0x78] = {}, inst[0x410] = {};
  bool hasModifier = false, paused = false, enter = false, rootAsked = false, airAnswer = false;
  float airStep = 0.0f;  // 0xfaa950's answer and its height step (ku_airstep)
  float setting = 1.0f;
  void Note(uint32_t, uint32_t) override {}
  float Clock(uint8_t) override { return at<float>(post, bot::kKuPhase + 4); }
  void BotPosition(float out[3]) override { std::memcpy(out, xf + 0x30, 12); }
  const uint8_t* Transform() override { return xf; }
  uint32_t AirMotionHandle() override { return at<uint32_t>(post, bot::kKuAir); }
  uint8_t* AirMotion() override { return nullptr; }
  const uint8_t* LauncherModifier() override { return hasModifier ? modifier : nullptr; }
  uint8_t* AddCommunicator() override { return comm; }
  uint8_t* Communicator() override { return comm; }
  uint8_t* Target() override { return target; }
  void SetTag(uint32_t, uint32_t) override {}
  int32_t Request(uint32_t, float) override { return at<int32_t>(post, bot::kKuAnim); }
  float EventTime(uint32_t event) override { return event == bot::kEventKnockUpPeak ? at<float>(post, bot::kKuEvent) : 0.0f; }
  void SetTime(float) override {}
  int32_t Playing() override { return at<int32_t>(post, bot::kKuAnim); }
  void PauseShare() override {}
  uint8_t* Instance(int32_t) override { return enter ? inst : nullptr; }
  void ClipFacing(const float*, const uint8_t*, float out[3]) override { std::memcpy(out, post + bot::kKuFacing, 12); }
  bool Movable() override { return false; }
  bool HitReact() override { return false; }
  uint32_t DamagerId() override { return 0; }
  uint8_t* Mover() override { return mover; }
  float AnimTime() override { return 0.0f; }
  float AnimEnd() override { return 0.0f; }
  void RootBetween(float, float, float out[3]) override { rootAsked = true, out[0] = out[1] = out[2] = 0.0f; }
  bool Shader() override { return false; }
  void ApplyShader(uint64_t, float, float) override {}
  bool MoverBase(uint32_t* handle) override { return *handle = at<uint32_t>(post, bot::kKuBase), *handle != 0; }
  bool Machine() override { return false; }
  bool HitPaused() override { return paused; }
  void Paused(float) override {}
  float DamagerTime() override { return 1.0f; }
  int32_t RequestLoop(uint32_t) override { return at<int32_t>(post, bot::kKuLoop); }
  uint32_t Xorshift() override { return 0; }
  float Setting() override { return setting; }
  bool Floating() override { return false; }
  bool AirMotionStep(float* dy) override {
    if (airAnswer) *dy = airStep;
    return airAnswer;
  }
  const uint8_t* RootBlock() override { return root; }
  bool Damager() override { return false; }
  void DamagerPosition(float[3]) override {}
  bool Cushion(float[3], float) override { return false; }
  float Speed() override { return 2.0f; }
  void Move(const float*, const float*, float, bool) override {}
  const uint8_t* Other(uint32_t) override { return nullptr; }
  bool Carrier(uint32_t*) override { return false; }
  void MoverVelocity(float out[3]) override { out[0] = out[1] = out[2] = 0.0f; }
  void Impact(const uint8_t*, const float*, uint32_t) override {}
  double Now() override { return 0.0; }
  void SetRate(float) override {}
  void World(std::span<const uint8_t> rows, std::span<const uint8_t> mv) {
    std::memcpy(xf, rows.data(), 0x40);
    for (size_t off : {0x70, 0x74, 0x78}) std::memcpy(xf + off, "\x00\x00\x80\x3f", 4);  // the scale is not in the dump: 1
    std::memcpy(mover, mv.data(), sizeof mover);
    std::memcpy(root + 0x10, "\x00\x00\x80\x3f", 4);  // no turn
  }
};
// The state's bytes [from, to) the same in both, but for the ranges left out.
bool Same(const uint8_t* a, const uint8_t* b, size_t from, size_t to, std::initializer_list<std::pair<size_t, size_t>> skip) {
  for (size_t i = from; i < to; ++i) {
    bool out = false;
    for (const auto& [lo, hi] : skip) out |= i >= lo && i < hi;
    if (!out && a[i] != b[i]) return false;
  }
  return true;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return std::fprintf(stderr, "usage: bot_knockup_replay <take>\n"), 2;
  ts::Checker k{"bot_knockup_replay"};
  const ts::Recording rec = ts::Recording::load(argv[1], {"re_knockup", "ru_knockup", "ku_airstep"});
  std::vector<ts::Call> airSteps;
  bool hasAirSteps = false;
  for (const auto& [id, hook] : rec.hooks)
    if (hook.name == "ku_airstep") hasAirSteps = true, airSteps = rec.calls("ku_airstep");

  int enters = 0, entersRoot = 0;
  for (const ts::Call& c : rec.calls("re_knockup")) {
    const auto p = c.pre_dump("p").first(bot::kKnockUpParamsSize);
    const auto post = c.post_dump("st");
    Env env;
    env.post = post.data(), env.enter = true;
    env.World(c.post_dump("xf"), c.post_dump("mv"));
    env.hasModifier = std::memcmp(post.data() + bot::kKuParams + bot::kKpTimeToDescend, p.data() + bot::kKpTimeToDescend, 4) != 0;
    std::memcpy(env.modifier + 0x64, post.data() + bot::kKuParams + bot::kKpTimeToDescend, 4);
    std::memcpy(env.comm + 0x1c, post.data() + bot::kKuComm, 4);
    uint8_t st[bot::kKnockUpStateSize];
    std::memcpy(st, post.data(), sizeof st);
    std::memset(st + bot::kKuParams, 0xaa, bot::kKuPhase - bot::kKuParams), std::memset(st + bot::kKuEvent, 0xaa, 0x16c - bot::kKuEvent);
    bot::KnockUpEnter(st, p.data(), env);
    if (env.rootAsked) {
      ++entersRoot;
      continue;
    }
    ++enters;
    k.eq_bytes({st + bot::kKuAnim, 0x16c - bot::kKuAnim}, {post.data() + bot::kKuAnim, 0x16c - bot::kKuAnim}, "OnEnter: the state", c.frame);
    k.eq_u32(at<uint32_t>(env.mover, 0x154), at<uint32_t>(c.post_dump("mv").data(), 0x154), "OnEnter: mover +0x154", c.frame);
    k.eq_u32(at<uint32_t>(env.mover, 0x77c), at<uint32_t>(c.post_dump("mv").data(), 0x77c), "OnEnter: mover +0x77c", c.frame);
    k.eq_u32(at<uint32_t>(env.target, 0x10c), 8, "OnEnter: the WAMTarget's bit 3", c.frame);
    k.eq_u32(at<uint32_t>(p.data(), 0), wam::Crc32Name("BotStateKnockUp"), "the params' state class", c.frame);
    std::printf("frame %llu: OnEnter class %08x flags %02x %02x peak %.2f in %.2f s, descent %.2f in %.2f s, travel %.2f, risen %.2f -> up %.3f s vy %.2f\n",
                static_cast<unsigned long long>(c.frame), at<uint32_t>(p.data(), bot::kKpClass), p[bot::kKpFlags], p[bot::kKpFlagsB],
                at<float>(p.data(), bot::kKpPeak), at<float>(p.data(), bot::kKpTimeToPeak), at<float>(p.data(), bot::kKpDescend),
                at<float>(p.data(), bot::kKpTimeToDescend), at<float>(p.data(), bot::kKpTravel), at<float>(p.data(), bot::kKpRisen),
                at<float>(st, bot::kKuUpLeft), at<float>(st, bot::kKuVy));
  }

  int updates = 0, air = 0, airReplayed = 0, airTrue = 0, rootTravel = 0, unexplained = 0, pausedN = 0, commN[3] = {}, halfStep = 0, ended = 0;
  for (const ts::Call& c : rec.calls("ru_knockup")) {
    const auto pre = c.pre_dump("st");
    const auto post = c.post_dump("st");
    const float dt = c.pre_regs().xmm_f(1);
    const uint8_t flags = pre[bot::kKuParams + bot::kKpFlags], flagsB = pre[bot::kKuParams + bot::kKpFlagsB];
    const ts::Call* airStep = nullptr;  // 0xfaa950 called inside this Update
    for (const ts::Call& a : airSteps)
      if (a.pre->tid == c.pre->tid && a.pre->qpc >= c.pre->qpc && a.post->qpc <= c.post->qpc) airStep = &a;
    if ((flags & 0x40) && at<uint32_t>(pre.data(), bot::kKuAir)) {
      if (!hasAirSteps) {
        ++air;
        continue;
      }
      ++airReplayed, airTrue += airStep && (airStep->post_regs().rax & 0xff);
    }
    if (at<float>(pre.data(), bot::kKuRootScale) > 0.0f) {
      ++rootTravel;
      continue;
    }
    ++updates;
    bool matched = false;
    static const uint8_t kComm[3] = {0, 2, 4};
    for (int paused = 0; paused < 2 && !matched; ++paused)
      for (int ci = 0; ci < 3 && !matched; ++ci)
        for (int half = 0; half < 2 && !matched; ++half) {
          Env env;
          env.post = post.data(), env.paused = paused, env.setting = half ? 0.0f : 1.0f;
          env.World(c.pre_dump("xf"), c.pre_dump("mv"));
          env.comm[0x4c] = kComm[ci];
          if (airStep) env.airAnswer = (airStep->post_regs().rax & 0xff) != 0, env.airStep = at<float>(airStep->post_dump("dy").data(), 0);
          uint8_t st[bot::kKnockUpStateSize];
          std::memcpy(st, pre.data(), sizeof st);
          bot::KnockUpUpdate(st, dt, env);
          matched = Same(st, post.data(), bot::kKuAnim, 0x16c, {{bot::kKuPhase + 4, bot::kKuPhase + 8},
                                                               {bot::kKuLoop, bot::kKuLoop + 4},
                                                               {(flagsB & 2) ? 0 : bot::kKuFacing, (flagsB & 2) ? 0 : bot::kKuFacing + 12},
                                                               {(flagsB & 1) ? bot::kKuPull : 0, (flagsB & 1) ? bot::kKuPull + 4 : 0}});
          if (matched) {
            pausedN += paused, halfStep += half && !paused && int8_t(pre[bot::kKuPhase]) >= 2;
            if (!paused) ++commN[ci];
            ended += post[bot::kKuPhase] == 3 && pre[bot::kKuPhase] != 3;
          }
        }
    k.eq_u32(matched, 1, "Update: the port gives the recorded state", c.frame);
    unexplained += !matched;
  }
  if (!enters && !updates) throw std::runtime_error("the take has no BotStateKnockUp record");
  std::printf("%s: OnEnter %d replayed (%d read the clip's root travel: not replayed); Update %d replayed (%d hit-paused; communicator none / 2 / 4: %d / %d / %d; "
              "descent at half step %d; phase 3 reached %d; %d with the AirCombatMotion asked, its answer yes in %d), %d not explained; apart: %d with the "
              "AirCombatMotion (no ku_airstep in the take), %d on the clip's root travel\n",
              argv[1], enters, entersRoot, updates, pausedN, commN[0], commN[1], commN[2], halfStep, ended, airReplayed, airTrue, unexplained, air, rootTravel);
  return k.report();
}
