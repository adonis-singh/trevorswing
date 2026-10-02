// Differential test of HeroStateSwingLocal::OnEnter 0x132f260: every recorded call is replayed from the driver
// pre-state and the recorded transition data. Hooked callees answer from the recording in call order; the
// port-swing callee 0x1333910 must see the recorded driver pre-state, then its post-state is applied;
// InitVelocity 0x13371b0 is ported (its hook supplies the mover and hunter inputs); the attach transform (+0x490..+0x4f3), the collider init (+0x140..+0x390), the StateValues and
// the stick angle (+0x684) are applied from their post dumps. The driver after the call must match.
#include "msm2/state_enter.h"
#include "tree.h"

#include <cstring>

using namespace msm2;
using namespace msm2::state;

namespace {

struct RecordedEnv final : SwingEnterEnv {
  const st::Node& c;
  ts::Checker& chk;
  SwingLocal& s;
  const SwingLocal& post;
  uint64_t drvAddr, img;
  size_t cur = 0;
  bool desync = false;
  Mat4 xf;
  FrameClock clk;
  float drvScale;
  SwingMotionSpeedParams sp;
  SwingDragItem drag;

  RecordedEnv(const st::Node& c, ts::Checker& chk, SwingLocal& s, const SwingLocal& post, uint64_t img)
      : c(c), chk(chk), s(s), post(post), img(img) {
    drvAddr = c.pre_regs().rcx;
    xf = st::load<Mat4>(c.pre_dump("xform"));
    clk = st::load<FrameClock>(c.pre_dump("clock"));
    drvScale = st::load<float>(c.pre_dump("drv"), 0x18);
    sp = st::load<SwingMotionSpeedParams>(c.pre_dump("spd"));
    drag = st::load<SwingDragItem>(c.pre_dump("drag"));
  }

  void fail(const std::string& what) {
    chk.eq_u32(1, 0, what.c_str(), c.frame);
    desync = true;
  }
  const st::Node* peek(const char* name) {
    if (desync) return nullptr;
    const st::Node* k = cur < c.kids.size() ? c.kids[cur] : nullptr;
    if (!k || k->name() != name) {
      fail(std::string("port calls ") + name + ", recording calls " + (k ? k->name() : "nothing"));
      return nullptr;
    }
    return k;
  }
  const st::Node* take(const char* name) {
    const st::Node* k = peek(name);
    if (k) cur++;
    return k;
  }
  void arg(const st::Node* k, uint64_t got, uint64_t want, const char* what) {
    chk.eq_u32((uint32_t)(got ^ want) | (uint32_t)((got ^ want) >> 32), 0, (k->name() + " " + what).c_str(), c.frame);
  }
  size_t off(const void* p) const { return (const uint8_t*)p - (const uint8_t*)&s; }
  void copy_post(const st::Node* k, size_t from, size_t to) {
    auto d = k->post_dump("drv");
    std::memcpy((uint8_t*)&s + from, d.data() + from, to - from);
  }
  // A port-swing callee on the driver: the port's driver must equal the recorded pre-state, then the
  // recorded post-state is applied.
  const st::Node* driver_callee(const char* name) {
    auto k = take(name);
    if (!k) return nullptr;
    arg(k, k->pre_regs().rcx, drvAddr, "rcx");
    chk.eq_bytes({(const uint8_t*)&s, sizeof s}, k->pre_dump("drv"), (k->name() + " driver pre-state").c_str(), c.frame);
    copy_post(k, 0, sizeof s);
    return k;
  }

