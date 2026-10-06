// Replay of port/wamuser on recordings made with data/scratch/claude-wam-user/take/wu2.spec (dev/wamuser-2: the update
// passes, set / clear, macro, user context) and wu3.spec (dev/wamuser-3: also every other +0xec writer, the move start
// and the user update with the lock-on update). Per recorded call, the port on the recorded pre state and inputs must
// give the recorded post state:
// - wu_pre 0xfbc640 / wu_post 0xfbc870 (whole user), wu_set 0xfb8c80 / wu_clr 0xfbb010 / wu_stairs 0x10966c0 (flags),
//   wu_pkon 0xfbadc0 / wu_pkoff 0xfbad50 / wu_saon 0xfba2e0 / wu_saoff 0xfba300 / wu_cfg 0xfbaf00 (whole user, tags),
//   wu_move 0xfba4f0, wu_upd 0xfbade0 (whole user);
// - wu_mset 0xf1b350 / wu_mclr 0xf1b620: the macro bits they return (0x347fff0 / 0x3480010 on the recorded +0x4c);
// - wu_ctxu 0xfc9460: ReadUserContext on the recorded sources equals the recorded context fields;
// - chained: the flags carried through every recorded writer in call order equal the recorded flags before each one.
// The host's answers come from the recorded objects (mover dump with 0x350f0e0's formula, tracker byte, transform
// object, CombatTracker, globals) and from the nested calls recorded inside the function (actor dt, ability locks,
// lock gate, lock query, ChainFinisherPerk lookup, the started move). Not dumped and taken from the recording: the WAM
// volume id (post user +0x60) and HeroHealth (0xee6050's return when it ran; without the call, the post kInvulnerable
// bit stands for the vf0 answer). Usage: wamuser_replay <recordings dir> <session>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <optional>
#include <vector>

#include "msm2/wam_user.h"
#include "recording.h"
#include "trap_host.h"

using namespace msm2;
using namespace msm2::wamuser;

