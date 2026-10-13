// Replay of HeroStateJumpToAirTargetLocal's update 0x1242560 (port/state/jump_to_air_target.cpp) on takes recorded
// with re/specs/enemyreact/jump_to_air_target.spec (the jta_* hooks). Per frame of the state: the driver's 0x1a8 bytes
// before, the frame's dt (xmm1), the hero's position (nav_hero, the hero's update of that frame) and the point 0x1242c70
// left (its post dump inside the update: the target's own inputs, its position and its BotStateKnockUpCommunicator,
// are not in the take); the driver after, bit for bit: the re-aimed arc, its step and the time left. Per entry: the
// request (target, class) against the driver's words at its first 0x1242c70. Not replayed: 0x1242c70 itself, the
// message's facing and rate (not dumped), the entry's arc (the jump config 0xf3c0d0(actor, 3) is not in the take;
// tests/host/jump_to_air_host.cpp compares the host's with the takes' acceleration), CheckTransitions (0x118 of the
// driver's 0x1a8 bytes dumped, its callees' answers not).
// Usage: state_jump_to_air_target_replay <recordings dir> [session ...]
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/state_jump_to_air_target.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

namespace {
[[noreturn]] void Die(const char* what) {
  std::fprintf(stderr, "state_jump_to_air_target_replay: %s\n", what);
  std::exit(2);
}

struct Env final : JumpToAirTargetDriverEnv {
  Vec3 pos{};
  Mat4 xf{};
  JumpToAirTargetAction sent{};
  int sends = 0;
  // The point is the take's: 0x1242c70 finds no target here.
  bool Target() override { return false; }
  Vec3 TargetPosition() override { Die("TargetPosition"); }
  bool TargetFlag8() override { Die("TargetFlag8"); }
  bool Communicator(uint8_t*, Vec3*) override { Die("Communicator"); }
  const float* TargetTransform() override { Die("TargetTransform"); }
  bool TargetPlatform(const Vec3&, const Vec3&, Vec3*) override { Die("TargetPlatform"); }
  Vec3 Position() override { return pos; }
  const Mat4& Transform() override { return xf; }
  float GraphTime() override { return 0.0f; }  // not in the take; the clip's start time is 0 in every entry (checked)
  Vec3 GraphRoot() override { Die("the clip's root before its start time"); }
  void SendAction(const JumpToAirTargetAction& a) override { sent = a, ++sends; }
  void BaseOnEnter() override { Die("OnEnter"); }
  uint64_t ActionTag() override { Die("OnEnter"); }
  uint32_t Cache178F1c() override { Die("OnEnter"); }
  bool Clip(uint32_t) override { Die("OnEnter"); }
  float ClipRange(uint32_t) override { Die("OnEnter"); }
  float ClipLength() override { Die("OnEnter"); }
  bool ClipWindow(TransitionWindow&) override { Die("OnEnter"); }
  void ClipRelease() override { Die("OnEnter"); }
  void Cache108() override { Die("OnEnter"); }
  void CameraTargetId() override { Die("OnEnter"); }
  JumpMotionConfig MotionConfig() override { Die("OnEnter"); }
  void ActorFb8ca0() override { Die("OnEnter"); }
  void CameraTarget() override { Die("OnEnter"); }
  void JumpEvent() override { Die("OnEnter"); }
  void CombatD8() override { Die("OnEnter"); }
  void TargetLock() override { Die("OnEnter"); }
  bool GraphA0() override { Die("CheckTransitions"); }
  bool GraphA8() override { Die("CheckTransitions"); }
  const uint8_t* Mover() override { Die("CheckTransitions"); }
  bool Window(const TransitionWindow&, uint32_t) override { Die("CheckTransitions"); }
  bool Fall(const Vec3&) override { Die("CheckTransitions"); }
  bool Land() override { Die("CheckTransitions"); }
  void BaseOnExit() override { Die("OnExit"); }
  void TargetUnlock() override { Die("OnExit"); }
};
}  // namespace

