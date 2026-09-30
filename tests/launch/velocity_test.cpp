// Differential test of the point launch jump (HeroStateZipToPointLaunchLocal::CheckTransitions 0x13a5ae0,
// launch block) and the obstacle adjust 0x13a9170. Each recorded launch is replayed from the driver state at
// CheckTransitions entry, with the exit data set, momentum and perk queries replayed from their hooks.
// Compared: the pre-obstacle velocity and gravity and the caller's intermediates (registers at the
// 0x13a9170 call), the driver fields the block writes, the post-obstacle velocity, gravity and anim, and
// the HeroStateJump transition data.
#include <cstdio>
#include <cstring>

#include "msm2/launch.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::launch;

namespace {

template <class T>
T load(std::span<const uint8_t> d) {
  if (d.size() < sizeof(T)) {
    std::fprintf(stderr, "dump of %zu bytes, need %zu\n", d.size(), sizeof(T));
    std::abort();
  }
  T v;
  std::memcpy(&v, d.data(), sizeof(T));
  return v;
}

// Global call order: index of a call's records in the file (records of the game thread are written in
// call order).
const ts::CallRecord* g_base;
size_t pre_ix(const ts::Call& c) { return c.pre - g_base; }
size_t post_ix(const ts::Call& c) { return c.post - g_base; }

// The call of `cs` whose pre and post records enclose `inner`.
const ts::Call* enclosing(const std::vector<ts::Call>& cs, const ts::Call& inner) {
  for (auto& c : cs)
    if (pre_ix(c) < pre_ix(inner) && post_ix(c) > pre_ix(inner)) return &c;
  return nullptr;
}

std::vector<const ts::Call*> between(const std::vector<ts::Call>& cs, size_t a, size_t b) {
  std::vector<const ts::Call*> r;
  for (auto& c : cs)
    if (pre_ix(c) > a && pre_ix(c) < b) r.push_back(&c);
  return r;
}

uint64_t ret_of(const ts::Call& c) { return ts::at<uint64_t>(c.pre_dump("ret"), 0); }

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0, failed = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("pl_obstacle")) {
      std::printf("%s: no launch hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    const uint64_t img = rec.image_base;
    g_base = rec.records.data();
    ts::Checker chk{"launch_velocity " + dir};
    auto checks = rec.calls("pl_check");
    auto obst = rec.calls("pl_obstacle");
    std::vector<ts::Call> sets;
    for (const char* n : {"pl_set_default", "pl_set_3a5", "pl_set_3a9"})
      for (auto& c : rec.calls(n)) sets.push_back(c);
    auto moms = rec.calls("pl_momentum");
    auto perks = rec.calls("pl_speedperk");
    auto trans = rec.calls("hero_request_transition");

    for (auto& o : obst) {
      const ts::Call* ck = enclosing(checks, o);
      if (!ck) {
        std::fprintf(stderr, "frame %llu: pl_obstacle without an enclosing pl_check\n", (unsigned long long)o.frame);
        std::abort();
      }
      const ts::Regs& orr = o.pre_regs();
      auto drv0 = load<ZipToPointLaunchLocal>(ck->pre_dump("drv"));
      auto drvO = load<ZipToPointLaunchLocal>(o.pre_dump("drv"));
      auto drv1 = load<ZipToPointLaunchLocal>(ck->post_dump("drv"));
      auto P = load<HeroPointLaunchConfig>(o.pre_dump("plcfg"));

      LaunchInputs in{};
      in.P = &P;
      PointLaunchExitDataSet set{};
      PointLaunchMomentumExitBoostData mom[8];
      PointLaunchExitData custom{};
      PointLaunchExitSpeedPerkData perk{};
      auto sc = between(sets, pre_ix(*ck), pre_ix(o));
      if (sc.empty()) {
        custom = load<PointLaunchExitData>(o.pre_dump("elo"));
        in.Custom = &custom;
      } else {
        if (sc.size() != 1) std::abort();
        set = load<PointLaunchExitDataSet>(sc[0]->post_dump("set"));
        if (set.MomentumCount > 8) {
          std::fprintf(stderr, "frame %llu: %u momentum entries, spec dumps 8\n", (unsigned long long)o.frame,
                       set.MomentumCount);
          std::abort();
        }
        if (set.MomentumCount) std::memcpy(mom, sc[0]->post_dump("mom").data(), sizeof(mom));
        in.Set = &set;
        in.Momentum = mom;
        in.BoostPerk = sc[0]->post_regs().r12 != 0;
        for (auto* m : between(moms, pre_ix(*ck), pre_ix(o)))
          if (ret_of(*m) == img + 0x13a6244) in.TrackerMomentum = m->post_regs().xmm_f(0);
        for (auto* p : between(perks, pre_ix(*ck), pre_ix(o)))
          if (ret_of(*p) == img + 0x13a63cb) {
            perk = load<PointLaunchExitSpeedPerkData>(p->post_dump("perk"));
            in.SpeedPerk = &perk;
          }
      }
      in.ObstacleEnabled = ts::at<uint8_t>(o.pre_dump("flag"), 0) != 0;
      in.ObstacleHandleLive = drv0.ObstacleHandle != 0;

      ZipToPointLaunchLocal d = drv0;
      LaunchOut out = LaunchVelocity(d, in);
      uint64_t f = o.frame;
      std::printf(
          "  frame %llu: %s analog=%d momentum=%u stick=%g press=%g boostperk=%d fx=%u special=%d obstacle=%d "
          "ledge=%g wall=%g adjusted=%d speed=%g\n",
          (unsigned long long)f, in.Custom ? "custom" : "set", set.AllowAnalog, set.MomentumCount, drv0.Stick,
          drv0.PressTimer, in.BoostPerk, d.BoostFx, (drv0.Flags3a5 & 0x40) != 0,
          in.ObstacleEnabled && !in.ObstacleHandleLive && !(drv0.Flags3a9 & 1), drv0.LedgeHeight, drv0.WallDist,
          std::memcmp(&out.Vel, &out.PreVel, 12) != 0 || out.Vel.y != out.PreVel.y, out.Speed);

      chk.eq_f32(out.Blend, orr.xmm_f(8), "blend t (xmm8)", f);
      chk.eq_f32(out.Speed, orr.xmm_f(9), "speed (xmm9)", f);
      chk.eq_f32(out.TimeToPeak, orr.xmm_f(14), "time to peak (xmm14)", f);
      chk.eq_f32(out.PreVel.y, orr.xmm_f(7), "vUp (xmm7)", f);
      if (!in.Custom) {
        uint64_t sa = sc[0]->post_regs().rax;
        bool analog = set.AllowAnalog != 0;
        uint64_t wantLo = analog ? sa + 0x68 : sa + 0x10;
        uint64_t wantHi = !analog ? sa + 0x10 : (drv0.Stick >= 0.0f ? sa + 0x10 : sa + 0xc0);
        chk.eq_u32((uint32_t)(orr.rbx - sa), (uint32_t)(wantLo - sa), "exit data lo (rbx)", f);
        chk.eq_u32((uint32_t)(orr.rdi - sa), (uint32_t)(wantHi - sa), "exit data hi (rdi)", f);
      }
      auto pv = o.pre_dump("vel");
      chk.eq_f32(out.PreVel.x, ts::at<float>(pv, 0), "pre vel.x", f);
      chk.eq_f32(out.PreVel.y, ts::at<float>(pv, 4), "pre vel.y", f);
      chk.eq_f32(out.PreVel.z, ts::at<float>(pv, 8), "pre vel.z", f);
      chk.eq_f32(out.PreGravity, ts::at<float>(o.pre_dump("g"), 0), "pre g", f);
      chk.eq_u32(d.Anim, ts::at<uint32_t>(o.pre_dump("anim"), 0), "pre anim", f);
      chk.eq_f32(d.Power, drvO.Power, "driver +0x328 power", f);
      chk.eq_u32(d.BoostFx, drvO.BoostFx, "driver +0x39c boost fx", f);
      chk.eq_u32(d.Flags3aa, drvO.Flags3aa, "driver +0x3aa", f);

      auto qv = o.post_dump("vel");
      chk.eq_f32(out.Vel.x, ts::at<float>(qv, 0), "vel.x", f);
      chk.eq_f32(out.Vel.y, ts::at<float>(qv, 4), "vel.y", f);
      chk.eq_f32(out.Vel.z, ts::at<float>(qv, 8), "vel.z", f);
      chk.eq_f32(out.RiseGravity, ts::at<float>(o.post_dump("g"), 0), "g", f);
      chk.eq_u32(out.Anim, ts::at<uint32_t>(o.post_dump("anim"), 0), "anim", f);
      chk.eq_f32(d.RiseTime, drv1.RiseTime, "driver +0x38c rise time", f);

      // HeroStateJump transition data built at caller rbp+0x60.
      const ts::Call* tr = nullptr;
      for (auto* t : between(trans, post_ix(o), post_ix(*ck)))
        if (t->pre_regs().rdx == img + 0xb245e90) tr = t;
      if (!tr) {
        std::fprintf(stderr, "frame %llu: no HeroStateJump transition after the launch\n", (unsigned long long)f);
        std::abort();
      }
      auto jd = tr->pre_dump("data");
      chk.eq_f32(out.Vel.y, ts::at<float>(jd, 0x58), "jump vy", f);
      chk.eq_f32(out.HorzSpeed, ts::at<float>(jd, 0x5c), "jump horizontal speed", f);
      chk.eq_f32(out.RiseGravity, ts::at<float>(jd, 0x60), "jump rise gravity", f);
      chk.eq_f32(out.FallGravity, ts::at<float>(jd, 0x64), "jump fall gravity", f);
      chk.eq_u32(out.Anim, ts::at<uint32_t>(jd, 0x2c), "jump anim", f);
      chk.eq_u32(out.FlagF4 ? 8u : 0u, ts::at<uint16_t>(jd, 0x94) & 8u, "jump flags +0x94 bit 3", f);
    }
    std::printf("%s: %zu launches\n", dir.c_str(), obst.size());
    if (obst.empty()) continue;
    total += chk.checked;
    failed += chk.failed;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_velocity: no launches in the test set\n");
    return 1;
  }
  return rc;
}
