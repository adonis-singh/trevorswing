// Differential test of HeroStateSwingLocal::Update 0x133bf70: every recorded call is replayed from the driver
// pre-state; hooked callees answer from the recording in order (collider, attach transform and message
// effects come from their post dumps); the driver after the call must match.
#include "msm2/state.h"
#include "tree.h"

#include <cstring>

using namespace msm2;
using namespace msm2::state;

namespace {

struct RecordedEnv final : SwingUpdateEnv {
  const st::Node& c;
  ts::Checker& chk;
  SwingLocal& s;
  const SwingLocal& post;
  bool preHeld;
  ActorClock clk;
  double now;
  size_t cur = 0;
  bool desync = false;

  RecordedEnv(const st::Node& c, ts::Checker& chk, SwingLocal& s, const SwingLocal& post, double now)
      : c(c), chk(chk), s(s), post(post), preHeld(s.heldRelease != 0), now(now) {
    clk = st::load<ActorClock>(c.pre_dump("actor"), 0x90);
  }
  const st::Node* take(const char* name) {
    if (desync) return nullptr;
    const st::Node* k = cur < c.kids.size() ? c.kids[cur] : nullptr;
    if (!k || k->name() != name) {
      chk.eq_u32(1, 0, (std::string("port calls ") + name + ", recording calls " + (k ? k->name() : "nothing")).c_str(),
                 c.frame);
      desync = true;
      return nullptr;
    }
    cur++;
    return k;
  }
  void copy_post(const st::Node* k, const char* label, size_t off, size_t len) {
    auto d = k->post_dump(label);
    std::memcpy(reinterpret_cast<uint8_t*>(&s) + off, d.data() + (label[0] == 'd' ? off : 0), len);
  }

  // Not hooked (0x1056720 has 179 callers): without a pending buffered jump the event is the post value
  // of +0x719, or true when a window opened.
  bool JumpEvent() override { return preHeld ? false : (post.heldRelease || post.forceAfter); }
  float ArcAngle(const Vec3& a, const Vec3& b, const Vec3& d) override {
    auto k = take("Swing_ArcAngles");
    if (!k) return 0.0f;
    chk.eq_bytes({(const uint8_t*)&a, 12}, k->pre_dump("a"), "arc input world attach", c.frame);
    chk.eq_bytes({(const uint8_t*)&b, 12}, k->pre_dump("b"), "arc input +0x404", c.frame);
    chk.eq_bytes({(const uint8_t*)&d, 12}, k->pre_dump("c"), "arc input +0x5bc", c.frame);
    return st::load<float>(k->post_dump("arc"));
  }
  uint32_t WindowCount() override {
    uint32_t n = 0;
    while (cur + n < c.kids.size() && c.kids[cur + n]->name() == "fn_1f945f0") n++;
    return n;
  }
  SwingJumpWindow w{};
  const SwingJumpWindow& Window(uint32_t) override {
    if (auto k = take("fn_1f945f0")) w = st::load<SwingJumpWindow>(k->post_dump("e"));
    return w;
  }
  void ColliderUpdate(float) override {
    if (auto k = take("fn_14686c0")) {
      copy_post(k, "col", 0x140, 0x250);
      copy_post(k, "wp", 0x390, 8);
    }
  }
  void AttachTransform() override {
    if (auto k = take("fn_1339720")) copy_post(k, "drv", 0x490, 0x64);
  }
  Quat PlatformYaw() override {
    auto k = take("fn_3534300");
    return k ? st::load<Quat>(k->post_dump("q")) : Quat{};
  }
  void SendUpdate() override {
    if (auto k = take("fn_3678e20")) copy_post(k, "drv", 0x108, 4);
  }
  float TimeInState() override { return msm2::state::TimeInState(clk, now, s.enterTime); }
};

}  // namespace

static const std::set<std::string> kHooks = {
      "HeroStateSwingLocal_Update", "Swing_ArcAngles", "fn_1339720", "fn_14686c0", "fn_1f945f0", "fn_3534300",
      "fn_3678e20"};

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_swing_update"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_swing_update"};
    st::Tree tree(rec, kHooks);
    for (const st::Node* c : tree.calls("HeroStateSwingLocal_Update")) {
      SwingLocal s = st::load<SwingLocal>(c->pre_dump("drv"));
      SwingLocal post = st::load<SwingLocal>(c->post_dump("drv"));
      FrameClock clk = st::load<FrameClock>(c->pre_dump("clock"));
      RecordedEnv env(*c, chk, s, post, clk.now);
      SwingUpdate(s, clk.now, c->pre_regs().xmm_f(1), env);
      if (env.desync) continue;
      if (env.cur != c->kids.size()) {
        chk.eq_u32(1, 0, ("recording has further calls from " + c->kids[env.cur]->name()).c_str(), c->frame);
        continue;
      }
      chk.eq_bytes({(const uint8_t*)&s, sizeof s}, c->post_dump("drv"), "driver post-state", c->frame);
    }
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
