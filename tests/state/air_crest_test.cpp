// Differential test of HeroStateJumpOverLedgeLocal / HeroStateWallRunTopCrestLocal entry and exit
// (port/state/air_crest.cpp): the OnEnters 0x12f35c0 / 0x1434000 after their JumpOnEnter (OverLedgeEnterTail,
// TopCrestEnterTail; JumpOnEnter is state_fall_enter's), CheckTransitions 0x12f3970 and OnExit 0x12f39d0 after its
// JumpLocal_OnExit (state_air_onexit's). Every recorded call is replayed from its pre-state (the OnEnters with the
// hero speed JumpOnEnter writes, data +0x5c); engine calls answer from the recording and must come in the recorded
// order with the recorded arguments. Results, the driver tail (+0x3a0..) and HeroCameraManager +0x14c..+0x158 must
// match the recorded post-state. Sessions recorded before air_crest.spec had `post xf` on crest_platform take the
// platform matrix from the recorded result with unit scale.
// Usage: state_air_crest <recordings> <test set>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>

#include "msm2/state_air_crest.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

void eq_u64(ts::Checker& chk, uint64_t got, uint64_t want, const char* what, uint64_t frame) {
  chk.eq_bytes({(const uint8_t*)&got, 8}, {(const uint8_t*)&want, 8}, what, frame);
}

// The recorded calls made inside one recorded call, consumed in order.
struct Replay {
  const st::Node& on;
  ts::Checker& chk;
  size_t next = 0;
  bool desync = false;
  Replay(const st::Node& n, ts::Checker& c) : on(n), chk(c) {}
  bool done() {
    if (desync) return false;
    if (next != on.kids.size()) {
      std::fprintf(stderr, "frame %llu: recording has further calls from %s: %s\n", (unsigned long long)on.frame,
                   on.name().c_str(), on.kids[next]->name().c_str());
      chk.eq_u32(0, 1, "call order", on.frame);
      return false;
    }
    return true;
  }
  const st::Node* kid(const char* name) {
    if (desync) return nullptr;
    if (next >= on.kids.size() || on.kids[next]->name() != name) {
      std::fprintf(stderr, "frame %llu: expected %s, recording has %s\n", (unsigned long long)on.frame, name,
                   next < on.kids.size() ? on.kids[next]->name().c_str() : "no further call");
      chk.eq_u32(0, 1, "call order", on.frame);
      desync = true;
      return nullptr;
    }
    return on.kids[next++];
  }
};

struct EnterCalls final : Replay, OverLedgeEnterCalls {
  const std::vector<uint8_t>& postDrv;
  uint8_t cam[13];
  EntityTransform xf{};
  int platFromResult = 0;

  EnterCalls(const st::Node& n, ts::Checker& c, const std::vector<uint8_t>& post) : Replay(n, c), postDrv(post) {}
  LedgeRef BuildLedgeRef(const uint8_t (&handle)[8], float t, bool flag) override {
    LedgeRef r{};
    const st::Node* k = kid("crest_ledgeref");
    if (!k) return r;
    const ts::Regs& g = k->pre_regs();
    uint64_t h;
    std::memcpy(&h, handle, 8);
    eq_u64(chk, h, g.rdx, "LedgeRef_Build handle", on.frame);
    chk.eq_u32(__builtin_bit_cast(uint32_t, t), g.xmm_u(2), "LedgeRef_Build t", on.frame);
    chk.eq_u32(flag, uint8_t(g.r9), "LedgeRef_Build flag", on.frame);
    auto out = k->post_dump("out");
    std::memcpy(&r, out.data(), std::min(out.size(), sizeof r));
    return r;
  }
  uint32_t ResolveHandle(const uint8_t (&)[8]) override {
    const st::Node* k = kid("crest_handle");
    return k ? st::load<uint32_t>(k->post_dump("out")) : 0;
  }
  const EntityTransform* PlatformTransform(uint32_t) override {
    const st::Node* k = kid("crest_platform");
    if (!k || !k->post_regs().rax) return nullptr;
    const bool hasXf = std::any_of(k->hook->dumps.begin(), k->hook->dumps.end(),
                                   [](auto& d) { return d.phase == 1 && d.label == "xf"; });
    if (hasXf) {
      auto d = k->dump(1, "xf");
      if (!d) return nullptr;
      xf = st::load<EntityTransform>(*d);
      return &xf;
    }
    xf.m = st::load<Mat4>(postDrv, 0x3a4);
    xf.scale = {1.0f, 1.0f, 1.0f};
    platFromResult++;
    return &xf;
  }
  void CameraHold() override {
    const st::Node* k = kid("crest_cam1061090");
    if (!k) return;
    const ts::Regs& g = k->pre_regs();
    eq_u64(chk, g.rdx, 0, "0x1061090 arg 2", on.frame);
    eq_u64(chk, g.r9, 0x18, "0x1061090 arg 4", on.frame);
    auto m = k->pre_dump("m");
    auto c1c0 = on.pre_dump("cam1c0");
    chk.eq_bytes(m.subspan(0, 16), c1c0.subspan(0x30, 16), "0x1061090 position", on.frame);
  }
  void CameraTopCrest() override { kid("crest_cam12f4be0"); }
  void CameraHintSet(const Vec3& v) override {
    std::memcpy(cam, &v, 12);
    cam[12] = 1;
  }
};

struct CheckCalls final : Replay, OverLedgeCheckCalls {
  using Replay::Replay;
  bool Pickup() override {
    const st::Node* k = kid("fn_1130c50");
    if (!k) return false;
    chk.eq_u32(uint8_t(k->pre_regs().rdx), 1, "HTM vf+0x758 arg", on.frame);
    return uint8_t(k->post_regs().rax);
  }
  bool JumpChecks() override {
    const st::Node* k = kid("HeroStateJumpLocal_CheckTransitions");
    return k && uint8_t(k->post_regs().rax);
  }
};

