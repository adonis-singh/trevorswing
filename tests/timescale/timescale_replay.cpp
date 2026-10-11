// Replay of the time scale system and the ramped component (port/timescale) on the take data/recordings/dev/finisher-feel-1
// (re/specs/enemyreact/finisher_feel.spec: ts_req, ts_ramped, ts_dt, ts_update). Two parts:
//  1. every TimeScaleRamped::vf10 call (0x2dade10) of the three finishers: the recorded pre image of the component and the frame's dt (ts_dt) go
//     through RampedUpdate on the system image of the last resolve; the component's post image must equal the recorded one and the smallest scale
//     the call asked for on its channel (ts_req: the update's own and the release's) must be the one in the request slot.
//  2. every per-frame resolve (0x2dafaf0): the recorded pre image of the system (requests included) goes through Resolve with the frame's real dt
//     (the QPC step to the previous frame); channel scales, previous scales, the active channel, the flags and the reset request slots must equal
//     the recorded post image exactly, the global scale +0x10 within the real dt's uncertainty (|error| <= 0.02, a ramp frame moves 0.5).
// Answers the take does not record, so supplied: the owner exists (events are counted, not checked), the callbacks at +0x978 / +0x980 and the
// audio smoothing are not called (the dump is 0x980 bytes), the channel table is zeros.
// Usage: timescale_replay <recordings dir> <test set file> [session, default dev/finisher-feel-1]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#include "msm2/timescale.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::timescale;

namespace {
struct Env final : SystemEnv, RampedEnv {
  double dt = 0;
  Ramped* released = nullptr;
  System* sys = nullptr;
  size_t events = 0, blendOuts = 0, disables = 0;
  double RealDt() override { return dt; }
  void SetGlobalDouble(double) override {}
  void CallFirstSlow(System&) override {}
  void CallLastRestore(System&) override {}
  bool HasOwner() override { return true; }
  float ChannelTable(int) override { return 0.0f; }
  void PostEvent(uint32_t, int) override { ++events; }
  void PostSystemStart(int) override { ++events; }
  void PostSystemStop() override { ++events; }
  void PostSlowEntered() override { ++events; }
  void LogChange(float) override {}
  void Smoothed(float, System&) override {}
  void ClearSlowed(System&) override {}
  bool ActorScale(uint32_t, float*) override { return false; }
  void PostBlendOut(float, float) override { ++blendOuts; }
  void Disable() override {
    ++disables;
    released->at<uint8_t>(0x25) = (released->at<uint8_t>(0x25) & 0xfe) | 2;  // 0x29ba570 (the take: 0x01 -> 0x02): enabled off, removal pending, vf3 (the release) runs
    released->at<uint32_t>(0x34) = 0xffffffffu;  // the component's registry handle is dropped
    RampedRelease(*released, *sys);
  }
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const std::string dir = std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + (argc > 3 ? argv[3] : "dev/finisher-feel-1");
  ts::Checker k{"timescale_replay"};
  const ts::Recording rec = ts::Recording::load(dir, {"ts_req", "ts_ramped", "ts_dt", "ts_update"});
  std::map<uint64_t, uint64_t> qpc;
  for (const auto& f : rec.frames) qpc[f.index] = f.qpc;
  Env env;
  alignas(16) System sys;
  size_t updates = 0, requests = 0, resolves = 0, changed = 0, exactGlobal = 0, worst = 0;
  float worstErr = 0;

  const auto resolveCalls = rec.calls("ts_update");
  const auto rampedCalls = rec.calls("ts_ramped");
  const auto dtCalls = rec.calls("ts_dt");
  const auto reqCalls = rec.calls("ts_req");

