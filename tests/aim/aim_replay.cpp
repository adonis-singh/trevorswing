// port/anim/aim.cpp (AimAngleGeneratorLocal update 0xf68eb0) replayed on recordings made with
// harness/hook/specs/testset/aim.spec:
// each update starts from the generator before the call; its inputs come from the dumps (dt from aim_dt, the look
// origin's target from aim_ospring, the stick from aim_stick, actor and camera from the image after the call) and
// the whole 0x1c0-byte image after the call must match. Sources other than the stick and the camera decline. The
// frame step (aim_wall, the batch 0xf67600) must give the recorded +0x1bc from the macro bits and the hero's up.
#include <cstdio>
#include <cstring>

#include "../common/recording.h"
#include "msm2/anim_aim.h"

namespace {

using msm2::Mat4;
using msm2::Vec3;
using msm2::anim::AimGenerator;

struct Sub {
  const ts::Call* dt = nullptr;
  const ts::Call* ospring = nullptr;
  const ts::Call* stick = nullptr;
};

struct World final : msm2::anim::AimWorld {
  const AimGenerator& post;
  const ts::Call& c;
  const Sub& s;
  float stickMin, deadZone, yawLimit;
  World(const AimGenerator& p, const ts::Call& call, const Sub& sub)
      : post(p), c(call), s(sub), stickMin(ts::at<float>(call.pre_dump("stk"), 0)),
        deadZone(ts::at<float>(call.pre_dump("stk"), 8)), yawLimit(ts::at<float>(call.pre_dump("ylim"), 0)) {}
  float Dt() override { return s.dt->post_regs().xmm_f(0); }
  float FrameTime() override { return float(msm2::narrow(msm2::sd(ts::at<double>(c.pre_dump("clock"), 8)))); }
  Mat4 ActorTransform() override { return post.actor; }
  Mat4 Camera() override { return post.camera; }
  bool HeadPoint(Vec3* p) override {
    *p = s.ospring ? ts::at<Vec3>(s.ospring->pre_dump("tgt"), 0) : post.originLocal;
    return true;
  }
  Vec3 BoundsPoint() override { std::abort(); }
  bool LookJoint(Vec3* p) override {
    *p = post.jointLocal;
    return true;
  }
  float YawLimit() override { return yawLimit; }
  float StickMin() override { return stickMin; }
  float StickDeadZone() override { return deadZone; }
  bool LookAt(Vec3*) override { return false; }
  bool Component2b8(Vec3*) override { return false; }
  bool Combat(Vec3*) override { return false; }
  bool F67e50(Vec3*, float) override { return false; }
  bool CameraTarget(Vec3*) override { return false; }
  bool F686e0(Vec3*) override { return false; }
  bool F682b0(Vec3*) override { return false; }
  bool Macro100000() override { return false; }
  int32_t CameraTargetMode() override { return 0; }
  Vec3 StickWorld(const msm2::stick::Args&, float* mag) override {
    if (!s.stick) std::abort();
    *mag = (s.stick->post_regs().rax & 0xff) ? stickMin : 0.0f;
    return ts::at<Vec3>(s.stick->post_dump("dir"), 0);
  }
};

// The sub-hook call recorded between the update's pre and post records on the same thread, or null (records are in
// time order; sequence numbers count per hook).
const ts::Call* inside(const std::vector<ts::Call>& v, size_t& i, const ts::Call& u) {
  while (i < v.size() && v[i].pre < u.pre) ++i;
  if (i < v.size() && v[i].post < u.post && v[i].pre->tid == u.pre->tid) return &v[i++];
  return nullptr;
}

uint64_t session(ts::Checker& k, const std::string& dir) {
  const ts::Recording rec = ts::Recording::load(dir, {"aim_upd", "aim_dt", "aim_ospring", "aim_stick"});
  if (!rec.hook_by_name("aim_upd")) return 0;
  const std::vector<ts::Call> upd = rec.calls("aim_upd"), dts = rec.calls("aim_dt"),
                              osp = rec.calls("aim_ospring"), stk = rec.calls("aim_stick");
  const uint64_t before = k.checked;
  size_t idt = 0, iosp = 0, istk = 0;
  for (const ts::Call& c : upd) {
    Sub s{inside(dts, idt, c), inside(osp, iosp, c), inside(stk, istk, c)};
    if (!s.dt) std::abort();
    AimGenerator a, post;
    std::memcpy(&a, c.pre_dump("aim").data(), sizeof a);
    std::memcpy(&post, c.post_dump("aim").data(), sizeof post);
    World w(post, c, s);
    msm2::anim::AimUpdate(a, uint8_t(c.pre_regs().rdx), w);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&a), sizeof a}, c.post_dump("aim"), "generator after the update",
               c.frame);
  }
  const std::vector<ts::Call> wall = rec.calls("aim_wall");
  for (const ts::Call& c : wall) {
    AimGenerator a{};
    msm2::anim::AimFrame(a, ts::at<uint32_t>(c.pre_dump("macro"), 0) & 0x4000, ts::at<Vec3>(c.pre_dump("up"), 0));
    k.eq_u32(a.f1bc, ts::at<uint16_t>(c.pre_dump("wall"), 0), "frame step +0x1bc", c.frame);
  }
  std::printf("%s: %zu aim updates, %zu frame steps\n", dir.c_str(), upd.size(), wall.size());
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"aim_replay"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0;
  for (const std::string& d : dirs) n += session(k, d);
  if (!n) {
    std::printf("no aim recordings\n");
    return 1;
  }
  return k.report();
}
