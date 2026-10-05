// Recorded check of TransitionWallRunInnerCorner 0x1128a70 (port/wallrun/innercorner.cpp) on harness/hook/specs/
// testset/wallrun.spec sessions: every call from the wall run's CheckTransitions (wrx_tm_wrmove with its inputs) runs
// the port on the recorded inputs, its engine calls answered from their hooks (wric_fan, wric_ray, wric_hitpos,
// wric_var, wric_cam); the ray ends, the HeroTransitionManager writes (+0xab4, +0xac0), the request's fields
// (SSM_RequestState inside the call) and the result are compared.
// Usage: wallrun_innercorner_replay <recordings> <test set>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <string>

#include "msm2/wallrun_innercorner.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;

namespace {

constexpr uint64_t kWallRunMove = 0xb25edc0;
const char* const kHooks[] = {"wric_fan", "wric_ray", "wric_hitpos", "wric_var", "wric_cam"};

std::span<const uint8_t> bytes(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

// Hook call counters are per hook; the file order of the records orders calls across hooks.
const ts::CallRecord* first(const ts::Call& c) { return c.pre ? c.pre : c.post; }

struct Replay final : InnerCornerCalls {
  ts::Checker& k;
  const ts::Call& call;
  uint64_t img;
  std::map<std::string, std::deque<const ts::Call*>>& q;
  const ts::Call* request;  // SSM_RequestState inside the call, if any
  int rays = 0, cams = 0, requests = 0;
  Replay(ts::Checker& kk, const ts::Call& c, uint64_t base, std::map<std::string, std::deque<const ts::Call*>>& qq,
         const ts::Call* r)
      : k(kk), call(c), img(base), q(qq), request(r) {}
  const ts::Call& take(const char* hook) {
    std::deque<const ts::Call*>& d = q[hook];
    if (d.empty() || first(*d.front()) > call.post) {
      std::fprintf(stderr, "frame %llu: the port calls %s, the recording has no more calls\n",
                   (unsigned long long)call.frame, hook);
      __builtin_trap();
    }
    const ts::Call* c = d.front();
    d.pop_front();
    return *c;
  }
  bool LaneFan(Vec3* point, Vec3* normal, uint32_t* handle) override {
    const ts::Call& c = take("wric_fan");
    if (!uint8_t(c.post_regs().rax)) return false;
    std::memcpy(point, c.post_dump("pt").data(), 12);
    std::memcpy(normal, c.post_dump("n").data(), 12);
    std::memcpy(handle, c.post_dump("h").data(), 4);
    return true;
  }
  double Now() override { return ts::at<double>(call.pre_dump("g_now"), 0); }
  void RayBegin() override {}
  bool Ray(const Vec3& from, const Vec3& to, Vec3* pos) override {
    const ts::Call& c = take("wric_ray");
    k.eq_bytes(bytes(&from, 12), c.pre_dump("from"), "ray from", call.frame);
    k.eq_bytes(bytes(&to, 12), c.pre_dump("to"), "ray to", call.frame);
    ++rays;
    if (!c.post_regs().rax) return false;
    if (pos) std::memcpy(pos, take("wric_hitpos").post_dump("p").data(), 12);
    return true;
  }
  void RayEnd() override {}
  float WallRunAngle() override {
    const ts::Call& c = take("wric_var");
    k.eq_u32(c.pre_regs().r8 & 0xffffffff, 0x4c4ff823, "graph variable hash", call.frame);
    return ts::at<float>(c.post_dump("val"), 0);
  }
  void CameraCornerReset() override {
    take("wric_cam");
    ++cams;
  }
  void SetLast(const Vec3& n, double until) override {
    const std::span<const uint8_t> last = call.post_dump("last");
    k.eq_bytes(bytes(&n, 12), last.subspan(0, 12), "TM +0xab4", call.frame);
    k.eq_bytes(bytes(&until, 8), last.subspan(0xc, 8), "TM +0xac0", call.frame);
  }
  bool Request(const InnerCornerRequest& r) override {
    if (!request) {
      std::fprintf(stderr, "frame %llu: the port requests, the recording has no request\n",
                   (unsigned long long)call.frame);
      __builtin_trap();
    }
    ++requests;
    const ts::Call& c = *request;
    request = nullptr;
    k.eq_u32(uint32_t(c.pre_regs().rdx - img), uint32_t(kWallRunMove), "request class", call.frame);
    const std::span<const uint8_t> d = c.pre_dump("data");
    k.eq_bytes(bytes(&r.point, 12), d.subspan(0x2c, 12), "request point", call.frame);
    k.eq_bytes(bytes(&r.normal, 12), d.subspan(0x38, 12), "request normal", call.frame);
    k.eq_bytes(bytes(&r.up, 12), d.subspan(0x44, 12), "request up", call.frame);
    k.eq_u32(r.anim, ts::at<uint32_t>(d, 0x5c), "request anim", call.frame);
    k.eq_bytes(bytes(&r.angle, 4), d.subspan(0x60, 4), "request WallRun_Angle", call.frame);
    k.eq_u32(1, d[0x68], "request +0x68", call.frame);
    return uint8_t(c.post_regs().rax) != 0;
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallrun_innercorner_replay"};
  uint64_t total = 0;
  for (const std::string& dir : ts::testset(argv[1], argv[2])) {
    const ts::Recording rec = ts::Recording::load(
        dir, {"wrx_tm_wrmove", "wric_fan", "wric_ray", "wric_hitpos", "wric_var", "wric_cam", "SSM_RequestState"});
    const ts::HookDef* h = rec.hook_by_name("wrx_tm_wrmove");
    bool inputs = false;
    if (h)
      for (const ts::DumpDef& d : h->dumps) inputs |= d.label == "g_now";
    if (!inputs || !rec.hook_by_name("wric_fan")) {
      std::printf("%s: no inner corner inputs (wallrun.spec before wric_*)\n", dir.c_str());
      continue;
    }
    std::map<std::string, std::deque<const ts::Call*>> q;
    std::map<std::string, std::vector<ts::Call>> keep;
    for (const char* name : kHooks) {
      keep[name] = rec.calls(name);
      for (const ts::Call& c : keep[name]) q[name].push_back(&c);
    }
    const std::vector<ts::Call> requests = rec.calls("SSM_RequestState");
    const uint64_t before = k.checked;
    int calls = 0, granted = 0, rays = 0, sharp = 0;
    for (const ts::Call& c : rec.calls("wrx_tm_wrmove")) {
      const ts::Call* request = nullptr;
      for (const ts::Call& r : requests)
        if (r.pre > c.pre && r.pre < c.post) request = &r;
      const std::span<const uint8_t> tm = c.pre_dump("tm"), last = c.pre_dump("last");
      const InnerCornerInput in{ts::at<Vec3>(tm, 0), ts::at<Vec3>(tm, 0x5c), ts::at<Vec3>(last, 0),
                                ts::at<double>(last, 0xc)};
      const Vec3 n = ts::at<Vec3>(c.pre_dump("n"), 0), v = ts::at<Vec3>(c.pre_dump("v"), 0);
      Replay p(k, c, rec.image_base, q, request);
      const bool got = TransitionWallRunInnerCorner(in, n, v, c.pre_regs().xmm_f(3), p);
      k.eq_u32(got, uint8_t(c.post_regs().rax), "result", c.frame);
      if (p.requests == 0) k.eq_bytes(c.post_dump("last"), last, "TM +0xab4..+0xac7 unchanged", c.frame);
      ++calls;
      granted += got;
      rays += p.rays;
      sharp += p.cams;
    }
    for (const char* name : kHooks)
      if (!q[name].empty()) {
        std::fprintf(stderr, "%s: %zu %s calls left over\n", dir.c_str(), q[name].size(), name);
        k.failed++;
      }
    total += k.checked - before;
    std::printf("%s: %d calls, %d inner corners (%d sharp), %d rays, %llu checks\n", dir.c_str(), calls, granted, sharp,
                rays, (unsigned long long)(k.checked - before));
  }
  if (!total) std::printf("no inner corner recordings\n");
  return k.report();
}
