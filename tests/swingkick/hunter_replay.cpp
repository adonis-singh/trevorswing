// Replay of MeleeSwingPointHunter (port/abilities/swing_kick_hunter.cpp) and swingkick::WebPoint on a session recorded
// with the skw_* hooks (dev/swingkick-web): every recorded IssueSwingKickAsync 0xf3de10 (skw_hunt_issue), results
// 0xf3ed70 (skw_hunt_res), AimPoint 0xf3d860 (skw_hunt_point), AimTarget 0xf3d8f0 (skw_hunt_target) and web point
// 0x125af80 (skw_tws_web) runs through the port from its pre state. The engine answers from the records inside the
// call: the hero matrix dump, the rays' handles (skw_hunt_ray, whose from / to / modes / query flag are checked), the
// results (skw_hunt_get, skw_hunt_hit, whose handles are checked); the aim point's object position is the recorded
// post +0x94 (0x28a8970 is not recorded). The web point's hunter is the last recorded hunter state before the call;
// its aims and resets must match the skw_hunt_point / skw_hunt_reset calls inside the call, and the manager points
// the skw_setpoint call inside it. Compared bit for bit: the post component / TweakSync bytes, ray from / to, the
// SetPoint point. After the aims, the component system's words +0x20..+0x47 that 0x29ba9f0 writes are not compared
// (that engine side is not recorded).
// Usage: swingkick_hunter_replay <recordings> <session>
#include <cstdio>
#include <cstring>
#include <stdexcept>

#include "../common/recording.h"
#include "msm2/abilities_swing_kick.h"
#include "msm2/melee_swing_hunter.h"

using namespace msm2;
namespace hn = msm2::hunter;
namespace sk = msm2::swingkick;