  // ---- 1. the component's frames --------------------------------------------------------------------------------------
  for (size_t i = 0; i < rampedCalls.size(); i++) {
    const auto& c = rampedCalls[i];
    const auto pre = c.pre_dump("self"), post = c.post_dump("self");
    // The system image of the last resolve before this call.
    const ts::Call* last = nullptr;
    for (const auto& u : resolveCalls)
      if (u.post->qpc < c.pre->qpc) last = &u;
    std::memset(sys.b, 0, sizeof sys.b);
    if (last) std::memcpy(sys.b, last->post_dump("sys").data(), 0x980);
    alignas(16) Ramped comp;
    std::memset(comp.b, 0, sizeof comp.b);
    std::memcpy(comp.b, pre.data(), 0x90);
    const ts::Call* dtc = nullptr;
    for (const auto& d : dtCalls)
      if (d.pre->qpc > c.pre->qpc) {
        dtc = &d;
        break;
      }
    k.eq_u32(dtc && dtc->frame == c.frame, 1, "a clock step in the call's frame", c.frame);
    const float dt = dtc ? dtc->pre_regs().xmm_f(1) : 0.0f;
    env.dt = 1.0 / 60;
    env.sys = &sys;
    env.released = &comp;
    RampedUpdate(comp, sys, dt, env);
    k.eq_bytes({comp.b, 0x90}, post.subspan(0, 0x90), "component image after the call", c.frame);
    // The smallest scale asked for on the component's channel during the call.
    const uint32_t channel = comp.at<uint32_t>(Ramped::kChannel);
    float want = FloatFromBits(kNoRequestBits);
    uint32_t handle = 0;
    for (const auto& q : reqCalls) {
      if (q.pre->qpc < c.pre->qpc || q.pre->qpc > c.post->qpc) continue;
      const float s = q.pre_regs().xmm_f(2);
      if (q.pre_regs().rdx == channel && s < want) want = s, handle = uint32_t(q.pre_regs().r9);
    }
    const uint8_t* slot = sys.b + System::kRequests + 0x24 * channel;
    k.eq_f32(*reinterpret_cast<const float*>(slot + 4), want, "the channel's request this frame", c.frame);
    if (want != FloatFromBits(kNoRequestBits)) k.eq_u32(*reinterpret_cast<const uint32_t*>(slot), handle, "the request's handle", c.frame);
    updates++;
    requests += want != FloatFromBits(kNoRequestBits);
  }

  // ---- 2. the resolves ------------------------------------------------------------------------------------------------
  uint64_t prevFrame = 0;
  for (const auto& u : resolveCalls) {
    const auto pre = u.pre_dump("sys"), post = u.post_dump("sys");
    std::memset(sys.b, 0, sizeof sys.b);
    std::memcpy(sys.b, pre.data(), 0x980);
    auto it = qpc.find(u.frame), jt = qpc.find(u.frame - 1);
    const double dt = it != qpc.end() && jt != qpc.end() ? double(it->second - jt->second) / double(rec.qpc_freq) : 1.0 / 60;
    env.dt = dt;
    Resolve(sys, env);
    const uint8_t* g = sys.b;
    // Everything but the global scale and the slots the callbacks / smoothing own: exact.
    for (size_t off = 0x18; off < 0x978; off += 4) {
      if (off == System::kSmoothed) continue;
      k.eq_u32(*reinterpret_cast<const uint32_t*>(g + off), *reinterpret_cast<const uint32_t*>(post.data() + off), "the system image after the resolve", u.frame);
    }
    const float got = *reinterpret_cast<const float*>(g + System::kGlobal), want = *reinterpret_cast<const float*>(post.data() + System::kGlobal);
    const float err = std::fabs(got - want);
    k.checked++;
    if (err > 0.02f) {
      k.failed++;
      std::fprintf(stderr, "[timescale_replay] frame %llu global scale %g, recorded %g (dt %g)\n", (unsigned long long)u.frame, got, want, dt);
    }
    if (err > worstErr) worstErr = err, worst = u.frame;
    exactGlobal += got == want;
    changed += want != 1.0f;
    resolves++;
    prevFrame = u.frame;
  }
  (void)prevFrame;
  std::fprintf(stderr, "%zu component calls replayed (%zu asked a scale, %zu blend-out events, %zu releases), %zu resolves (%zu with a global scale below 1, %zu exact, worst error %g at frame %zu)\n",
               updates, requests, env.blendOuts, env.disables, resolves, changed, exactGlobal, worstErr, worst);
  return k.report();
}
