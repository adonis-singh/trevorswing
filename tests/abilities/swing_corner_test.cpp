// Differential test of the swing corner driver: update 0x1385fa0 (with speed, target speed, motion and the
// SwingCornerCollision queries), OnEnter 0x1384bb0 and CheckTransitions 0x1384e80. Each recorded call is
// replayed from its pre-state; hooked callees answer from the recording and must be called in the recorded
// order with the recorded arguments; the driver must end bit-identical except for the fields written by
// unported effect/animation/audio code.
#include <cstdio>
#include <set>

#include "../state/tree.h"
#include "msm2/abilities_swing_corner.h"
#include "msm2/state.h"

using namespace msm2;
using namespace msm2::abilities;

namespace {

// Direct hooked callees of one call, restricted to the names the port models, consumed in order.
struct Kids {
  std::vector<const st::Node*> list;
  size_t cur = 0;
  ts::Checker& chk;
  uint64_t frame;
  bool desync = false;
  Kids(const st::Node& c, const std::set<std::string>& names, ts::Checker& chk) : chk(chk), frame(c.frame) {
    for (auto* k : c.kids)
      if (names.count(k->name())) list.push_back(k);
  }
  const st::Node* take(const char* name) {
    if (desync) return nullptr;
    if (cur >= list.size() || list[cur]->name() != name) {
      std::string what = std::string("port calls ") + name + ", recording has " +
                         (cur < list.size() ? list[cur]->name() : std::string("no more calls"));
      chk.eq_u32(1, 0, what.c_str(), frame);
      desync = true;
      return nullptr;
    }
    return list[cur++];
  }
  void done() {
    if (!desync) chk.eq_u32((uint32_t)(list.size() - cur), 0, "unconsumed recorded calls", frame);
  }
  void f32(const st::Node* k, float got, float want, const char* what) {
    chk.eq_f32(got, want, (k->name() + " " + what).c_str(), frame);
  }
  void v3(const st::Node* k, const Vec3& got, std::span<const uint8_t> want, const char* what) {
    chk.eq_bytes({(const uint8_t*)&got, 12}, want.subspan(0, 12), (k->name() + " " + what).c_str(), frame);
  }
};

struct Env final : SwingCornerEnv {
  Kids& k;
  const SwingCornerLocal& post;
  int* floorCalls;
  Env(Kids& k, const SwingCornerLocal& post, int* floorCalls) : k(k), post(post), floorCalls(floorCalls) {}
  uint32_t CollisionHandle() override { return post.collision; }
  void PathStart(const Vec3& pivot, const Vec3& vel, float len) override {
    if (auto* c = k.take("sc_path_start")) {
      k.v3(c, pivot, c->pre_dump("pivot"), "pivot");
      k.v3(c, vel, c->pre_dump("vel"), "vel");
      k.f32(c, len, c->pre_regs().xmm_f(3), "length");
    }
  }
  void PathResults() override { k.take("sc_path_results"); }
  float PathRadius(float slack) override {
    auto* c = k.take("sc_path_radius");
    if (!c) return 0.0f;
    k.f32(c, slack, c->pre_regs().xmm_f(1), "slack");
    return c->post_regs().xmm_f(0);
  }
  float arc = 0.0f;
  void ArcPoll() override {
    if (auto* c = k.take("sc_arc_poll")) arc = st::load<float>(c->post_dump("arc"));
  }
  float ArcDistance() override { return arc; }
  void ArcIssue(const Vec3& pivot, const Vec3& vel) override {
    if (auto* c = k.take("sc_arc_issue")) {
      k.v3(c, pivot, c->pre_dump("pivot"), "pivot");
      k.v3(c, vel, c->pre_dump("vel"), "vel");
    }
  }
  // The handle table is not recorded: a marked-up corner takes the recorded result.
  bool CornerFloor(uint32_t handle, float* y) override {
    if (!handle) return false;
    ++*floorCalls;
    *y = post.floorY;
    return true;
  }
  void Momentum3(const char* name, float rate, float cap, float decay) {
    if (auto* c = k.take(name)) {
      auto& r = c->pre_regs();
      k.f32(c, rate, r.xmm_f(1), "rate");
      k.f32(c, cap, r.xmm_f(2), "cap");
      k.f32(c, decay, r.xmm_f(3), "decay delay");
    }
  }
  void AeroMomentum(float rate, float cap, float decay) override { Momentum3("trk_aero_momentum", rate, cap, decay); }
  void Momentum(float rate, float cap, float decay) override { Momentum3("trk_momentum", rate, cap, decay); }
  void MoverSet(const Vec3& pos, const Vec3& facing) override {
    if (auto* c = k.take("mover_set")) {
      k.v3(c, pos, c->pre_dump("pos"), "position");
      k.v3(c, facing, c->pre_dump("face"), "facing");
    }
  }
  void Effect(float) override {}
  void Anim(float) override {}
  void StartSound() override {}
  void SlowTimescale(float) override {}
};

SwingCornerFrame frame_of(const st::Node& c, const SwingCornerLocal& d, bool mover) {
  SwingCornerFrame f{};
  auto clk = st::load<state::ActorClock>(c.pre_dump("actor"), 0x90);
  f.t = state::TimeInState(clk, st::load<double>(c.pre_dump("clock")), d.enterTime);
  auto xf = st::load<EntityTransform>(c.pre_dump("xform"));
  f.heroPos = {xf.m.r[3].x, xf.m.r[3].y, xf.m.r[3].z};
  if (mover) {
    f.moverGroundY = st::load<float>(c.pre_dump("mgy"));
    f.moverGrounded = st::load<uint8_t>(c.pre_dump("mgr"));
    f.tm802 = st::load<uint8_t>(c.pre_dump("tm802"));
  }
  return f;
}

// Driver bytes written by unported code: effect +0x184, sound +0x198, anim +0x1a0, slow time +0x1a6.
void mask_unported(SwingCornerLocal& got, const SwingCornerLocal& want) {
  got.effect = want.effect, got.sound = want.sound, got.anim = want.anim, got.slowTime = want.slowTime;
}

const std::set<std::string> kUpdateKids = {"sc_path_start", "sc_path_results", "sc_path_radius", "sc_arc_poll",
                                           "sc_arc_issue",  "trk_aero_momentum", "trk_momentum", "mover_set"};

struct EnterEnv final : SwingCornerEnterEnv {
  const SwingCornerLocal& post;
  const state::MoverStandard& mover;
  EnterEnv(const SwingCornerLocal& post, const state::MoverStandard& m) : post(post), mover(m) {}
  void BaseEnter() override {}
  bool Markup(const uint32_t*, uint32_t* handle, uint8_t* allow) override {
    *handle = post.corner, *allow = post.boost;
    return post.corner != 0;
  }
  Vec3 MoverVelocity() override { return state::MoverVelocity(mover, true); }
  void TrackerFlag() override {}
  void Register() override {}
};

struct CheckEnv final : SwingCornerCheckEnv {
  Kids& k;
  uint64_t img;
  bool requested = false;
  CheckEnv(Kids& k, uint64_t img) : k(k), img(img) {}
  bool al(const char* name) {
    auto* c = k.take(name);
    return c && (c->post_regs().rax & 0xff);
  }
  bool WallRun() override { return al("TM_TransitionWallRun"); }
  bool Swing() override { return al("TM_TransitionSwing"); }
  bool Jump() override { return al("TM_TransitionJump"); }
  bool RollHeld() override { return al("sc_roll_held"); }
  float HeroGravity() override {
    auto* c = k.take("fn_f2fcf0");
    return c ? c->post_regs().xmm_f(0) : 0.0f;
  }
  bool RequestJump(const SwingCornerExit& e) override {
    auto* c = k.take("hero_request_transition");
    if (!c) return false;
    requested = true;
    k.chk.eq_u32((uint32_t)(c->pre_regs().rdx - img), 0xb245e90, "request class HeroStateJump", k.frame);
    auto d = c->pre_dump("data");
    k.chk.eq_u32(st::load<uint32_t>(d, 0x2c), 0x72d0676f, "request anim +0x2c", k.frame);
    k.v3(c, e.dir, d.subspan(0x34), "direction +0x34");
    k.f32(c, e.vy, st::load<float>(d, 0x58), "vy +0x58");
    k.f32(c, e.hspeed, st::load<float>(d, 0x5c), "hspeed +0x5c");
    k.f32(c, e.gravity, st::load<float>(d, 0x60), "gravity +0x60");
    k.f32(c, e.jumpGravity, st::load<float>(d, 0x64), "jump gravity +0x64");
    return c->post_regs().rax & 0xff;
  }
};

const std::set<std::string> kCheckKids = {"TM_TransitionWallRun", "TM_TransitionSwing", "TM_TransitionJump",
                                          "sc_roll_held", "fn_f2fcf0", "hero_request_transition"};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"abilities_swing_corner"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("sc_update")) {
      std::printf("%s: no swing corner hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    st::Tree tree(rec);
    ts::Checker chk{"abilities_swing_corner " + st::session_name(dir)};
    int nUpd = 0, nPhase[3] = {}, nEnter = 0, nCheck = 0, nExit = 0, nFloor = 0;

    for (auto* c : tree.calls("sc_update")) {
      auto d = st::load<SwingCornerLocal>(c->pre_dump("drv"));
      const auto want = st::load<SwingCornerLocal>(c->post_dump("drv"));
      auto cfg = st::load<SwingCornerConfig>(c->pre_dump("cfg"));
      auto f = frame_of(*c, d, true);
      if (d.phase < 3) nPhase[d.phase]++;
      Kids k(*c, kUpdateKids, chk);
      Env env(k, want, &nFloor);
      SwingCornerUpdate(d, cfg, f, c->pre_regs().xmm_f(1), env);
      k.done();
      mask_unported(d, want);
      chk.eq_bytes({(const uint8_t*)&d, sizeof d}, {(const uint8_t*)&want, sizeof want}, "driver after update", c->frame);
      nUpd++;
    }

    for (auto* c : tree.calls("sc_enter")) {
      const auto want = st::load<SwingCornerLocal>(c->post_dump("drv"));
      auto d = want;
      std::memset((uint8_t*)&d + 0x140, 0xcd, 0x38);  // fields OnEnter writes: corner .. radius
      std::memset((uint8_t*)&d + 0x17c, 0xcd, 0x2c);  // phase .. end
      std::memcpy(d.pad17d, want.pad17d, 3), std::memcpy(d.pad15d, want.pad15d, 3), d.pad1a7 = want.pad1a7;
      auto td = st::load<SwingCornerTD>(c->pre_dump("td"));
      auto xf = st::load<EntityTransform>(c->pre_dump("xform"));
      auto mover = st::load<state::MoverStandard>(c->pre_dump("mover"));
      SwingCornerFrame f{};
      f.heroPos = {xf.m.r[3].x, xf.m.r[3].y, xf.m.r[3].z};
      Kids k(*c, {}, chk);
      Env env(k, want, &nFloor);
      EnterEnv enter(want, mover);
      SwingCornerEnter(d, td, WorldMatrix(xf), f, enter, env);
      chk.eq_bytes({(const uint8_t*)&d, sizeof d}, {(const uint8_t*)&want, sizeof want}, "driver after OnEnter", c->frame);
      nEnter++;
    }

    for (auto* c : tree.calls("sc_check")) {
      auto d = st::load<SwingCornerLocal>(c->pre_dump("drv"));
      auto cfg = st::load<SwingCornerConfig>(c->pre_dump("cfg"));
      auto f = frame_of(*c, d, false);
      Kids k(*c, kCheckKids, chk);
      CheckEnv env(k, rec.image_base);
      bool r = SwingCornerCheckTransitions(d, cfg, f.t, env);
      k.done();
      chk.eq_u32(r, c->post_regs().rax & 0xff, "CheckTransitions result", c->frame);
      nCheck++;
      nExit += env.requested;
    }
    std::printf("%s: %d updates (phase 0/1/2: %d/%d/%d), %d OnEnter, %d CheckTransitions (%d exit jumps), "
                "%d marked-up corner floors taken from the recording\n",
                st::session_name(dir).c_str(), nUpd, nPhase[0], nPhase[1], nPhase[2], nEnter, nCheck, nExit, nFloor);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