namespace {

uint32_t fb(float f) { return __builtin_bit_cast(uint32_t, f); }

template <class T> T load(std::span<const uint8_t> d) {
  if (d.size() < sizeof(T)) throw std::runtime_error("short dump");
  T v;
  std::memcpy(&v, d.data(), sizeof v);
  return v;
}

// The calls of `v` inside `c`: same thread, pre record between c's pre and post records (records are in file order;
// a call's pre and post share one sequence number).
std::vector<const ts::Call*> inside(const std::vector<ts::Call>& v, const ts::Call& c) {
  std::vector<const ts::Call*> out;
  for (const ts::Call& x : v)
    if (x.pre > c.pre && x.pre < c.post && x.pre->tid == c.pre->tid) out.push_back(&x);
  return out;
}

struct RecHunterEngine final : hn::HunterEngine {
  ts::Checker& chk;
  uint64_t frame, base;
  Mat4 hero{};
  bool hasEntity = false;
  Vec3 entity{};
  std::vector<const ts::Call*> rays, gets, hits;
  size_t ray = 0, get = 0, hit = 0;
  int errors = 0;
  RecHunterEngine(ts::Checker& k, uint64_t f, uint64_t b) : chk(k), frame(f), base(b) {}
  Mat4 HeroMatrix() override { return hero; }
  bool EntityPos(uint32_t, Vec3* p) override {
    if (hasEntity) *p = entity;
    return hasEntity;
  }
  uint32_t IssueRay(const Vec3& from, const Vec3& to) override {
    if (ray >= rays.size()) {
      errors++;
      return 0xffff;
    }
    const ts::Call& c = *rays[ray++];
    chk.eq_bytes({(const uint8_t*)&from, 12}, c.pre_dump("from"), "ray from", frame);
    chk.eq_bytes({(const uint8_t*)&to, 12}, c.pre_dump("to"), "ray to", frame);
    const auto stk = c.pre_dump("stk");
    chk.eq_u32(stk[0], 0, "ray mode 0", frame);
    chk.eq_u32(stk[8], 2, "ray mode 2", frame);
    chk.eq_u32(uint32_t(ts::at<uint64_t>(stk, 0x10) - base), 0x541b460, "ray query name", frame);
    chk.eq_u32(ts::at<uint8_t>(c.pre_dump("params"), 0x14) & 1, 0, "query +0x14 bit 0", frame);
    return ts::at<uint32_t>(c.post_dump("out"), 0);
  }
  bool RayHit(uint32_t handle, Vec3* p) override {
    if (get >= gets.size()) {
      errors++;
      return false;
    }
    const ts::Call& c = *gets[get++];
    chk.eq_u32(handle, ts::at<uint32_t>(c.pre_dump("h"), 0), "result handle", frame);
    if (!c.post_regs().rax) return false;
    if (hit >= hits.size()) {
      errors++;
      return false;
    }
    *p = load<Vec3>(hits[hit++]->post_dump("out"));
    return true;
  }
  void SetBatchFlags(uint16_t) override {}
  void ClearBatchFlags(uint16_t) override {}
  void finish() {
    chk.eq_u32(uint32_t(ray), uint32_t(rays.size()), "rays issued", frame);
    chk.eq_u32(uint32_t(get), uint32_t(gets.size()), "results taken", frame);
    chk.eq_u32(uint32_t(hit), uint32_t(hits.size()), "hit positions", frame);
    chk.eq_u32(errors, 0, "calls beyond the recorded ones", frame);
  }
};

// Compares a component after the call. After calls that set batch flags (0x29ba9f0, not recorded) the component system's
// words +0x20..+0x47 (batch list slots +0x28 / +0x38, flag word +0x40) are taken from the recording.
void eq_comp(ts::Checker& chk, hn::Hunter got, std::span<const uint8_t> want, uint64_t frame, bool flagged) {
  if (flagged) std::memcpy(reinterpret_cast<uint8_t*>(&got) + 0x20, want.data() + 0x20, 0x28);
  for (size_t o = 0; o < sizeof got; o += 4) {
    char what[40];
    std::snprintf(what, sizeof what, "hunter +0x%03zx", o);
    chk.eq_u32(ts::at<uint32_t>({(const uint8_t*)&got, sizeof got}, o), ts::at<uint32_t>(want, o), what, frame);
  }
}

struct RecSkEngine final : sk::Engine {
  ts::Checker& chk;
  uint64_t frame;
  hn::Hunter hunter;
  hn::HunterEngine& he;
  sk::WebLinePoints* mgr;
  bool object;
  std::vector<const ts::Call*> points, resets;
  size_t point = 0, reset = 0;
  RecSkEngine(ts::Checker& k, uint64_t f, const hn::Hunter& h, hn::HunterEngine& e, sk::WebLinePoints* m, bool o)
      : chk(k), frame(f), hunter(h), he(e), mgr(m), object(o) {}
  sk::WebLinePoints* WebLineManager() override { return mgr; }
  Mat4 RootJoint() override { throw std::logic_error("hunter replay: root joint (mode 0) not recorded"); }
  Vec3 HeroPos() override { throw std::logic_error("hunter replay: hero position (mode 0) not recorded"); }
  bool HasTargetObject() override { return object; }
  bool HuntResult(Vec3* p) override {
    if (!hn::HasResult(hunter, 0)) return false;
    *p = hn::Result(hunter, 0);
    return true;
  }
  void HuntPoint(const Vec3& p) override {
    if (point >= points.size()) return void(chk.eq_u32(1, 0, "hunter aim not recorded", frame));
    chk.eq_bytes({(const uint8_t*)&p, 12}, points[point++]->pre_dump("p"), "hunter aim point", frame);
  }
  void HuntReset() override {
    if (reset >= resets.size()) return void(chk.eq_u32(1, 0, "hunter reset not recorded", frame));
    reset++;
  }
#define NO(sig) sig override { throw std::logic_error("hunter replay: " #sig); }
  NO(float AnimTime())
  NO(void SetAnimRate(float))
  NO(float PhaseElapsed())
  NO(void RootMotion(Vec3*, Vec3*))
  NO(bool WarpSample(const launch::MotionWarp&, launch::WarpSample*, float))
  NO(sk::MoverMotion Mover())
  NO(bool SweepHit(uint32_t, Vec3*))
  NO(uint32_t IssueSweep(const Vec3&, const Vec3&, float))
  NO(Vec3 AnimRootDelta(float, float))
  NO(Vec3 RootPoseT())
  NO(Mat4 RootLocator())
  NO(void Trajectory(sk::TweakSync&, const Vec3&, const Vec3&))
  NO(bool MoverTarget(Vec3*))
  NO(Vec3 HeroForward())
  NO(bool AnimTurn(const sk::TurnRequest&, Vec3*))
  NO(float AnimRate())
  NO(Vec3 TargetObjectPos())
  NO(bool RateWindowHeld())
  NO(void HoldRateWindow())
  NO(bool VerticalOffset(float*))
  NO(bool CeilingCushion(float, const Vec3&, Vec3*))
  NO(bool KickLocator(Vec3*))
  NO(bool TargetSpaceEntry())
  NO(bool TargetSpace(float, float, Vec3*))
  NO(void SetRootFrame(const Mat4&))
  NO(void InitWarp(launch::MotionWarp&))
  NO(bool MoveFlag11())
  NO(const sk::RateBand* RateBands(uint32_t*))
  NO(bool RateLocked())
  NO(Vec3 MoverVelocity())
  NO(void ReleaseRateWindow())
  NO(void DeliverDamage())
  NO(void SetPhase(sk::TweakSync&, uint8_t))
  NO(void BaseBegin())
  NO(uint32_t AnimTag(uint32_t))
  NO(float WindupDamp())
  NO(void HuntTarget(uint32_t))
  NO(void MeleeEnd())
  NO(void MeleeFlagEnd())
  NO(void StateExit())
  NO(Vec3 MeleeVelocity(float))
  NO(void ClearMoverFlags(uint32_t))
  NO(void SetMoverVyLimit(float))
  NO(void ResetRootState(bool))
  NO(void VerticalRelease())
  NO(void AirClip())
  NO(void LandClip())
  NO(void BaseExit())
  NO(void ExitAnim())
  NO(void ReleaseCushion())
  NO(void ExitChannel(uint32_t, uint32_t))
  NO(void AttackEnd())
  NO(void ExitNotify(uint32_t))
  NO(void ClearTargetingFlag())
  NO(void VerticalReset())
  NO(void ReleaseRootComp(uint32_t))
#undef NO
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: swingkick_hunter_replay <recordings> <session>\n");
    return 2;
  }
  ts::set_game_mxcsr();
  ts::Checker chk{"swingkick_hunter_replay"};
  const std::set<std::string> keep{"skw_hunt_issue", "skw_hunt_ray",   "skw_hunt_res",   "skw_hunt_get",
                                   "skw_hunt_hit",   "skw_hunt_point", "skw_hunt_target", "skw_hunt_reset",
                                   "skw_tws_web",    "skw_setpoint"};
  const auto rec = ts::Recording::load(std::string(argv[1]) + "/" + argv[2], keep);
  std::map<std::string, std::vector<ts::Call>> all;
  for (const std::string& n : keep) all[n] = rec.hook_by_name(n) ? rec.calls(n) : std::vector<ts::Call>{};
  const uint64_t base = rec.image_base;
  long raced = 0, issues = 0, results = 0, picks = 0, aims = 0, targets = 0, webs = 0, webModes[3] = {}, setPoints = 0;
  // The hunter's state after each recorded hunter call, by record (for the web point's hunter).
  std::map<const ts::CallRecord*, hn::Hunter> states;

