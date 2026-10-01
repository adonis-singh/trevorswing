// Differential test of the air tricks: TransitionAirTrick 0x1133780, HeroStateAirTrick2 trick direction 0x12c3750,
// chain and clip selection 0x12c3350 and chain trick 0x12c30d0. Each recorded call is replayed from its pre-state;
// hooked callees answer from the recording and must be called in the recorded order with the recorded arguments.
#include <cstdio>
#include <cstring>

#include "kids.h"
#include "msm2/abilities_air_tricks.h"
#include "msm2/state_air.h"

using namespace msm2;
using namespace msm2::abilities;
using ab::Kids;

namespace {

struct TmEnv final : AirTrickEnv {
  Kids& k;
  uint64_t img;
  TmEnv(Kids& k, uint64_t img) : k(k), img(img) {}
  float HeroGravity() override {
    auto* q = k.take("at_grav");
    return q ? q->post_regs().xmm_f(0) : 0.0f;
  }
  bool Request(const AirTrickData& d) override {
    auto* q = k.take("at_req");
    if (!q) return false;
    k.u32(q, kClassHeroStateAirTrick2, (uint32_t)(q->pre_regs().rdx - img), "ClassInfo");
    auto want = q->pre_dump("data").subspan(0, sizeof d);
    uint8_t got[sizeof d], exp[sizeof d];
    std::memcpy(got, &d, sizeof d);
    std::memcpy(exp, want.data(), sizeof d);
    for (uint8_t* b : {got, exp}) {  // bytes the constructor leaves as they were on the stack
      for (size_t o : {0x1d, 0x1e, 0x1f, 0x20, 0x23, 0x93, 0x9b, 0xa1, 0xa2, 0xa3}) b[o] = 0;
      b[0x9a] &= 3;
    }
    k.chk.eq_bytes({got, sizeof d}, {exp, sizeof d}, "at_req AirTrick2 transition data", k.frame);
    return q->post_regs().rax & 0xff;
  }
};

struct DirEnv final : TrickDirEnv {
  Kids& k;
  explicit DirEnv(Kids& k) : k(k) {}
  bool TrickOn() override { return k.al("at_trickon"); }
  float StickMag() override {
    auto* q = k.take("at_stickmag");
    return q ? q->post_regs().xmm_f(0) : 0.0f;
  }
  Vec3 Stick() override {
    auto* q = k.take("at_stick");
    return q ? st::load<Vec3>(q->post_dump("out")) : Vec3{};
  }
  Vec3 CameraForward() override {
    auto* q = k.take("at_cam");
    return q ? st::load<Vec3>(q->post_dump("out")) : Vec3{};
  }
  uint32_t JumpState() override {
    auto* q = k.take("at_jstate");
    return q ? (uint32_t)q->post_regs().rax : 0;
  }
};

struct ClipEnv final : TrickClipEnv {
  Kids& k;
  const st::Node& c;
  const AirTrickProcessor& p;
  ClipEnv(Kids& k, const st::Node& c, const AirTrickProcessor& p) : k(k), c(c), p(p) {}
  bool HasGraph() override { return st::load<uint64_t>(c.pre_dump("gptr")) != 0; }
  uint64_t Component() override {
    auto* q = k.take("at_comp");
    return q ? q->post_regs().rax : 0;
  }
  uint32_t RequestClip(uint32_t clip) override {
    auto* q = k.take("at_anim");
    if (!q) return 0;
    k.u32(q, clip, (uint32_t)q->pre_regs().r8, "clip");
    k.u32(q, 0, (uint32_t)q->pre_regs().r9, "arg 4");
    k.f32(q, -1.0f, st::load<float>(q->pre_dump("stk"), 0x28), "arg 5");
    return st::load<uint32_t>(q->post_dump("out"));
  }
  uint64_t Entity(uint32_t handle) override {
    auto* q = k.take("at_ent");
    if (!q) return 0;
    k.u32(q, handle, (uint32_t)q->pre_regs().rdx, "handle");
    return q->post_regs().rax;
  }
  float Range(uint64_t entity, uint32_t key) override {
    auto* q = k.take("at_range");
    if (!q) return 0.0f;
    k.u32(q, (uint32_t)entity, (uint32_t)q->pre_regs().rdx, "entity");
    k.u32(q, key, (uint32_t)q->pre_regs().r8, "key");
    return q->post_regs().xmm_f(0);
  }
  bool ClipDone() override {
    auto* q = k.take("at_done");
    if (!q) return false;
    k.u32(q, 0, (uint32_t)q->pre_regs().rdx, "arg 2");
    return q->post_regs().rax & 0xff;
  }
  bool ClipValid(uint32_t clip) override {
    auto* q = k.take("at_animok");
    if (!q) return false;
    k.u32(q, clip, (uint32_t)q->pre_regs().rdx, "clip");
    return q->post_regs().rax & 0xff;
  }
  uint32_t OverrideClip(int32_t trick) override {
    auto* q = k.take("at_override");
    if (!q) return 0;
    k.u32(q, (uint32_t)trick, (uint32_t)q->pre_regs().rdx, "trick");
    return (uint32_t)q->post_regs().rax;
  }
  void SetClipVar(uint32_t value) override {
    auto* q = k.take("at_animvar");
    if (!q) return;
    k.u32(q, kTrickClipVar, (uint32_t)q->pre_regs().rdx, "variable");
    k.u32(q, value, (uint32_t)q->pre_regs().r8, "value");
  }
  void Reward(uint64_t comp, int32_t chainIdx, int32_t trick) override {
    auto* q = k.take("at_reward");
    if (!q) return;
    k.u32(q, (uint32_t)comp, (uint32_t)q->pre_regs().rcx, "component");
    k.u32(q, (uint32_t)chainIdx, (uint32_t)q->pre_regs().rdx, "chain");
    k.u32(q, (uint32_t)trick, (uint32_t)q->pre_regs().r8, "trick");
  }
  void Event(uint32_t) override {}
  float StateClockNow() override {
    auto clk = c.pre_dump("clock");
    const uint8_t fl = p.phase.flags;
    if (fl & 0xa) {
      std::fprintf(stderr, "air tricks: StateValue clock source %#x not modelled\n", fl);
      std::abort();
    }
    return (float)st::load<double>(clk, fl & 4 ? 0x18 : 0);
  }
};

struct CheckEnv final : AirTrickCheckEnv {
  Kids& k;
  const st::Node& c;
  CheckEnv(Kids& k, const st::Node& c) : k(k), c(c) {}
  bool Vf35() override { return k.al("at_vf35"); }
  bool Chainable() override { return k.al("at_gate"); }
  bool JumpChecks() override { return k.al("at_jcheck"); }
  bool WebZip(uint32_t flags, uint32_t type) override {
    auto* q = k.take("at_webzip");
    if (!q) return false;
    k.u32(q, flags, (uint32_t)q->pre_regs().rdx, "flags");
    k.u32(q, type, (uint32_t)q->pre_regs().r8, "type");
    k.u32(q, 0, (uint32_t)q->pre_regs().r9, "arg 4");
    return q->post_regs().rax & 0xff;
  }
  bool Tm130() override { return k.al("at_tm130"); }
  bool Tm128() override { return k.al("at_tm128"); }
  bool SwingCorner() override {
    auto* q = k.take("at_tm3c8");
    if (!q) return false;
    k.u32(q, 0, (uint32_t)q->pre_regs().rdx, "arg 2");
    k.u32(q, 0, (uint32_t)q->pre_regs().r8, "arg 3");
    return q->post_regs().rax & 0xff;
  }
  bool PointLaunch() override {
    auto* q = k.take("at_tm400");
    if (!q) return false;
    k.u32(q, 0x100010, (uint32_t)q->pre_regs().rdx, "flags");
    k.u32(q, 0, (uint32_t)q->pre_regs().r8, "arg 3");
    return q->post_regs().rax & 0xff;
  }
  bool HasMover() override { return st::load<uint64_t>(c.pre_dump("mv")) != 0; }
  float ProcessorVf28() override {
    auto* q = k.take("at_pvf28");
    return q ? q->post_regs().xmm_f(0) : 0.0f;
  }
  float Height() override { return st::load<float>(c.pre_dump("h")); }
  float LandHeight() override {
    auto* q = k.take("at_gnd");
    return q ? q->post_regs().xmm_f(0) : 0.0f;
  }
  bool Vf29() override { return k.al("at_vf29"); }
};

struct LeaveEnv final : AirTrickFallEnv {
  Kids& k;
  const st::Node& c;
  ActorXform xf{};
  bool hasXf;
  LeaveEnv(Kids& k, const st::Node& c) : k(k), c(c) {
    auto d = c.dump(0, "xf");
    hasXf = d.has_value();
    if (hasXf) xf = st::load<ActorXform>(*d);
  }
  Vec3 Velocity() override {
    for (auto* q : c.kids)
      if (q->name() == "at_fall") return st::load<Vec3>(q->pre_dump("vel"));
    k.chk.eq_u32(1, 0, "vf29 without TransitionFall", c.frame);
    return {};
  }
  float HeroGravity() override {
    auto* q = k.take("at_grav");
    return q ? q->post_regs().xmm_f(0) : 0.0f;
  }
  Vec3 LandNormal() override {
    auto* q = k.take("at_vf29n");
    return q ? st::load<Vec3>(q->pre_dump("n")) : Vec3{};
  }
  const ActorXform* Xform() override { return hasXf ? &xf : nullptr; }
  bool Fall(const Vec3& vel, const state::FallRequest& r) override {
    auto* q = k.take("at_fall");
    if (!q) return false;
    k.v3(q, vel, q->pre_dump("vel"), "velocity");
    k.u32(q, 1, (uint32_t)q->pre_regs().r8 & 0xff, "force");
    // 0x1134e30 leaves +0x55..+0x57, +0x9a..+0x9f and the high nibble of +0x99 as they were on the stack.
    const auto want = q->pre_dump("req");
    state::FallRequest got = r;
    uint8_t* g = (uint8_t*)&got;
    for (size_t i : {0x55, 0x56, 0x57, 0x9a, 0x9b, 0x9c, 0x9d, 0x9e, 0x9f}) g[i] = want[i];
    g[0x99] = (g[0x99] & 0x0f) | (want[0x99] & 0xf0);
    k.chk.eq_bytes({g, sizeof got}, want.subspan(0, sizeof got), "at_fall request", k.frame);
    return q->post_regs().rax & 0xff;
  }
  void LandedEvent() override {}
  void AfterFall() override {
    auto* q = k.take("at_vf29e");
    if (q) k.f32(q, 0.1f, q->pre_regs().xmm_f(1), "arg 2");
  }
};

struct EnterEnv final : AirTrickEnterEnv {
  Kids& k;
  uint8_t htm, cd8;
  uint32_t ent = 0;
  camera::CameraTargetBlender b{};
  const st::Node* lead = nullptr;
  EnterEnv(Kids& k, const st::Node& c)
      : k(k), htm(c.pre_dump("htm")[0]), cd8(c.pre_dump("camcd8")[0]) {}
  bool next(const char* name) const { return !k.desync && k.cur < k.list.size() && k.list[k.cur]->name() == name; }
  const uint32_t* Entity() override {
    if (!next("at_ent")) return nullptr;
    auto* q = k.take("at_ent");
    if (!(q->post_regs().rax)) return nullptr;
    ent = st::load<uint32_t>(q->post_dump("ent"));
    return &ent;
  }
  uint8_t& Htm76e() override { return htm; }
  camera::CameraTargetBlender* TargetBlender() override {
    if (!next("at_lead")) return nullptr;
    lead = k.take("at_lead");
    k.f32(lead, 3.0f, lead->pre_regs().xmm_f(1), "value");
    k.f32(lead, 2.0f, lead->pre_regs().xmm_f(2), "duration");
    b = st::load<camera::CameraTargetBlender>(lead->pre_dump("b"));
    return &b;
  }
  uint8_t& CameraCd8() override { return cd8; }
};

struct ExitEnv final : AirTrickExitEnv {
  Kids& k;
  const st::Node& j;
  uint8_t trk = 0, cd8 = 0;
  float t310[3] = {};
  uint8_t tm[0xc];
  float cfg = 0;
  camera::CameraTargetBlender b{};
  const st::Node* lead = nullptr;
  ExitEnv(Kids& k, const st::Node& j) : k(k), j(j) {
    if (auto d = j.dump(0, "trk")) trk = (*d)[0];
    if (auto d = j.dump(0, "trk310")) std::memcpy(t310, d->data(), sizeof t310);
    if (auto d = j.dump(0, "camcd8")) cd8 = (*d)[0];
    std::memcpy(tm, j.pre_dump("tm").data(), sizeof tm);
  }
  bool next(const char* name) const { return !k.desync && k.cur < k.list.size() && k.list[k.cur]->name() == name; }
  bool HasTracker() override { return j.dump(0, "trk").has_value(); }
  uint8_t& Tracker76e() override { return trk; }
  float* Tracker310() override { return t310; }
  const float* SwingConfig1098() override {
    auto* q = k.take("at_xcfg");
    if (!q || !q->post_regs().rax) return nullptr;
    cfg = st::load<float>(q->post_dump("cfg"));
    return &cfg;
  }
  bool HasCamera() override { return j.dump(0, "camcd8").has_value(); }
  uint8_t& CameraCd8() override { return cd8; }
  camera::CameraTargetBlender* TargetBlender() override {
    if (!next("at_xlead")) return nullptr;
    lead = k.take("at_xlead");
    k.f32(lead, 1.5f, lead->pre_regs().xmm_f(1), "duration");
    b = st::load<camera::CameraTargetBlender>(lead->pre_dump("b"));
    return &b;
  }
  int32_t TrickModeSetting() override {
    auto* q = k.take("at_xset");
    return q ? (int32_t)q->post_regs().rax : 0;
  }
  uint8_t& TmB00() override { return tm[8]; }
  uint32_t& TmAf8() override { return *(uint32_t*)tm; }
};

const std::set<std::string> kTmKids = {"at_grav", "at_req"};
const std::set<std::string> kExitKids = {"at_dexitj", "at_xcfg", "at_xlead", "at_xset"};
const std::set<std::string> kEnterKids = {"at_denterj", "at_ent", "at_lead"};
const std::set<std::string> kLeaveKids = {"at_vf29p", "at_grav", "at_vf29n", "at_fall", "at_vf29e"};
const std::set<std::string> kCheckKids = {"at_vf35",  "at_gate",  "at_jcheck", "at_webzip", "at_tm130", "at_tm128",
                                          "at_tm3c8", "at_tm400", "at_pvf28",  "at_gnd",    "at_vf29"};
const std::set<std::string> kDirKids = {"at_trickon", "at_stickmag", "at_stick", "at_cam", "at_jstate"};
const std::set<std::string> kClipKids = {"at_comp", "at_anim", "at_ent", "at_range", "at_done", "at_animok",
                                         "at_override", "at_animvar", "at_reward"};
const std::set<std::string> kHooks = {
    "at_anim",  "at_animok", "at_animvar", "at_cam",    "at_chain", "at_check",   "at_comp",     "at_ctrick",
    "at_denter", "at_denterj", "at_dexit", "at_dexitj", "at_dir",   "at_done",    "at_ent",      "at_fall",
    "at_gate",  "at_gnd",    "at_grav",    "at_input",  "at_jcheck", "at_jstate", "at_lead",     "at_override",
    "at_penter", "at_phase", "at_pvf28",   "at_range",  "at_req",   "at_reward",  "at_stick",    "at_stickmag",
    "at_tm",    "at_tm128",  "at_tm130",   "at_tm3c8",  "at_tm400", "at_trickon", "at_vf29",     "at_vf29e",
    "at_vf29n", "at_vf29p",  "at_vf35",    "at_webzip", "at_xcfg",  "at_xlead",   "at_xset"};

// Callees of a 0x12c3350 call with its 0x12c30d0 calls replaced by their own callees.
std::vector<const st::Node*> flat_kids(const st::Node& c) {
  std::vector<const st::Node*> out;
  for (auto* q : c.kids) {
    if (q->name() == "at_ctrick") {
      for (auto* r : q->kids)
        if (kClipKids.count(r->name())) out.push_back(r);
    } else if (kClipKids.count(q->name())) {
      out.push_back(q);
    }
  }
  return out;
}

void eq_proc(ts::Checker& chk, const AirTrickProcessor& p, std::span<const uint8_t> want, const char* what,
             uint64_t frame) {
  chk.eq_bytes({(const uint8_t*)&p, sizeof p}, want.subspan(0, sizeof p), what, frame);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"abilities_air_tricks"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(
        dir, {"at_input", "at_tm",      "at_grav",  "at_req",    "at_penter",  "at_dir",    "at_trickon", "at_stickmag",
              "at_stick", "at_cam",     "at_jstate", "at_chain", "at_ctrick",  "at_override", "at_animok", "at_comp",
              "at_anim",  "at_ent",     "at_range", "at_done",   "at_phase",   "at_reward", "at_animvar", "at_denter",
              "at_denterj", "at_lead",  "at_dexit", "at_dexitj", "at_xcfg",    "at_xlead",  "at_xset",    "at_check",
              "at_vf35",  "at_gate",    "at_jcheck", "at_webzip", "at_tm130",  "at_tm128",  "at_tm3c8",   "at_tm400",
              "at_pvf28", "at_gnd",     "at_vf29",  "at_vf29p",  "at_vf29n",   "at_fall",   "at_vf29e"});
    if (!rec.hook_by_name("at_tm")) {
      std::printf("%s: no air trick hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    st::Tree tree(rec, kHooks);
    ts::Checker chk{"abilities_air_tricks " + st::session_name(dir)};
    int nTm = 0, nTmOk = 0, nEnter = 0, nDir = 0, nClips = 0, nChain = 0, nCheck = 0, nExit = 0, nLeave = 0, nLand = 0, nDEnter = 0, nDExit = 0;

    for (auto* c : tree.calls("at_tm")) {
      state::TransitionManager tm;
      std::memset(&tm, 0, sizeof tm);
      tm.facing = st::load<Vec3>(c->pre_dump("f700"));
      tm.heroVel = st::load<Vec3>(c->pre_dump("vel"));
      auto f7c0 = c->pre_dump("f7c0");
      tm.f7c0 = st::load<int32_t>(f7c0);
      state::TmSet(tm, kTmTrickBlock, st::load<uint32_t>(f7c0, 4));
      tm.f7d4 = st::load<float>(c->pre_dump("f7d4"));
      state::TmSet(tm, kTmTrickRequested, c->pre_dump("fb02")[0]);
      const auto& r = c->pre_regs();
      Kids k(*c, kTmKids, chk);
      TmEnv env(k, rec.image_base);
      const bool ok = TransitionAirTrick(tm, st::load<state::SwingJumpData>(c->pre_dump("desc")), r.xmm_f(2),
                                         r.r9 & 0xff, c->pre_dump("stk")[0x28], st::load<uint32_t>(c->pre_dump("tid")),
                                         env);
      k.done();
      chk.eq_u32(ok, c->post_regs().rax & 0xff, "TransitionAirTrick result", c->frame);
      nTm++;
      nTmOk += ok;
    }

    for (auto* c : tree.calls("at_penter")) {
      chk.eq_u32(c->pre_dump("td")[0xa0], c->post_dump("this")[offsetof(AirTrickProcessor, f4e2)],
                 "processor OnEnter +0x4e2", c->frame);
      nEnter++;
    }

    for (auto* c : tree.calls("at_dir")) {
      auto p = st::load<AirTrickProcessor>(c->pre_dump("this"));
      Kids k(*c, kDirKids, chk);
      DirEnv env(k);
      TrickDirection(p, c->pre_regs().xmm_f(1), env);
      k.done();
      eq_proc(chk, p, c->post_dump("this"), "trick direction processor", c->frame);
      nDir++;
    }

    for (auto* c : tree.calls("at_chain")) {
      auto p = st::load<AirTrickProcessor>(c->pre_dump("this"));
      Kids k(*c, kClipKids, chk);
      k.list = flat_kids(*c);
      ClipEnv env(k, *c, p);
      TrickClips(p, st::load<HeroTrickConfig>(c->pre_dump("cfg")), env);
      k.done();
      eq_proc(chk, p, c->post_dump("this"), "trick clips processor", c->frame);
      nClips++;
    }

    for (auto* c : tree.calls("at_ctrick")) {
      auto p = st::load<AirTrickProcessor>(c->pre_dump("this"));
      Kids k(*c, kClipKids, chk);
      ClipEnv env(k, *c, p);
      ChainTrick(p, (int32_t)c->pre_regs().rdx, st::load<HeroTrickConfig>(c->pre_dump("cfg")), env);
      k.done();
      eq_proc(chk, p, c->post_dump("this"), "chain trick processor", c->frame);
      nChain++;
    }

    for (auto* c : tree.calls("at_check")) {
      auto d = st::load<AirTrickLocal>(c->pre_dump("drv"));
      Kids k(*c, kCheckKids, chk);
      CheckEnv env(k, *c);
      const bool r = AirTrickCheckTransitions(d, env);
      k.done();
      chk.eq_u32(r, c->post_regs().rax & 0xff, "AirTrick2 CheckTransitions result", c->frame);
      chk.eq_u32(d.land, c->post_dump("drv")[offsetof(AirTrickLocal, land)], "AirTrick2 driver +0x3bc", c->frame);
      nCheck++;
      nExit += r;
    }

    if (rec.hook_by_name("at_denterj"))
      for (auto* c : tree.calls("at_denter")) {
        Kids k(*c, kEnterKids, chk);
        auto* j = k.take("at_denterj");
        if (!j) continue;
        auto d = st::load<AirTrickLocal>(j->pre_dump("drv"));
        EnterEnv env(k, *c);
        AirTrickEnterTail(d, st::load<AirTrickData>(c->pre_dump("td")), env);
        k.done();
        chk.eq_bytes({(const uint8_t*)&d, sizeof d}, c->post_dump("drv"), "AirTrick2 OnEnter driver", c->frame);
        chk.eq_u32(env.htm, c->post_dump("htm")[0], "OnEnter HTM +0x76e", c->frame);
        chk.eq_u32(env.cd8, c->post_dump("camcd8")[0], "OnEnter camera +0xcd8", c->frame);
        if (env.lead)
          chk.eq_bytes({(const uint8_t*)&env.b, sizeof env.b}, env.lead->post_dump("b"), "OnEnter CameraTargetBlender",
                       c->frame);
        nDEnter++;
      }

    if (rec.hook_by_name("at_dexitj"))
      for (auto* c : tree.calls("at_dexit")) {
        Kids k(*c, kExitKids, chk);
        while (!k.list.empty() && k.list.front()->name() != "at_dexitj") k.list.erase(k.list.begin());
        auto* j = k.take("at_dexitj");
        if (!j) continue;
        ExitEnv env(k, *j);
        AirTrickExitTail(st::load<AirTrickLocal>(c->pre_dump("drv")), env);
        k.done();
        if (env.HasTracker()) {
          chk.eq_u32(env.trk, c->post_dump("trk")[0], "OnExit tracker +0x76e", c->frame);
          chk.eq_bytes({(const uint8_t*)env.t310, sizeof env.t310}, c->post_dump("trk310"), "OnExit tracker +0x310",
                       c->frame);
        }
        if (env.HasCamera()) chk.eq_u32(env.cd8, c->post_dump("camcd8")[0], "OnExit camera +0xcd8", c->frame);
        chk.eq_bytes({env.tm, sizeof env.tm}, c->post_dump("tm"), "OnExit TM +0xaf8", c->frame);
        if (env.lead)
          chk.eq_bytes({(const uint8_t*)&env.b, sizeof env.b}, env.lead->post_dump("b"), "OnExit CameraTargetBlender",
                       c->frame);
        nDExit++;
      }

    if (rec.hook_by_name("at_vf29p"))
      for (auto* c : tree.calls("at_vf29")) {
        const auto d = st::load<AirTrickLocal>(c->pre_dump("drv"));
        Kids k(*c, kLeaveKids, chk);
        auto* pp = k.take("at_vf29p");
        if (!pp) continue;
        LeaveEnv env(k, *c);
        const bool r = AirTrickLeave(d, st::load<int32_t>(pp->pre_dump("pd")), st::load<uint32_t>(pp->pre_dump("p4d8")),
                                     env);
        k.done();
        chk.eq_u32(r, c->post_regs().rax & 0xff, "AirTrick2 vf29 result", c->frame);
        nLeave++;
        nLand += d.land;
      }

    std::printf("%s: %d TransitionAirTrick (%d taken), %d processor OnEnter, %d trick direction, %d clip updates, "
                "%d chain tricks, %d driver OnEnter, %d CheckTransitions (%d exits), %d vf29 (%d landing), %d driver OnExit\n",
                st::session_name(dir).c_str(), nTm, nTmOk, nEnter, nDir, nClips, nChain, nDEnter, nCheck, nExit, nLeave,
                nLand, nDExit);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