int main(int argc, char** argv) {
  ts::Checker k{"state_jump_to_air_target_replay"};
  std::vector<std::string> sessions;
  for (int i = 2; i < argc; i++) sessions.push_back(argv[i]);
  if (sessions.empty()) sessions = {"dev/jumptoair-1", "dev/jumptoair-3"};
  size_t frames = 0, entries = 0, reaimed = 0;
  for (const auto& name : sessions) {
    const ts::Recording rec = ts::Recording::load(std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + name,
                                                  {"jta_d2560", "jta_d2c70", "jta_p18d0", "nav_hero"});
    const auto updates = rec.calls("jta_d2560"), points = rec.calls("jta_d2c70"), heroes = rec.calls("nav_hero"),
               enters = rec.calls("jta_p18d0");
    size_t pi = 0, hi = 0;
    for (const ts::Call& u : updates) {
      if (!u.post) Die("an update without its post record");
      // the 0x1242c70 call inside this update (the next call after the update's own: a call's number is given at its start), and the hero's update of the frame
      while (pi < points.size() && (points[pi].frame < u.frame || (points[pi].frame == u.frame && points[pi].seq < u.seq))) ++pi;
      if (pi == points.size() || !points[pi].post || points[pi].frame != u.frame) Die("an update without its 0x1242c70");
      const ts::Call& pt = points[pi];
      // (the hero's update runs on another thread: paired by the frame, one call a frame)
      while (hi < heroes.size() && heroes[hi].frame < u.frame) ++hi;
      if (hi == heroes.size() || heroes[hi].frame != u.frame) Die("an update without the hero's transform");
      if (hi + 1 < heroes.size() && heroes[hi + 1].frame == u.frame) Die("two hero updates in one frame");
      JumpToAirTargetDriver d;
      if (u.pre_dump("drv").size() != sizeof d) Die("the driver's dump is not 0x1a8 bytes");
      std::memcpy(&d, u.pre_dump("drv").data(), sizeof d);
      if (d.start != 0.0f) Die("an entry whose clip has a start time (the clip's time is not in the take)");
      Env e;
      std::memcpy(&e.xf, heroes[hi].pre_dump("xf").data(), sizeof e.xf);
      e.pos = {e.xf.r[3].x, e.xf.r[3].y, e.xf.r[3].z};
      d.point = ts::at<Vec3>(pt.post_dump("drv"), 0x14c);
      const float left = d.time;
      JumpToAirTargetUpdate(d, u.pre_regs().xmm_f(1), e);
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, u.post_dump("drv"), "the driver after 0x1242560", u.frame);
      k.eq_u32(uint32_t(e.sends), 1, "one action message", u.frame);
      k.eq_f32(e.sent.time, left, "the message's time left", u.frame);
      ++frames, reaimed += left > 0.0f;
    }
    // the entries: the request against the driver at its first 0x1242c70 (inside OnEnter)
    for (const ts::Call& en : enters) {
      JumpToAirTargetRequest q;
      std::memcpy(&q, en.pre_dump("data").data(), sizeof q);
      size_t p = 0;
      while (p < points.size() && (points[p].frame < en.frame || (points[p].frame == en.frame && points[p].seq < en.seq))) ++p;
      if (p == points.size() || !en.post || points[p].frame != en.frame) Die("an entry without its 0x1242c70");
      JumpToAirTargetDriver d;
      std::memcpy(&d, points[p].pre_dump("drv").data(), sizeof d);
      const JumpToAirTargetRequest base = JumpToAirTargetRequestBase(q.typeId);
      k.eq_u32(q.size, base.size, "the request's size", en.frame);
      k.eq_u32(q.anim, base.anim, "the request's class (TM +0x138 with no class of the event)", en.frame);
      k.eq_u32(uint32_t(d.target), uint32_t(q.target), "the driver's target", en.frame);
      k.eq_u32(uint32_t(d.target >> 32), uint32_t(q.target >> 32), "the driver's target (high word)", en.frame);
      k.eq_f32(d.point.x, 0.0f, "the point cleared before 0x1242c70 (x)", en.frame);
      k.eq_f32(d.point.y, 0.0f, "the point cleared before 0x1242c70 (y)", en.frame);
      k.eq_f32(d.point.z, 0.0f, "the point cleared before 0x1242c70 (z)", en.frame);
      k.eq_f32(d.start, 0.0f, "the clip's start time", en.frame);
      ++entries;
    }
  }
  std::fprintf(stderr, "%zu entries, %zu update frames (%zu re-aimed)\n", entries, frames, reaimed);
  if (!entries || !frames) Die("no entry in the takes");
  return k.report();
}