  for (const ts::Call& c : all["skw_hunt_issue"]) {
    RecHunterEngine e(chk, c.frame, base);
    hn::Hunter h = load<hn::Hunter>(c.pre_dump("comp"));
    e.hero = load<Mat4>(c.pre_dump("hero"));
    const hn::Hunter post = load<hn::Hunter>(c.post_dump("comp"));
    e.hasEntity = (h.aim & 1) && h.target != 0;
    e.entity = post.point;
    e.rays = inside(all["skw_hunt_ray"], c);
    // The hero matrix is dumped at entry and read later; another thread may move the hero in between (seen as a ray
    // origin whose height is not the dumped one + 1.5 while x and z are the dumped ones). Then the height read is the
    // ray origin's - 1.5 (exact here).
    if (!e.rays.empty()) {
      const Vec3 from = load<Vec3>(e.rays[0]->pre_dump("from"));
      Vec4& r3 = e.hero.r[3];
      if (fb(from.x) == fb(r3.x) && fb(from.z) == fb(r3.z) && fb(from.y) != fb(float(sf(r3.y) + sf(1.5f)))) {
        r3.y = float(sf(from.y) - sf(1.5f));
        raced++;
      }
    }
    hn::IssueSwingKickRays(h, e);
    e.finish();
    eq_comp(chk, h, c.post_dump("comp"), c.frame, false);
    states[c.post] = post;
    issues++;
  }
  for (const ts::Call& c : all["skw_hunt_res"]) {
    RecHunterEngine e(chk, c.frame, base);
    hn::Hunter h = load<hn::Hunter>(c.pre_dump("comp"));
    e.hero = load<Mat4>(c.pre_dump("hero"));
    e.gets = inside(all["skw_hunt_get"], c);
    e.hits = inside(all["skw_hunt_hit"], c);
    const uint64_t found = h.found;
    hn::ReadSwingKickResults(h, e);
    e.finish();
    eq_comp(chk, h, c.post_dump("comp"), c.frame, false);
    picks += (h.found & 1) && !(found & 1);
    states[c.post] = load<hn::Hunter>(c.post_dump("comp"));
    results++;
  }
  for (const ts::Call& c : all["skw_hunt_point"]) {
    RecHunterEngine e(chk, c.frame, base);
    hn::Hunter h = load<hn::Hunter>(c.pre_dump("comp"));
    const ts::Regs& r = c.pre_regs();
    hn::AimPoint(h, load<Vec3>(c.pre_dump("p")), r.xmm_f(2), r.xmm_f(3), e);
    eq_comp(chk, h, c.post_dump("comp"), c.frame, true);
    states[c.post] = load<hn::Hunter>(c.post_dump("comp"));
    aims++;
  }
  for (const ts::Call& c : all["skw_hunt_target"]) {
    RecHunterEngine e(chk, c.frame, base);
    hn::Hunter h = load<hn::Hunter>(c.pre_dump("comp"));
    const ts::Regs& r = c.pre_regs();
    hn::AimTarget(h, uint32_t(r.rdx), r.xmm_f(2), r.xmm_f(3), e);
    eq_comp(chk, h, c.post_dump("comp"), c.frame, true);
    states[c.post] = load<hn::Hunter>(c.post_dump("comp"));
    targets++;
  }
  for (const ts::Call& c : all["skw_hunt_reset"]) {
    hn::Hunter h = load<hn::Hunter>(c.pre_dump("comp"));
    hn::Reset(h);
    states[c.pre] = h;
  }