namespace {

struct ReplayHost : wamtest::TrapHost {
  std::span<const uint8_t> mover, xf, c148;
  uint8_t trk = 0;
  bool hasHealth = false, vf0 = false;
  float health = 0.0f;
  uint32_t volume = 0, mode = 1;
  SpiderAssault assault{};
  // The move start and the user update.
  bool hook150 = false, chainPerk = false, camHold = false, gatePresent = false, rule = false, lockOk = false;
  float scale = 0.0f;
  uint32_t tmFrame = 0;
  std::map<uint32_t, bool> locks, gates;
  LockResult lock{};
  int sideEffects = 0;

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
  SpiderAssault& Assault() override { return assault; }
  bool FirstAttackHook() override { return sideEffects++, hook150; }
  bool HasChainFinisherPerk() override { return chainPerk; }
  void ActorEvent(uint32_t) override { sideEffects++; }
  void ComboEffect(int) override { sideEffects++; }
  void SpendFocus(float) override { sideEffects++; }
  void HudLock(bool) override { sideEffects++; }
  void PostSelf(uint32_t) override { sideEffects++; }
  bool CombatCameraHold() override { return camHold; }
  float ComboDecayScale() override { return scale; }
  bool AbilityLocked(uint32_t i) override { return locks.at(i); }
  bool HasLockGate() override { return gatePresent; }
  bool LockGate(int id) override { return gates.at(uint32_t(id)); }
  uint32_t TmFrame() override { return tmFrame; }
  bool LockQuery(LockResult* r) override {
    *r = lock;
    return lockOk;
  }
  bool MarkerRule() override { return rule; }
};

HeroWAMUser Load(std::span<const uint8_t> d) {
  HeroWAMUser u;
  std::memcpy(&u, d.data(), sizeof u);
  return u;
}

std::span<const uint8_t> Bytes(const HeroWAMUser& u) { return {reinterpret_cast<const uint8_t*>(&u), sizeof u}; }

// A dump that may be absent (unreadable in the game, e.g. through a null pointer).
std::optional<std::span<const uint8_t>> Opt(const ts::Call& c, bool post, const char* label) {
  for (const ts::DumpDef& d : c.hook->dumps)
    if (d.label == label && d.phase == (post ? 1 : 0))
      for (const ts::Dump& x : (post ? c.post : c.pre)->dumps)
        if (x.id == d.id) return x.ok ? std::optional(x.data) : std::nullopt;
  return std::nullopt;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc < 3) return 2;
  const std::string dir = std::string(argv[1]) + "/" + argv[2];
  const ts::Recording rec = ts::Recording::load(dir);
  ts::Checker k{"wamuser_replay"};
  std::vector<ts::Call> all;
  for (const char* h : {"wu_pre", "wu_post", "wu_hp", "wu_set", "wu_clr", "wu_mset", "wu_mclr", "wu_ctxu", "wu_pkon",
                        "wu_pkoff", "wu_saon", "wu_saoff", "wu_aset", "wu_aclr", "wu_cfg", "wu_stairs", "wu_move",
                        "wu_mvp", "wu_chain1", "wu_chain2", "wu_upd", "wu_dt", "wu_cam", "wu_lock", "wu_gate", "wu_lq"})
    if (rec.hook_by_name(h))
      for (const ts::Call& c : rec.calls(h)) all.push_back(c);
  // Record order in the file is the call order across hooks.
  std::sort(all.begin(), all.end(), [](const ts::Call& a, const ts::Call& b) { return a.pre < b.pre; });
  ReplayHost h;
  uint32_t chained = 0;
  bool haveChain = false;
  std::map<std::string, int> counts;
  auto chain = [&](uint32_t before, const char* what, uint64_t frame) {
    if (haveChain) k.eq_u32(chained, before, what, frame);
  };
  // The calls recorded inside call i (between its pre and post records).
  auto inside = [&](size_t i) {
    std::vector<const ts::Call*> v;
    for (size_t j = i + 1; j < all.size() && all[j].pre < all[i].post; j++) v.push_back(&all[j]);
    return v;
  };
  for (size_t i = 0; i < all.size(); i++) {
    const ts::Call& c = all[i];
    const std::string& name = c.hook->name;
    counts[name]++;
    if (name == "wu_pre") {
      HeroWAMUser u = Load(c.pre_dump("user"));
      const HeroWAMUser want = Load(c.post_dump("user"));
      chain(u.flags, "chained flags (pre pass)", c.frame);
      h.xf = c.pre_dump("xf");
      h.c148 = c.pre_dump("c148");
      h.mode = ts::at<uint32_t>(c.pre_dump("glob"), 0);
      h.volume = want.volume;
      PreUpdate(u, h, c.pre_regs().xmm_f(1));
      k.eq_bytes(Bytes(u), Bytes(want), "0xfbc640", c.frame);
      chained = want.flags, haveChain = true;
    } else if (name == "wu_post") {
      HeroWAMUser u = Load(c.pre_dump("user"));
      const HeroWAMUser want = Load(c.post_dump("user"));
      chain(u.flags, "chained flags (location pass)", c.frame);
      h.mover = c.pre_dump("mover");
      h.trk = c.pre_dump("trk")[0];
      const ts::Call* hp = nullptr;
      for (const ts::Call* x : inside(i))
        if (x->hook->name == "wu_hp") hp = x;
      if (hp) {
        h.hasHealth = true, h.vf0 = false, h.health = hp->post_regs().xmm_f(0);
      } else {
        h.vf0 = h.hasHealth = (want.flags & kInvulnerable) != 0;
      }
      LocationUpdate(u, h, c.pre_regs().xmm_f(1));
      k.eq_bytes(Bytes(u), Bytes(want), "0xfbc870", c.frame);
      chained = want.flags, haveChain = true;
    } else if (name == "wu_set" || name == "wu_clr") {
      HeroWAMUser u{};
      u.flags = ts::at<uint32_t>(c.pre_dump("fl"), 0);
      chain(u.flags, "chained flags (set/clear)", c.frame);
      const uint32_t bits = uint32_t(ts::at<uint64_t>(c.pre_dump("args"), 8));
      if (name == "wu_set")
        SetFlags(u, bits);
      else
        ClearFlags(u, bits);
      k.eq_u32(u.flags, ts::at<uint32_t>(c.post_dump("fl"), 0), name == "wu_set" ? "0xfb8c80" : "0xfbb010", c.frame);
      chained = u.flags;
    } else if (name == "wu_aset" || name == "wu_aclr") {
      // By actor (0xfb8ca0 / 0xfbb030 on the hero): the flags carry on.
      HeroWAMUser u{};
      u.flags = chained;
      const uint32_t bits = uint32_t(ts::at<uint64_t>(c.pre_dump("args"), 8));
      if (name == "wu_aset")
        SetFlags(u, bits);
      else
        ClearFlags(u, bits);
      chained = u.flags;
    } else if (name == "wu_stairs") {
      chain(ts::at<uint32_t>(c.pre_dump("fl"), 0), "chained flags (stairs)", c.frame);
      chained = ts::at<uint32_t>(c.post_dump("fl"), 0);
    } else if (name == "wu_pkon" || name == "wu_pkoff" || name == "wu_saon" || name == "wu_saoff") {
      HeroWAMUser u = Load(c.pre_dump("user"));
      const HeroWAMUser want = Load(c.post_dump("user"));
      chain(u.flags, "chained flags (message / parkour)", c.frame);
      if (name == "wu_pkon") {
        ParkourOn(u);
      } else if (name == "wu_pkoff") {
        WAMUserConfig cfg{};
        if (u.flags & kParkour) std::memcpy(&cfg.parkourPersist, c.pre_dump("cfg").data() + 8, 4);
        ParkourOff(u, cfg);
      } else if (name == "wu_saon") {
        SpiderAssaultOn(u);
      } else {
        SpiderAssaultOff(u);
      }
      k.eq_bytes(Bytes(u), Bytes(want), name.c_str(), c.frame);
      chained = want.flags;
    } else if (name == "wu_cfg") {
      HeroWAMUser u = Load(c.pre_dump("user"));
      const HeroWAMUser want = Load(c.post_dump("user"));
      chain(u.flags, "chained flags (config)", c.frame);
      const auto tagsPre = Opt(c, false, "tags"), cfgDump = Opt(c, false, "cfg");
      ComboTagTracker tags{};
      if (tagsPre) std::memcpy(&tags, tagsPre->data(), sizeof tags);
      WAMUserConfig cfg{};
      if (cfgDump) std::memcpy(&cfg, cfgDump->data(), sizeof cfg);
      ApplyConfig(u, tagsPre ? &tags : nullptr, cfgDump ? &cfg : nullptr);
      k.eq_bytes(Bytes(u), Bytes(want), "0xfbaf00", c.frame);
      if (tagsPre)
        k.eq_bytes({reinterpret_cast<const uint8_t*>(&tags), sizeof tags}, c.post_dump("tags").first(sizeof tags),
                   "0xfbaf00 tags", c.frame);
      chained = want.flags;
    } else if (name == "wu_move") {
      HeroWAMUser u = Load(c.pre_dump("user"));
      const HeroWAMUser want = Load(c.post_dump("user"));
      h.mode = ts::at<uint32_t>(c.pre_dump("mode"), 0);
      h.hook150 = ts::at<uint64_t>(c.pre_dump("c150"), 0) != 0;
      h.chainPerk = false;
      MoveStart m{};
      for (const ts::Call* x : inside(i)) {
        if (x->hook->name == "wu_chain1" || x->hook->name == "wu_chain2") h.chainPerk = x->post_regs().rax != 0;
        if (x->hook->name != "wu_mvp") continue;
        const auto mv = x->post_dump("move");
        m.targets[0] = ts::at<uint32_t>(mv, 0x60), m.targets[1] = ts::at<uint32_t>(mv, 0x64);
        m.targetCount = ts::at<int32_t>(mv, 0x68);
        m.flags = ts::at<uint64_t>(mv, 0xd0);
        m.fac = ts::at<int32_t>(mv, 0xac);
        m.finisherByte = (mv[0x1b8] & 4) ? mv[0x138 + 0x5c] : x->post_dump("mdata")[0x5c];
      }
      MoveStarted(u, m, h);
      k.eq_bytes(Bytes(u), Bytes(want), "0xfba4f0", c.frame);
    } else if (name == "wu_upd") {
      HeroWAMUser u = Load(c.pre_dump("user"));
      const HeroWAMUser want = Load(c.post_dump("user"));
      h.scale = ts::at<float>(c.pre_dump("scale"), 0);
      h.rule = c.pre_dump("rule")[0] != 0;
      h.mode = ts::at<uint32_t>(c.pre_dump("mode"), 0);
      h.tmFrame = ts::at<uint32_t>(c.pre_dump("tm"), 0);
      h.gatePresent = ts::at<uint64_t>(c.pre_dump("gate"), 0) != 0;
      std::memcpy(&h.assault, c.pre_dump("assault").data(), sizeof h.assault);
      h.locks.clear(), h.gates.clear(), h.camHold = false, h.lockOk = false, h.lock = {};
      float dt = 0.0f;
      for (const ts::Call* x : inside(i)) {
        const std::string& n = x->hook->name;
        if (n == "wu_dt") dt = x->post_regs().xmm_f(0);
        if (n == "wu_cam") h.camHold = uint8_t(x->post_regs().rax) != 0;
        if (n == "wu_lock") h.locks[uint32_t(ts::at<uint64_t>(x->pre_dump("args"), 0))] = uint8_t(x->post_regs().rax);
        if (n == "wu_gate") h.gates[uint32_t(ts::at<uint64_t>(x->pre_dump("args"), 0))] = uint8_t(x->post_regs().rax);
        if (n == "wu_lq") {
          const auto q = x->post_dump("q");
          h.lockOk = uint8_t(x->post_regs().rax) != 0;
          h.lock.targets[0] = ts::at<uint32_t>(q, 0xc), h.lock.targets[1] = ts::at<uint32_t>(q, 0x10);
          h.lock.count = ts::at<int32_t>(q, 0x14);
          h.lock.handle = ts::at<uint32_t>(q, 0x84);
        }
      }
      Update(u, h, dt);
      k.eq_bytes(Bytes(u), Bytes(want), "0xfbade0", c.frame);
    } else if (name == "wu_mset" || name == "wu_mclr") {
      const uint32_t prior = ts::at<uint32_t>(c.pre_dump("macro"), 4);
      const uint32_t bits = uint32_t(ts::at<uint64_t>(c.pre_dump("args"), 8));
      const uint32_t got = name == "wu_mset" ? MacroNewBits(prior, bits) : MacroClearedBits(prior, bits);
      k.eq_u32(got, uint32_t(c.post_regs().rax), name == "wu_mset" ? "0x347fff0" : "0x3480010", c.frame);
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
    }
  }
  std::fprintf(stderr, "%s:", argv[2]);
  for (const auto& [n, v] : counts) std::fprintf(stderr, " %s %d", n.c_str(), v);
  std::fprintf(stderr, "\n");
  return k.report();
}
