// Replay of the AnimImpactEventManager's fire 0xaf8cb0 (its no-target hit 0xaf9be0 / 0xaf55e0, the impacts' 0xaf61f0) on a take recorded
// with re/specs/enemyreact/finisher_impact.spec (dev/finisher-5: a finisher, FinisherGround, kind 2 synced): every fire call from its
// pre image against the post image, and the recorded gate / hit / impact calls (fi_notarget, fi_hit, fi_impact) against theirs.
// What the take records is the manager (0x1730 bytes) before and after and the registers; the engine's answers around it are not
// recorded (the hooks for them are in the spec for the next take), so the world is scripted to be the one the post image shows: the
// clip time is the first moment the post image's changes need (a fired impact's time, the no-target time), the gate passes (the take's
// gate returned true), the participants stand at the recorded impact point (the post image's +0x10a8 slot). The port's words must then
// equal the take's: +0x1164 hit result, +0x1178 no-target time, +0x1184, the fired bytes, the impact position slot, +0x1189 / +0x1188.
// The gate's arithmetic and the damage request's bytes are the exe oracle's (anim_impact_oracle), not this replay's.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "../common/recording.h"
#include "msm2/anim_impact.h"

namespace ai = msm2::animimpact;
using ts::at;

namespace {

constexpr uint32_t kHeroHandle = (1u << 20) | 1u;

struct ReplayEnv final : ai::Env {
  std::span<const uint8_t> post;
  float clipTime = -1;
  int requests = 0, codes[8] = {}, impacts[8] = {};
  alignas(16) uint8_t sm[0x1000] = {}, state[0x40] = {}, hero[0x100] = {}, target[0x100] = {}, tf[0x100] = {}, htf[0x100] = {}, data[0xf8] = {};
  float hpos[3] = {}, tpos[3] = {};
  uint32_t targetHandle = 0;
  void prepare(std::span<const uint8_t> pre, std::span<const uint8_t> after, float t) {
    post = after;
    clipTime = t;
    targetHandle = at<uint32_t>(pre, 0x1154);
    std::memset(sm, 0, sizeof sm);
    std::memcpy(sm + 0x4c, &kHeroHandle, 4);
    std::memcpy(sm + 0x344 + 0x4c, &targetHandle, 4);
    const uint8_t* p = htf;
    std::memcpy(hero, &p, 8);
    p = tf;
    std::memcpy(target, &p, 8);
    for (uint8_t* a : {hero, target}) {
      const uint32_t h = a == hero ? kHeroHandle : targetHandle;
      const uint16_t g = uint16_t(h >> 20);
      const uint32_t i = h & 0xfffff;
      std::memcpy(a + 8, &g, 2);
      std::memcpy(a + 0xc, &i, 4);
    }
    for (uint8_t* t2 : {tf, htf})
      for (size_t o = 0x70; o < 0x7c; o += 4) {
        const float one = 1.0f;
        std::memcpy(t2 + o, &one, 4);
      }
    const float hp = 0.0f;
    std::memcpy(data + 0x38, &hp, 4);
    requests = 0;
  }
  bool HasMove(uint32_t m) override { return m != 0; }
  bool MoveStateIsA(uint32_t, uint32_t) override { throw std::runtime_error("finisher_impact_replay: Kind is not replayed"); }
  uint32_t MoveF2a4(uint32_t) override { throw std::runtime_error("unused"); }
  uint8_t MoveF2c2(uint32_t) override { throw std::runtime_error("unused"); }
  bool ClipPlaying(uint32_t) override { return true; }
  bool ClipTime(uint32_t, float, float* t) override {
    *t = clipTime;
    return true;
  }
  std::vector<float> ImpactTimes(uint32_t) override { throw std::runtime_error("unused"); }
  float ConfigFloat(uint32_t, uint32_t) override { throw std::runtime_error("unused"); }
  [[noreturn]] void Unhosted(const char* what) override { throw std::runtime_error(what); }
  Obj ImpactData(uint32_t) override { return data; }
  uint32_t SyncIndex(uint32_t) override { return 1; }
  Obj MoveState(uint32_t, uint32_t h) override { return h == 0x65f62a4bu ? state : nullptr; }
  Obj HeroComponent(uint32_t cls) override { return cls == 0xc24eb60 ? sm : nullptr; }
  Obj HeroActor() override { return hero; }
  uint32_t HeroHandle() override { return kHeroHandle; }
  const float* HeroPosition() override { return hpos; }
  Obj Resolve(uint32_t h) override { return h == targetHandle ? target : h == kHeroHandle ? hero : nullptr; }
  const float* ActorPosition(Obj) override { return tpos; }
  float StateDt() override { return 0.0f; }
  bool ClipFields(uint32_t, float*, float*) override { return false; }
  bool GraphHandle(uint32_t) override { return false; }
  bool GraphTime(float*) override { return false; }
  bool SyncedA(Obj) override { return false; }
  bool SyncedB(Obj, uint32_t, uint32_t) override { return false; }
  uint32_t SyncedParticipant(Obj s, uint32_t i) override {
    uint32_t v;
    std::memcpy(&v, s + 0x344 * size_t(i) + 0x4c, 4);
    return v;
  }
  void SyncedPoint(Obj, uint32_t, float out[3]) override {  // the recorded impact point: the post image's slot of the impact being hit
    std::memcpy(out, post.data() + 0x10a8, 12);
  }
  void SyncedOffset(Obj, uint32_t, const float*, const float[3], float out[3]) override { out[0] = out[1] = out[2] = 0.0f; }
  float SyncedWeight(Obj, uint32_t) override { return 0.0f; }
  void SendAttackFailed(const uint8_t*, uint32_t, uint32_t) override { throw std::runtime_error("an attack-failed event: the take's gate passed"); }
  void NewRequest(uint8_t* r) override { std::memset(r, 0, ai::kRequestSize); }
  void SetProperty(uint8_t*, uint32_t, const void*, uint32_t) override {}
  void MoveDamage(Obj, uint8_t*, uint32_t, int32_t) override {}
  void HitEffect(uint32_t, const float[3], const float[3], const float[3], uint8_t*) override {}
  void SendRequest(uint8_t*, int32_t code, int32_t impact, Obj) override {
    if (requests < 8) {
      codes[requests] = code;
      impacts[requests] = impact;
    }
    ++requests;
  }
  uint32_t JointHash(int32_t) override { return 0; }
  bool JointPosition(uint32_t, float[3]) override { return false; }
  void Special1157e70(Obj, uint32_t) override {}
  bool TargetVf20A(Obj) override { return false; }
  bool TargetVf20B(Obj) override { return false; }
  bool TargetBehavior(Obj) override { return false; }
  void TargetImpact(Obj) override {}
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recordings dir> <session>...\n", argv[0]);
    return 2;
  }
  ts::set_game_mxcsr();
  ts::Checker ck{"finisher_impact_replay"};
  for (int s = 2; s < argc; s++) {
    const ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/" + argv[s]);
    size_t fires = 0, changed = 0, gates = 0, hits = 0, impacts = 0;
    ReplayEnv e;
    // Every fire call: the clip time the post image needs.
    for (const ts::Call& c : rec.calls("fi_fire")) {
      const auto pre = c.pre_dump("self");
      const auto post = c.post_dump("self");
      if (pre.size() < ai::kSize || post.size() < ai::kSize) continue;
      float t = -1.0f;  // nothing fires
      const float nt = at<float>(pre, 0x1178);
      if (nt >= 0.0f && at<float>(post, 0x1178) == -1.0f && nt != -1.0f) t = std::fmax(t, nt);
      for (uint32_t i = 0; i < at<uint32_t>(pre, 0x1150) && i < 12; i++)
        if (pre[0x1138 + i] == 0 && post[0x1138 + i] != 0) t = std::fmax(t, at<float>(pre, 0x1078 + 4 * i));
      // Without a change the clip is before every pending time.
      if (t < 0.0f) {
        float lo = 1e30f;
        if (nt >= 0.0f) lo = nt;
        for (uint32_t i = 0; i < at<uint32_t>(pre, 0x1150) && i < 12; i++)
          if (pre[0x1138 + i] == 0) lo = std::fmin(lo, at<float>(pre, 0x1078 + 4 * i));
        t = lo < 1e30f ? lo - 1.0f : -1.0f;
      }
      e.prepare(pre, post, t);
      ai::Component comp;
      std::memcpy(comp.data(), pre.data(), ai::kSize);
      // The recorded take's flags: bit 6 of +0x1188 gates the fire (0x40).
      comp.Fire(0.0f, e);
      const uint8_t* g = comp.data();
      for (size_t o : {size_t(0x1164), size_t(0x1178), size_t(0x1184), size_t(0x10a8), size_t(0x10ac), size_t(0x10b0)})
        ck.eq_u32(at<uint32_t>(std::span<const uint8_t>(g, ai::kSize), o), at<uint32_t>(post, o), ("fire +" + std::to_string(o)).c_str(), c.frame);
      ck.eq_bytes({g + 0x1138, 12}, post.subspan(0x1138, 12), "fire fired", c.frame);
      ck.eq_u32(g[0x1188], post[0x1188], "fire +0x1188", c.frame);
      changed += std::memcmp(pre.data() + 0x1138, post.data() + 0x1138, 12) != 0 || at<uint32_t>(pre, 0x1164) != at<uint32_t>(post, 0x1164);
      fires++;
    }
    // The recorded hit calls: 0xaf55e0 (mgr, code edx, impact r8d, target r9) from its pre image: the manager's +0x1164 after it is the code.
    for (const ts::Call& c : rec.calls("fi_hit")) {
      const auto pre = c.pre_dump("self");
      const auto post = c.post_dump("self");
      if (pre.size() < ai::kSize) continue;
      e.prepare(pre, post, 0.0f);
      ai::Component comp;
      std::memcpy(comp.data(), pre.data(), ai::kSize);
      const auto r = c.pre_regs();
      comp.Hit(int32_t(r.rdx), uint32_t(r.r8), e.Resolve(e.targetHandle), e);
      ck.eq_u32(at<uint32_t>(std::span<const uint8_t>(comp.data(), ai::kSize), 0x1164), at<uint32_t>(post, 0x1164), "0xaf55e0 +0x1164", c.frame);
      ck.eq_bytes({comp.data() + 0x1138, 12}, post.subspan(0x1138, 12), "0xaf55e0 fired", c.frame);
      ck.eq_u32(uint32_t(e.requests), 1, "0xaf55e0 sends one request", c.frame);
      if (e.requests) ck.eq_u32(uint32_t(e.codes[0]), uint32_t(r.rdx), "0xaf55e0 request code", c.frame);
      hits++;
    }
    // 0xaf61f0 (mgr, impact edx, &pending r8): the take's call hit its target (post +0x1164 = 2, the impact's point stored in the slot).
    for (const ts::Call& c : rec.calls("fi_impact")) {
      const auto pre = c.pre_dump("self");
      const auto post = c.post_dump("self");
      if (pre.size() < ai::kSize) continue;
      e.prepare(pre, post, 0.0f);
      ai::Component comp;
      std::memcpy(comp.data(), pre.data(), ai::kSize);
      const auto r = c.pre_regs();
      bool pending = true;
      comp.HitImpact(uint32_t(r.rdx), &pending, e);
      const std::span<const uint8_t> g(comp.data(), ai::kSize);
      ck.eq_u32(at<uint32_t>(g, 0x1164), at<uint32_t>(post, 0x1164), "0xaf61f0 +0x1164", c.frame);
      for (size_t o : {size_t(0x10a8), size_t(0x10ac), size_t(0x10b0)}) ck.eq_u32(at<uint32_t>(g, o), at<uint32_t>(post, o), "0xaf61f0 impact point", c.frame);
      const int32_t kind = at<int32_t>(pre, 0x1168);
      const bool targets = (kind == 2 || kind == 5 || kind == 6) && at<uint32_t>(pre, 0x1160) != 0;  // the other punches hit nothing here
      ck.eq_u32(uint32_t(e.requests), targets ? 1 : 0, "0xaf61f0 sends a request iff the move targets", c.frame);
      if (e.requests) {
        ck.eq_u32(uint32_t(e.codes[0]), 2, "0xaf61f0 request code", c.frame);
        ck.eq_u32(uint32_t(e.impacts[0]), uint32_t(r.rdx), "0xaf61f0 request impact", c.frame);
      }
      impacts++;
    }
    // The gate: the take's 0xaf9be0 calls returned true (rax low byte); the scripted world must say the same.
    for (const ts::Call& c : rec.calls("fi_notarget")) {
      const auto pre = c.pre_dump("self");
      if (pre.size() < ai::kSize) continue;
      e.prepare(pre, c.post_dump("self"), 0.0f);
      ai::Component comp;
      std::memcpy(comp.data(), pre.data(), ai::kSize);
      const auto r = c.pre_regs();
      const uint8_t pos[12] = {};
      const bool g = comp.Gate(int32_t(r.rdx), (r.r8 & 0xff) != 0, r.r9 ? reinterpret_cast<const float*>(pos) : nullptr, e);
      ck.eq_u32(g, uint32_t(c.post_regs().rax & 0xff) != 0, "0xaf9be0 result", c.frame);
      gates++;
    }
    std::printf("%s: %zu fires (%zu that changed the manager), %zu gates, %zu hits, %zu impact calls\n", argv[s], fires, changed, gates, hits, impacts);
  }
  return ck.report();
}
