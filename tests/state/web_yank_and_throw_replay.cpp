// Replay of HeroStateWebYankAndThrow's vf21 0x1298c00 (the perk's clips) and vf13 0x12987a0 (OnExit) (port/state/web_yank_and_throw.cpp) on the
// whips of dev/whip-1 (3), dev/whip-2 (1) and dev/whip-3 (1; re/specs/enemyreact/web_whip.spec's wat_perk / wat_exit): the instance bytes before and
// after. vf21: the bytes the port computes itself (+0x2d0 the yank intro class, +0x2ec bit 1, +0x384, +0x388, +0x394, flags +0x39c / +0x39d) must equal
// the recorded ones; the values the perk and the hero config answer (+0x2d4 the yank clip, +0x354 the throw clip, +0x37c, +0x378, +0x2ac) are
// answered from the recorded bytes, so they are not checks. vf13: the flag byte +0x39c. Not replayed: the other functions (no recorded hook on
// them), the entry's tail 0x1298e20 and the Local.
// Usage: state_web_yank_and_throw_replay <recordings dir> <test set file> [session ...]
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/state_web_yank_and_throw.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

namespace {
struct Env final : AndThrowEnv {
  std::span<const uint8_t> post;
  uint8_t cfg[0x1000] = {}, perk[0x40] = {}, graph[0x100] = {}, msg[0x200] = {};
  bool air = false;
  uint32_t HeroId() override { return 0; }
  const uint8_t* Entity(uint32_t) override { return nullptr; }
  const uint8_t* FindComp(const uint8_t*, uint32_t) override { return perk; }
  void BaseInit() override {}
  void BaseVf21() override {}
  uint32_t PerkYank(const uint8_t*, bool) override { return ts::at<uint32_t>(post, 0x2d4); }
  uint32_t PerkThrow(const uint8_t*, bool) override { return ts::at<uint32_t>(post, 0x354); }
  float PerkRate(const uint8_t*) override { return ts::at<float>(post, 0x37c); }
  float PerkSpeed(const uint8_t*) override { return ts::at<float>(post, 0x378); }
  const uint8_t* HeroConfig() override { return cfg; }
  uint8_t* Graph() override { return graph; }
  void GraphTag(uint32_t, uint32_t) override {}
  uint8_t* PostMessage(uint32_t, uint32_t) override { return msg; }
  void Call12a76f0() override {}
  void Call12a6fe0() override {}
  void TailVf110() override {}
  void TailVf118() override {}
  void Tail129aa50() override {}
  void BaseExit(uint64_t) override {}
  bool HasPose() override { return false; }
  void PoseCall(uint32_t, uint32_t) override {}
  void ReleaseHandle(size_t) override {}
  void SturdyOff(const uint8_t*) override {}
  const uint8_t* Cache228() override { return nullptr; }
  void Call10537b0() override {}
  const uint8_t* Call2be4170() override { return nullptr; }
  void Call2bd7490(const uint8_t*, uint32_t) override {}
  bool Vf6() override { return false; }
  void CombatCameraOff() override {}
  bool HasStance() override { return false; }
  void StanceClear() override {}
  bool HasMover() override { return false; }
  void MoverClearBits(uint32_t) override {}
  void LocalBaseInit() override {}
  void Init420(uint8_t*) override {}
  uint64_t MessageClass(const char*) override { return 0; }
  bool ObjVf700() override { return false; }
  bool ObjVfC8(float) override { return false; }
  bool Call108ac00() override { return false; }
  bool ObjVfF8() override { return false; }
  uint32_t SelfVf88() override { return 0; }
  uint8_t SelfVf80() override { return 0; }
  bool ObjVf2a8(uint8_t, uint32_t, float) override { return false; }
  bool ObjVfB0() override { return false; }
  bool Transitions() override { return false; }
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"state_web_yank_and_throw_replay"};
  std::vector<std::string> sessions;
  for (int i = 3; i < argc; i++) sessions.push_back(argv[i]);
  if (sessions.empty()) sessions = {"dev/whip-1", "dev/whip-2", "dev/whip-3", "dev/whip-4"};
  size_t n = 0;
  for (const auto& s : sessions) {
    const ts::Recording rec = ts::Recording::load(std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + s, {"wat_perk", "wat_exit"});
    for (const auto& c : rec.calls("wat_perk")) {
      AndThrowProc p;
      std::memcpy(p.b, c.pre_dump("self").data(), sizeof p.b);
      const auto post = c.post_dump("self");
      Env env;
      env.post = post;
      std::memcpy(env.cfg + 0xc08, post.data() + 0x2ac, 4), std::memcpy(env.cfg + 0xc20, post.data() + 0x2ac, 4), std::memcpy(env.cfg + 0xc38, post.data() + 0x2ac, 4);
      std::memcpy(env.cfg + 0xc10, post.data() + 0x378, 4), std::memcpy(env.cfg + 0xc28, post.data() + 0x378, 4), std::memcpy(env.cfg + 0xc40, post.data() + 0x378, 4);
      AtPerkClips(p, env);
      k.eq_bytes({p.b, sizeof p.b}, post, "vf21 instance after", c.frame);
      ++n;
    }
    for (const auto& c : rec.calls("wat_exit")) {
      AndThrowProc p;
      std::memcpy(p.b, c.pre_dump("self").data(), sizeof p.b);
      const auto post = c.post_dump("self");
      Env env;
      AtOnExit(p, 0, env);
      k.eq_u32(p.b[kAtFlags], post[kAtFlags], "vf13 flags +0x39c", c.frame);
      ++n;
    }
  }
  std::fprintf(stderr, "%zu recorded calls replayed\n", n);
  return k.report();
}