struct ExitCalls final : Replay, OverLedgeExitCalls {
  using Replay::Replay;
  bool hasCam = false;
  uint8_t cam[13];
  void JumpOnExit() override { kid("HeroStateJumpLocal_OnExit"); }
  void LedgeEvent(uint32_t) override {}  // 0x2a3eea0 is not hooked for this caller
  void CameraHintClear() override {
    if (hasCam) std::memset(cam, 0, sizeof cam);
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_air_crest"};
  const std::set<std::string> keep = {"OverLedgeLocal_OnEnter",
                                      "TopCrestLocal_OnEnter",
                                      "crest_ledgeref",
                                      "crest_handle",
                                      "crest_platform",
                                      "crest_cam1061090",
                                      "crest_cam12f4be0",
                                      "OverLedgeLocal_CheckTransitions",
                                      "fn_1130c50",
                                      "HeroStateJumpLocal_CheckTransitions",
                                      "OverLedgeLocal_OnExit",
                                      "HeroStateJumpLocal_OnExit"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_air_crest"};
    st::Tree tree(rec, keep);
    std::set<const st::Node*> inTop;
    int n = 0, nTop = 0, nPlat = 0, nFromResult = 0;
    auto run = [&](const st::Node& on, const st::Node* top) {
      auto pre = on.pre_dump("drv");
      auto post = top ? top->post_dump("drv") : on.post_dump("drv");
      std::vector<uint8_t> want(post.begin(), post.end());
      alignas(16) uint8_t buf[0x4f8]{};
      std::memcpy(buf, pre.data(), pre.size());
      const OverLedgeData d = st::load<OverLedgeData>(on.pre_dump("data"));
      FallDriver& s = *reinterpret_cast<FallDriver*>(buf);
      OverLedgeTail& t = *reinterpret_cast<OverLedgeTail*>(buf + 0x3a0);
      s.hspeed = d.hspeed;
      EnterCalls calls(on, chk, want);
      std::memcpy(calls.cam, on.pre_dump("cam14c").data(), 13);
      OverLedgeEnterTail(s, t, d, calls);
      if (top) TopCrestEnterTail(t, *reinterpret_cast<TopCrestTail*>(buf + 0x498));
      if (!calls.done()) return;
      const size_t end = top ? 0x4f8 : 0x498;
      chk.eq_bytes({buf + 0x3a0, end - 0x3a0}, {want.data() + 0x3a0, end - 0x3a0},
                   top ? "0x1434000 driver tail" : "0x12f35c0 driver tail", on.frame);
      chk.eq_bytes({calls.cam, 13}, on.post_dump("cam14c").subspan(0, 13), "HeroCameraManager +0x14c", on.frame);
      n++;
      nTop += top != nullptr;
      nPlat += t.plat.r[3].x != 0.0f || t.plat.r[3].y != 0.0f || t.plat.r[3].z != 0.0f;
      nFromResult += calls.platFromResult;
    };
    for (const st::Node* top : tree.calls("TopCrestLocal_OnEnter")) {
      if (top->kids.size() != 1 || top->kids[0]->name() != "OverLedgeLocal_OnEnter") {
        chk.eq_u32(0, 1, "TopCrest OnEnter without one OverLedge OnEnter", top->frame);
        continue;
      }
      inTop.insert(top->kids[0]);
      run(*top->kids[0], top);
    }
    for (const st::Node* on : tree.calls("OverLedgeLocal_OnEnter"))
      if (!inTop.count(on)) run(*on, nullptr);
    int nCheck = 0, nTaken = 0, nExit = 0, nClear = 0;
    for (const st::Node* on : tree.calls("OverLedgeLocal_CheckTransitions")) {
      auto pre = on->pre_dump("drv");
      const OverLedgeTail t = st::load<OverLedgeTail>(pre, 0x3a0);
      CheckCalls calls(*on, chk);
      const bool got = OverLedgeCheckTransitions(st::load<float>(pre, 0x25c), t, calls);
      if (!calls.done()) continue;
      chk.eq_u32(got, uint8_t(on->post_regs().rax), "0x12f3970 result", on->frame);
      nCheck++;
      nTaken += got;
    }
    for (const st::Node* on : tree.calls("OverLedgeLocal_OnExit")) {
      auto pre = on->pre_dump("drv");
      auto post = on->post_dump("drv");
      alignas(16) uint8_t buf[0x4f8]{};
      std::memcpy(buf, pre.data(), pre.size());
      OverLedgeTail& t = *reinterpret_cast<OverLedgeTail*>(buf + 0x3a0);
      ExitCalls calls(*on, chk);
      auto cam = on->dump(0, "cam14c");
      calls.hasCam = cam.has_value();
      if (cam) std::memcpy(calls.cam, cam->data(), 13);
      nClear += t.camHint != 0;
      OverLedgeOnExit(t, calls);
      if (!calls.done()) continue;
      chk.eq_bytes({buf + 0x3a0, pre.size() - 0x3a0}, post.subspan(0x3a0), "0x12f39d0 driver tail", on->frame);
      if (cam) chk.eq_bytes({calls.cam, 13}, on->post_dump("cam14c").subspan(0, 13), "0x12f39d0 camera", on->frame);
      nExit++;
    }
    std::fprintf(stderr, "%s: %d OnEnters (%d TopCrest), %d on a platform (%d matrices from the result); %d "
                 "CheckTransitions (%d taken); %d OnExits (%d camera hints cleared)\n",
                 st::session_name(dir).c_str(), n, nTop, nPlat, nFromResult, nCheck, nTaken, nExit, nClear);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
