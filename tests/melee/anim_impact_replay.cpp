// Replay of the hero's AnimImpactEventManager words (port/melee/anim_impact.cpp) on dev takes recorded with
// re/specs/abilities/anim_impact.spec: every Init 0xaf44e0 from its pre image and init data, every fire
// 0xaf8cb0 from its pre image, against the post images. Answers from the take: the impact times (the post image's
// +0x1150 / +0x1078, the clip's events), the config floats (0x3256e90 calls inside), the state type checks (0xaf4e20 /
// 0xaf4f20 / 0xaf4ea0 / 0x699ec0 results), the move's def (0xfbe2c0 dump), the clip node (0x28cc1a0 dump).
#include <cstdio>
#include <map>
#include <stdexcept>
#include <string>

#include "../common/recording.h"
#include "msm2/anim_impact.h"

namespace ai = msm2::animimpact;
using ts::at;

namespace {

struct Inside {
  std::vector<ts::Call> calls;
  // The calls of a hook between a call's pre and post records (its callees; records are in record order).
  std::vector<const ts::Call*> in(const ts::Call& c) const {
    std::vector<const ts::Call*> out;
    for (const ts::Call& x : calls)
      if (x.pre > c.pre && x.post < c.post && x.pre->tid == c.pre->tid) out.push_back(&x);
    return out;
  }
};

struct ReplayEnv : ai::Env {
  // The takes of anim_impact.spec have no target impacts (kinds 2, 5, 6); finisher_impact_replay replays those.
  [[noreturn]] static void none() { throw std::runtime_error("anim_impact_replay: the takes have no target impacts"); }
  Obj ImpactData(uint32_t) override { none(); }
  uint32_t SyncIndex(uint32_t i) override { return at<uint32_t>(post, 0x190 + 0x158 * size_t(i)); }  // the record's +0x138, unchanged by a fire
  Obj MoveState(uint32_t, uint32_t) override { none(); }
  Obj HeroComponent(uint32_t) override { none(); }
  Obj HeroActor() override { none(); }
  uint32_t HeroHandle() override { none(); }
  const float* HeroPosition() override { none(); }
  Obj Resolve(uint32_t) override { none(); }
  const float* ActorPosition(Obj) override { none(); }
  float StateDt() override { none(); }
  bool ClipFields(uint32_t, float*, float*) override { none(); }
  bool GraphHandle(uint32_t) override { none(); }
  bool GraphTime(float*) override { none(); }
  bool SyncedA(Obj) override { none(); }
  bool SyncedB(Obj, uint32_t, uint32_t) override { none(); }
  uint32_t SyncedParticipant(Obj, uint32_t) override { none(); }
  void SyncedPoint(Obj, uint32_t, float[3]) override { none(); }
  void SyncedOffset(Obj, uint32_t, const float*, const float[3], float[3]) override { none(); }
  float SyncedWeight(Obj, uint32_t) override { none(); }
  void SendAttackFailed(const uint8_t*, uint32_t, uint32_t) override { none(); }
  void NewRequest(uint8_t*) override { none(); }
  void SetProperty(uint8_t*, uint32_t, const void*, uint32_t) override { none(); }
  void MoveDamage(Obj, uint8_t*, uint32_t, int32_t) override { none(); }
  void HitEffect(uint32_t, const float[3], const float[3], const float[3], uint8_t*) override { none(); }
  void SendRequest(uint8_t*, int32_t, int32_t, Obj) override { none(); }
  uint32_t JointHash(int32_t) override { none(); }
  bool JointPosition(uint32_t, float[3]) override { none(); }
  void Special1157e70(Obj, uint32_t) override { none(); }
  bool TargetVf20A(Obj) override { none(); }
  bool TargetVf20B(Obj) override { none(); }
  bool TargetBehavior(Obj) override { none(); }
  void TargetImpact(Obj) override { none(); }
  const ts::Call* call = nullptr;
  std::map<std::string, Inside>* hooks = nullptr;
  std::span<const uint8_t> post;
  std::vector<const ts::Call*> in(const char* h) { return (*hooks)[h].in(*call); }
  const ts::Call* one(const char* h) {
    auto v = in(h);
    if (v.empty()) throw std::runtime_error(std::string("no ") + h + " call recorded");
    return v.front();
  }
  bool HasMove(uint32_t) override { return one("ai_move")->post_regs().rax != 0; }
  std::span<const uint8_t> def() {
    const ts::Call* m = one("ai_move");
    if (at<uint8_t>(m->post_dump("move"), 0x1b8) & 4) throw std::runtime_error("move +0x1b8 bit 2");
    return m->post_dump("def");
  }
  size_t isaIdx[4] = {};
  bool MoveStateIsA(uint32_t, uint32_t h) override {
    const char* name = h == 0xb6f463c9u ? "ai_st1" : h == 0x2a103e96u ? "ai_st2" : h == 0xc3823366u ? "ai_st3"
                                                                                                    : "ai_699";
    auto v = in(name);
    if (v.empty()) throw std::runtime_error(std::string("no ") + name);
    return v.front()->post_regs().rax != 0;
  }
  uint32_t MoveF2a4(uint32_t) override { return at<uint32_t>(def(), 0x2a4); }
  uint8_t MoveF2c2(uint32_t) override { return at<uint8_t>(def(), 0x2c2); }
  bool ClipPlaying(uint32_t) override { return !in("ai_clip").empty(); }
  bool ClipTime(uint32_t, float dt, float* t) override {
    if (in("ai_clip").empty()) return false;
    const auto n = one("ai_clip")->post_dump("node");
    float a = dt * 0.1f * at<float>(n, 0x404);  // [0x993a0c8] 0.1
    a = a < 0.01f ? a : 0.01f;                   // vminss 0x3c23d70a
    *t = a + at<float>(n, 0x400) * at<float>(n, 0x3f4);
    return true;
  }
  std::vector<float> ImpactTimes(uint32_t) override {
    std::vector<float> t;
    for (uint32_t i = 0; i < at<uint32_t>(post, 0x1150); i++) t.push_back(at<float>(post, 0x1078 + 4 * i));
    return t;
  }
  float ConfigFloat(uint32_t, uint32_t hash) override {
    for (const ts::Call* c : in("ai_cfgf"))
      if (uint32_t(c->pre_regs().rdx) == hash) return c->post_regs().xmm_f(0);
    throw std::runtime_error("no config float call");
  }
  [[noreturn]] void Unhosted(const char* what) override { throw std::runtime_error(what); }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recordings dir> <session>...\n", argv[0]);
    return 2;
  }
  ts::set_game_mxcsr();
  ts::Checker ck{"anim_impact_replay"};
  for (int s = 2; s < argc; s++) {
    const std::string dir = std::string(argv[1]) + "/" + argv[s];
    const ts::Recording rec = ts::Recording::load(dir);
    std::map<std::string, Inside> hooks;
    for (const char* h : {"ai_move", "ai_st1", "ai_st2", "ai_st3", "ai_699", "ai_clip", "ai_cfgf"})
      hooks[h].calls = rec.calls(h);
    size_t inits = 0, fires = 0;
    for (const ts::Call& c : rec.calls("ai_init")) {
      const auto pre = c.pre_dump("comp");
      const auto post = c.post_dump("comp");
      const auto id = c.pre_dump("init");
      ai::Component comp;
      std::memcpy(comp.data(), pre.data(), ai::kSize);
      ai::Init in;
      std::memcpy(&in, id.data(), sizeof in);
      ReplayEnv e;
      e.call = &c;
      e.hooks = &hooks;
      e.post = post;
      comp.Init(in, e);
      const uint8_t* g = comp.data();
      auto u = [&](size_t o) { uint32_t v; std::memcpy(&v, g + o, 4); return v; };
      for (size_t o : {0x1150, 0x1164, 0x1168, 0x1170, 0x1174, 0x1178, 0x115c, 0x1154, 0x1158, 0x1160, 0x1180,
                       0x1184})
        ck.eq_u32(u(o), at<uint32_t>(post, o), ("init +" + std::to_string(o)).c_str(), c.frame);
      for (size_t i = 0; i < 12; i++) ck.eq_u32(u(0x1078 + 4 * i), at<uint32_t>(post, 0x1078 + 4 * i), "init times", c.frame);
      ck.eq_u32(g[0x1188], post[0x1188], "init +0x1188", c.frame);
      ck.eq_u32(g[0x1189] & 2, post[0x1189] & 2, "init +0x1189 bit 1", c.frame);
      ck.eq_bytes({g + 0x1138, 12}, post.subspan(0x1138, 12), "init fired", c.frame);
      inits++;
    }
    for (const ts::Call& c : rec.calls("ai_fire")) {
      const auto pre = c.pre_dump("comp");
      const auto post = c.post_dump("comp");
      ai::Component comp;
      std::memcpy(comp.data(), pre.data(), ai::kSize);
      ReplayEnv e;
      e.call = &c;
      e.hooks = &hooks;
      e.post = post;
      comp.Fire(c.pre_regs().xmm_f(1), e);
      const uint8_t* g = comp.data();
      auto u = [&](size_t o) { uint32_t v; std::memcpy(&v, g + o, 4); return v; };
      for (size_t o : {0x1164, 0x1178, 0x1184})
        ck.eq_u32(u(o), at<uint32_t>(post, o), ("fire +" + std::to_string(o)).c_str(), c.frame);
      ck.eq_bytes({g + 0x1138, 12}, post.subspan(0x1138, 12), "fire fired", c.frame);
      fires++;
    }
    std::printf("%s: %zu inits, %zu fires\n", argv[s], inits, fires);
  }
  return ck.report();
}
