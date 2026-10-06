// Replay of port/wamuser on a recording made with data/scratch/claude-wam-user/take/wu2.spec (dev/wamuser-2):
// - wu_pre 0xfbc640 / wu_post 0xfbc870: the port on the recorded pre user and inputs gives the recorded post user;
// - wu_set 0xfb8c80 / wu_clr 0xfbb010: the recorded flags before -> after;
// - wu_mset 0xf1b350 / wu_mclr 0xf1b620: the macro bits they return (0x347fff0 / 0x3480010 on the recorded +0x4c);
// - wu_ctxu 0xfc9460: ReadUserContext on the recorded sources equals the recorded context fields;
// - chained: the port's flags carried through every recorded writer in call order equal the recorded flags at each
//   update pass (the flags have no other writer in the session).
// The host's answers come from the recorded objects: the mover dump (velocity by 0x350f0e0's formula), the tracker
// byte, the transform object, the CombatTracker. Not dumped and taken from the recording: the WAM volume id (the post
// user +0x60) and HeroHealth (0xee6050's return when it ran; without the call, the post kInvulnerable bit stands for
// the vf0 answer). Usage: wamuser_replay <recordings dir> <session>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#include "msm2/wam_user.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wamuser;

namespace {

struct ReplayHost : WamUserHost {
  std::span<const uint8_t> mover, xf, c148;
  uint8_t trk = 0;
  bool hasHealth = false, vf0 = false;
  float health = 0.0f;
  uint32_t volume = 0, mode = 1;
  SpiderAssault assault{};
  float MoverHeight() override { return ts::at<float>(mover, 0x6e0); }
  float MoverContactTime() override { return ts::at<float>(mover, 0x6dc); }
  // GetVelocity 0x350f0e0(mover, out, 1): (pos +0x2d4 - prev +0x3c4 - platform +0x304) * (dt +0x44c > 0 ? 1/dt : 0).
  Vec3 MoverVelocity() override {
    const sf dt(ts::at<float>(mover, 0x44c));
    const sf inv = sf(0.0f) < dt ? sf(1.0f) / dt : sf(0.0f);
    const Vec3 p = ts::at<Vec3>(mover, 0x2d4), q = ts::at<Vec3>(mover, 0x3c4), d = ts::at<Vec3>(mover, 0x304);
    return {float((sf(p.x) - sf(q.x) - sf(d.x)) * inv), float((sf(p.y) - sf(q.y) - sf(d.y)) * inv),
            float((sf(p.z) - sf(q.z) - sf(d.z)) * inv)};
  }
  float MoverDt() override { return ts::at<float>(mover, 0x450); }
  Vec3 MoverMove() override { return ts::at<Vec3>(mover, 0x2bc); }
  Vec3 MoverUp() override { return ts::at<Vec3>(mover, 0x2ec); }
  bool TrackerSprint() override { return trk & 2; }
  bool HasHealth() override { return hasHealth; }
  bool HealthVf0() override { return vf0; }
  float HealthEe6050() override { return health; }
  bool HasTransform() override { return true; }
  Vec3 TransformForward() override { return ts::at<Vec3>(xf, 0x20); }
  float TransformScale() override { return ts::at<float>(xf, 0x78); }
  uint32_t WamVolume() override { return volume; }
  int CombatState() override { return c148[0x48]; }
  uint32_t ComboMode() override { return mode; }
  int FinisherStorageBase() override { __builtin_trap(); }
  bool HasExtraFinisherStoragePerk() override { __builtin_trap(); }
  SpiderAssault& Assault() override { return assault; }
  bool HasItem(uint64_t) override { __builtin_trap(); }
  int CharacterType() override { __builtin_trap(); }
  uint8_t CharacterFlags15d() override { __builtin_trap(); }
  int GameMode() override { __builtin_trap(); }
  bool SuitPowerBit() override { __builtin_trap(); }
  bool CharacterCheck10688b0() override { __builtin_trap(); }
};

HeroWAMUser Load(std::span<const uint8_t> d) {
  HeroWAMUser u;
  std::memcpy(&u, d.data(), sizeof u);
  return u;
}

std::span<const uint8_t> Bytes(const HeroWAMUser& u) { return {reinterpret_cast<const uint8_t*>(&u), sizeof u}; }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const std::string dir = std::string(argv[1]) + "/" + argv[2];
  const ts::Recording rec = ts::Recording::load(dir);
  ts::Checker k{"wamuser_replay"};
  std::vector<ts::Call> all;
  for (const char* h : {"wu_pre", "wu_post", "wu_hp", "wu_set", "wu_clr", "wu_mset", "wu_mclr", "wu_ctxu"})
    for (const ts::Call& c : rec.calls(h)) all.push_back(c);
  std::sort(all.begin(), all.end(), [](const ts::Call& a, const ts::Call& b) { return a.seq < b.seq; });
  ReplayHost h;
  uint32_t chained = 0;
  bool haveChain = false;
  int nPre = 0, nPost = 0, nSet = 0, nMacro = 0, nCtx = 0;
  for (size_t i = 0; i < all.size(); i++) {
    const ts::Call& c = all[i];
    const std::string& name = c.hook->name;
    if (name == "wu_pre") {
      HeroWAMUser u = Load(c.pre_dump("user"));
      const HeroWAMUser want = Load(c.post_dump("user"));
      if (haveChain) k.eq_u32(chained, u.flags, "chained flags (pre pass)", c.frame);
      h.xf = c.pre_dump("xf");
      h.c148 = c.pre_dump("c148");
      h.mode = ts::at<uint32_t>(c.pre_dump("glob"), 0);
      h.volume = want.volume;
      PreUpdate(u, h, c.pre_regs().xmm_f(1));
      k.eq_bytes(Bytes(u), Bytes(want), "0xfbc640", c.frame);
      chained = want.flags, haveChain = true;
      nPre++;
    } else if (name == "wu_post") {
      HeroWAMUser u = Load(c.pre_dump("user"));
      const HeroWAMUser want = Load(c.post_dump("user"));
      if (haveChain) k.eq_u32(chained, u.flags, "chained flags (location pass)", c.frame);
      h.mover = c.pre_dump("mover");
      h.trk = c.pre_dump("trk")[0];
      const ts::Call* hp = nullptr;
      for (size_t j = i + 1; j < all.size() && all[j].seq < c.post->seq; j++)
        if (all[j].hook->name == "wu_hp") hp = &all[j];
      if (hp) {
        h.hasHealth = true, h.vf0 = false, h.health = hp->post_regs().xmm_f(0);
      } else {
        h.vf0 = h.hasHealth = (want.flags & kInvulnerable) != 0;
      }
      LocationUpdate(u, h, c.pre_regs().xmm_f(1));
      k.eq_bytes(Bytes(u), Bytes(want), "0xfbc870", c.frame);
      chained = want.flags, haveChain = true;
      nPost++;
    } else if (name == "wu_set" || name == "wu_clr") {
      HeroWAMUser u{};
      u.flags = ts::at<uint32_t>(c.pre_dump("fl"), 0);
      if (haveChain) k.eq_u32(chained, u.flags, "chained flags (set/clear)", c.frame);
      const uint32_t bits = uint32_t(ts::at<uint64_t>(c.pre_dump("args"), 8));
      if (name == "wu_set")
        SetFlags(u, bits);
      else
        ClearFlags(u, bits);
      k.eq_u32(u.flags, ts::at<uint32_t>(c.post_dump("fl"), 0), name == "wu_set" ? "0xfb8c80" : "0xfbb010", c.frame);
      chained = u.flags;
      nSet++;
    } else if (name == "wu_mset" || name == "wu_mclr") {
      const uint32_t prior = ts::at<uint32_t>(c.pre_dump("macro"), 4);
      const uint32_t bits = uint32_t(ts::at<uint64_t>(c.pre_dump("args"), 8));
      const uint32_t got = name == "wu_mset" ? MacroNewBits(prior, bits) : MacroClearedBits(prior, bits);
      k.eq_u32(got, uint32_t(c.post_regs().rax), name == "wu_mset" ? "0x347fff0" : "0x3480010", c.frame);
      nMacro++;
    } else if (name == "wu_ctxu") {
      const HeroWAMUser u = Load(c.pre_dump("user"));
      ComboTagTracker tags{};
      std::memcpy(&tags, c.pre_dump("tags").data(), 0x60);
      std::memcpy(&h.assault, c.pre_dump("focus").data(), sizeof h.assault);
      h.c148 = c.pre_dump("c148");
      std::vector<uint8_t> mover(0x700);
      std::memcpy(mover.data() + 0x6e0, c.pre_dump("height").data(), 4);
      h.mover = mover;
      const UserContext ctx = ReadUserContext(u, tags, h);
      const auto out = c.post_dump("out");
      const uint64_t tagsWant = ts::at<uint64_t>(out, 0x28);
      k.eq_u32(uint32_t(ctx.tags), uint32_t(tagsWant), "ctx +0x28 lo", c.frame);
      k.eq_u32(uint32_t(ctx.tags >> 32), uint32_t(tagsWant >> 32), "ctx +0x28 hi", c.frame);
      k.eq_f32(ctx.focus, ts::at<float>(out, 0x4c), "ctx +0x4c", c.frame);
      k.eq_u32(ctx.comboDepth, ts::at<uint32_t>(out, 0x50), "ctx +0x50", c.frame);
      k.eq_u32(ctx.flags, ts::at<uint32_t>(out, 0x54), "ctx +0x54", c.frame);
      k.eq_f32(ctx.height, ts::at<float>(out, 0x58), "ctx +0x58", c.frame);
      k.eq_u32(ctx.combatBits, out[0x6c] & 3u, "ctx +0x6c", c.frame);
      nCtx++;
    }
  }
  std::fprintf(stderr, "%s: pre %d, location %d, set/clear %d, macro %d, context %d\n", argv[2], nPre, nPost, nSet,
               nMacro, nCtx);
  return k.report();
}