  // 0x34d2e50 is not hooked (548 callers): the handle is the value the attach transform saw at +0x48c.
  uint32_t AttachHandle(const uint8_t*) override {
    auto k = peek("fn_1339720");
    return k ? st::load<uint32_t>(k->post_dump("drv"), 0x48c) : 0;
  }
  void AttachTransform() override {
    auto k = take("fn_1339720");
    if (!k) return;
    arg(k, k->pre_regs().rcx, drvAddr, "rcx");
    copy_post(k, 0x490, 0x4f4);
  }
  Vec3 Position() override { return {xf.r[3].x, xf.r[3].y, xf.r[3].z}; }
  float Dt() override { return (float)clk.frameDt * drvScale; }
  const Mat4& Transform() override { return xf; }
  void SetStateValue(uint8_t* sv, uint8_t v) override {
    auto k = take("statevalue_set");
    if (!k) return;
    arg(k, k->dump_addr(1, "sv"), drvAddr + off(sv), "sv");
    auto d = k->post_dump("sv");
    chk.eq_u32(d[0], v, "statevalue_set value", c.frame);
    std::memcpy(sv, d.data(), 8);
  }
  void UpdateInputAndConfig() override {
    if (auto k = driver_callee("Swing_UpdateInputAndConfig")) chk.eq_u32(k->pre_regs().xmm_u(1), 0, "0x1333910 dt", c.frame);
  }
  // InitVelocity 0x13371b0 is ported: its hook only checks that the port reaches it with the recorded driver
  // and supplies the mover and hunter inputs.
  const st::Node* iv = nullptr;
  Vec3 MoverVelocity() override {
    iv = take("fn_13371b0");
    if (!iv) return {};
    arg(iv, iv->pre_regs().rcx, drvAddr, "rcx");
    chk.eq_bytes({(const uint8_t*)&s, sizeof s}, iv->pre_dump("drv"), "fn_13371b0 driver pre-state", c.frame);
    std::vector<uint8_t> m(sizeof(MoverStandard));
    auto d = iv->pre_dump("mover");
    std::memcpy(m.data(), d.data(), d.size());
    return state::MoverVelocity(st::load<MoverStandard>(m), true);
  }
  void HunterVelOverride(Vec3* v) override {
    if (!iv) return;
    auto h = iv->pre_dump("hunt");
    if (st::load<uint8_t>(h, 0xc)) *v = st::load<Vec3>(h, 0);
  }
  float HunterCamTurnBlend() override { return iv ? st::load<float>(iv->pre_dump("hunt"), 0xfb84 - 0xfa78) : 0.0f; }
  Vec3 TangentVel(const Vec3& vel, const Vec3& pos) override {
    auto k = take("Swing_TangentVel");
    if (!k) return {};
    arg(k, k->pre_regs().rcx, drvAddr, "rcx");
    arg(k, k->pre_regs().r8, drvAddr + off(&s.vel), "r8");
    chk.eq_bytes({(const uint8_t*)&vel, 12}, k->pre_dump("v"), "TangentVel velocity", c.frame);
    chk.eq_bytes({(const uint8_t*)&pos, 12}, k->pre_dump("p"), "TangentVel position", c.frame);
    auto stk = k->pre_dump("stk");
    arg(k, st::load<uint8_t>(stk, 0), 1, "clampDown");
    arg(k, st::load<uint64_t>(stk, 8), 0, "prevDir");
    arg(k, st::load<uint64_t>(stk, 16), 0, "pivot");
    return st::load<Vec3>(k->post_dump("out"));
  }
  // 0x3505f00 is not hooked (340 callers): the message type pointers are process constants, taken from the
  // driver post-state.
  uint64_t MessageType(const char* name) override {
    if (!std::strcmp(name, "HeroStateSwingUpdate")) return post.msgUpdate;
    if (!std::strcmp(name, "HeroStateSwingAction")) return post.msgAction;
    fail(std::string("unknown message type ") + name);
    return 0;
  }
  void ColliderInit() override {
    auto k = take("fn_1466c90");
    if (!k) return;
    arg(k, k->pre_regs().rcx, drvAddr + 0x140, "rcx");
    arg(k, k->pre_regs().rdx, drvAddr, "rdx");
    copy_post(k, 0x140, 0x391);
  }
  void TrackerEntryPenalty() override {
    if (auto k = take("fn_f2ed10")) chk.eq_f32(k->pre_regs().xmm_f(3), 0.5f, "0xf2ed10 xmm3", c.frame);
  }
  void TrackerSwingEnter() override { take("fn_f32690"); }
  const SwingMotionSpeedParams& SpeedParams() override {
    chk.eq_u32(st::load<uint64_t>({(const uint8_t*)&s, sizeof s}, 0x3a0) == c.dump_addr(0, "spd"), 1,
               "driver +0x3a0 is trk+0x480", c.frame);
    return sp;
  }
  const SwingDragItem& DragItem() override {
    chk.eq_u32(st::load<uint64_t>({(const uint8_t*)&s, sizeof s}, 0x3a8) == c.dump_addr(0, "drag"), 1,
               "driver +0x3a8 is trk+0x708", c.frame);
    return drag;
  }
  float StickPolar(float* angle) override {
    auto k = take("fn_348a6b0");
    if (!k) return 0.0f;
    arg(k, k->pre_regs().rdx, 0x4453c00, "rdx");
    arg(k, k->pre_regs().r8, 0x73420c96, "r8");
    arg(k, k->dump_addr(1, "ang"), drvAddr + off(angle), "angle");
    *angle = st::load<float>(k->post_dump("ang"));
    return st::load<float>(k->post_dump("mag"));
  }
  void MacroState() override {
    if (auto k = take("macro_set")) arg(k, k->pre_regs().rdx, 0x1000, "rdx");
  }
  uint32_t TmF7d0() override { return st::load<uint32_t>(c.pre_dump("tm7d0")); }
  void CacheD0Flag() override {}
  void CameraEnter() override { take("fn_105ea30"); }
  void Cache2d8Mode() override {}
  // Actor_FindComponent 0x29bd860 on [actor+0x80] (table of {key, value}, u16 count at +0x88): linear probe
  // from the home slot, stopping at an empty key. The spec dumps the home slot and the next three.
  uint32_t ComponentF1c() override {
    auto a = c.pre_dump("actor");
    uint16_t n = st::load<uint16_t>(a, 0x88);
    uint64_t key = img + 0xb2621c0;
    auto slots = c.pre_dump("cslot");
    uint32_t home = (uint32_t)(key >> 4) & (n - 1u);
    if (n == 0 || home * 16 != 0x21c0) {
      std::fprintf(stderr, "component 0xb2621c0 home slot is not +0x21c0 (table size %u) at frame %llu\n", n,
                   (unsigned long long)c.frame);
      std::abort();
    }
    for (uint32_t i = 0; i < 4; i++) {
      uint64_t k = st::load<uint64_t>(slots, i * 16);
      if (k == key) {
        if (i != 0) {
          std::fprintf(stderr, "component 0xb2621c0 in probe slot %u, value not dumped at frame %llu\n", i,
                       (unsigned long long)c.frame);
          std::abort();
        }
        return st::load<uint32_t>(c.pre_dump("comp"));
      }
      if (k == 0) return 0;
    }
    std::fprintf(stderr, "component probe beyond the dumped slots at frame %llu\n", (unsigned long long)c.frame);
    std::abort();
  }
  uint32_t ActorHandle() override {
    auto a = c.pre_dump("actor");
    return ((st::load<uint16_t>(a, 8) & 0x7ffu) << 20) | (st::load<uint32_t>(a, 0xc) & 0xfffffu);
  }
  void EnterEvent(uint32_t) override {}
  void Subscribe(int) override {}
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_swing_enter"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_swing_enter"};
    st::Tree tree(rec, {"HeroStateSwingLocal_OnEnter", "state_enter", "fn_1339720", "statevalue_set",
                        "Swing_UpdateInputAndConfig", "fn_13371b0", "Swing_TangentVel", "fn_1466c90", "fn_f2ed10",
                        "fn_f32690", "fn_348a6b0", "macro_set", "fn_105ea30"});
    for (const st::Node* c : tree.calls("HeroStateSwingLocal_OnEnter")) {
      SwingLocal s = st::load<SwingLocal>(c->pre_dump("drv"));
      SwingLocal post = st::load<SwingLocal>(c->post_dump("drv"));
      SwingEnterData d = st::load<SwingEnterData>(c->pre_dump("data"));
      RecordedEnv env(*c, chk, s, post, rec.image_base);
      // State::OnEnter (state.spec hook) runs inside the ported StateDriverBase::OnEnter.
      if (!c->kids.empty() && c->kids[0]->name() == "state_enter") env.cur++;
      SwingOnEnter(s, d, env);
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