  for (const ts::Call& c : all["skw_tws_web"]) {
    sk::TweakSync s = load<sk::TweakSync>(c.pre_dump("this"));
    const auto sets = inside(all["skw_setpoint"], c);
    auto st = states.lower_bound(c.pre);
    if (s.hunter == 1 && st == states.begin()) throw std::runtime_error("web point before any recorded hunter state");
    const hn::Hunter hunter = s.hunter == 1 ? std::prev(st)->second : hn::Hunter{};
    // The manager: the SetPoint's record, else (mode 1 sets it whenever there is one) none in mode 1.
    alignas(16) uint8_t mgr[0x170] = {};
    if (!sets.empty()) std::memcpy(mgr, sets[0]->pre_dump("mgr").data(), sizeof mgr);
    const bool present = !sets.empty() || s.hunter != 1;
    RecHunterEngine he(chk, c.frame, base);
    RecSkEngine e(chk, c.frame, hunter, he, present ? reinterpret_cast<sk::WebLinePoints*>(mgr + 0xc8) : nullptr,
                  s.object != 0);
    e.points = inside(all["skw_hunt_point"], c);
    e.resets = inside(all["skw_hunt_reset"], c);
    const sk::TweakSync s0 = s;
    sk::WebPoint(s, e);
    chk.eq_bytes({(const uint8_t*)&s, sizeof s}, c.post_dump("this"), "0x125af80 TweakSync", c.frame);
    chk.eq_u32(uint32_t(e.point), uint32_t(e.points.size()), "hunter aims", c.frame);
    chk.eq_u32(uint32_t(e.reset), uint32_t(e.resets.size()), "hunter resets", c.frame);
    if (!sets.empty()) {
      const sk::WebLinePoints& m = *reinterpret_cast<const sk::WebLinePoints*>(mgr + 0xc8);
      chk.eq_u32(uint32_t(m.mask), 0x7ff, "SetPoint mask", c.frame);
      chk.eq_u32(sets.size(), 1, "SetPoint calls", c.frame);
      chk.eq_u32(uint32_t(sets[0]->pre_regs().r8), 0xffffffffu, "SetPoint index", c.frame);
      for (const Vec3& p : m.points) chk.eq_bytes({(const uint8_t*)&p, 12}, sets[0]->pre_dump("p"), "SetPoint point", c.frame);
      setPoints++;
    }
    if (s0.hunter >= 0 && s0.hunter <= 2) webModes[s0.hunter]++;
    webs++;
  }
  std::printf("swingkick_hunter_replay %s: %ld ray issues (%ld with the hero moved after the dump), %ld results (%ld picks), %ld aims at a point, %ld at a "
              "target, %ld web points (modes 0/1/2 %ld %ld %ld, %ld set points)\n",
              argv[2], issues, raced, results, picks, aims, targets, webs, webModes[0], webModes[1], webModes[2], setPoints);
  return chk.report();
}
