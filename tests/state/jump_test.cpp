// Differential test of HeroTransitionManager::TransitionSwingJump 0x111a4b0: every recorded call is replayed
// from its pre-state; the HeroStateSwingJump request fields, the decision and the transition manager after
// the call must match.
#include "msm2/state.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

struct RecordedEnv final : SwingJumpEnv {
  const st::Node& c;
  ts::Checker& chk;
  uint64_t img;
  size_t cur = 0;
  bool desync = false;

  RecordedEnv(const st::Node& c, ts::Checker& chk, uint64_t img) : c(c), chk(chk), img(img) {}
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

  uint8_t TrackerFcd0() override { auto k = take("fn_f2fcd0"); return k ? (uint8_t)k->post_regs().rax : 0; }
  void TrackerF32fc0(uint8_t) override {}
  bool RequestSwingJump(const SwingJumpRequest& r) override {
    auto k = take("SSM_RequestState");
    if (!k) return false;
    chk.eq_u32((uint32_t)(k->pre_regs().rdx - img), 0xb2544a0, "RequestState class", c.frame);
    auto m = k->pre_dump("data");
    auto u32 = [&](uint32_t v, size_t o, const char* what) { chk.eq_u32(v, st::load<uint32_t>(m, o), what, c.frame); };
    auto f32 = [&](float v, size_t o, const char* what) { chk.eq_f32(v, st::load<float>(m, o), what, c.frame); };
    u32(r.anim, 0x2c, "anim +0x2c");
    u32(r.hash30, 0x30, "hash +0x30");
    f32(r.dir.x, 0x34, "dir.x +0x34");
    f32(r.dir.y, 0x38, "dir.y +0x38");
    f32(r.dir.z, 0x3c, "dir.z +0x3c");
    f32(r.vy, 0x58, "vy +0x58");
    f32(r.hspeed, 0x5c, "hspeed +0x5c");
    f32(r.gravity, 0x60, "gravity +0x60");
    f32(r.jumpGravity, 0x64, "jumpGravity +0x64");
    f32(r.f74, 0x74, "+0x74");
    f32(r.blend, 0x78, "blend +0x78");
    f32(r.f7c, 0x7c, "+0x7c");
    f32(r.f80, 0x80, "+0x80");
    f32(r.f84, 0x84, "+0x84");
    chk.eq_u32(r.type, st::load<uint8_t>(m, 0x91), "type +0x91", c.frame);
    chk.eq_u32(r.flags, st::load<uint16_t>(m, 0x94), "flags +0x94", c.frame);
    chk.eq_u32(r.trk97, st::load<uint8_t>(m, 0x97), "tracker +0x97", c.frame);
    chk.eq_u32(r.fa0, st::load<uint8_t>(m, 0xa0), "flags +0xa0", c.frame);
    return (k->post_regs().rax & 0xff) != 0;
  }
  bool HeroE38() override { return true; }
  void JumpEvent() override {}
};

}  // namespace

static const std::set<std::string> kHooks = {
      "SSM_RequestState", "TM_TransitionSwingJump", "fn_f2fcd0"};

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_swing_jump"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_swing_jump"};
    st::Tree tree(rec, kHooks);
    for (const st::Node* c : tree.calls("TM_TransitionSwingJump")) {
      TransitionManager tm = st::load<TransitionManager>(c->pre_dump("tm"));
      Vec3 vel = st::load<Vec3>(c->pre_dump("vel"));
      SwingJumpData d = st::load<SwingJumpData>(c->pre_dump("data"));
      Vec3 n = st::load<Vec3>(c->pre_dump("mover"), 0x60c);
      auto regs = c->pre_regs();
      uint32_t flags = st::load<uint32_t>(c->pre_dump("stk"), 0x28);
      RecordedEnv env(*c, chk, rec.image_base);
      bool got = TransitionSwingJump(tm, vel, d, (uint8_t)regs.r9, flags, n, env);
      if (env.desync) continue;
      if (env.cur != c->kids.size()) {
        chk.eq_u32(1, 0, ("recording has further calls from " + c->kids[env.cur]->name()).c_str(), c->frame);
        continue;
      }
      chk.eq_u32(got, (uint32_t)(c->post_regs().rax & 0xff), "decision", c->frame);
      chk.eq_bytes({(const uint8_t*)&tm, sizeof tm}, c->post_dump("tm"), "transition manager post-state", c->frame);
    }
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
