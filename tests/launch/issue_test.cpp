// Differential test of the HeroPerchTargeting sweep issue 0x10c0f70 and the target change update 0x10c5520.
// Each recorded issue call is replayed from the targeting state and view at entry; its world queries come
// from their hooks inside the call (same thread, in order), and every collision request it makes is compared
// (endpoints, radius) with the recorded one. The whole 0xfc0-byte targeting state is compared at return.
// The sweep origin 0x1457040, aim sample 0x10bf850, lift 0x10c1e40 and closest point 0x30d4560 are also
// checked call by call.
#include <cstdio>

#include "issue_replay.h"
#include "msm2/ledge.h"

using namespace issue_replay;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("pi_issue")) {
      std::printf("%s: no issue hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_issue " + dir};
    uint64_t base = rec.image_base;

    auto issues = rec.calls("pi_issue");
    auto comp = rec.calls("pb_comp"), comp2 = rec.calls("pb_comp2"), cplign = rec.calls("pi_cplign");
    auto ign = rec.calls("pi_ign"), unign = rec.calls("pi_unign"), cplact = rec.calls("pi_cplact");
    auto cplent = rec.calls("pi_cplent"), sweep = rec.calls("pi_sweep"), ray = rec.calls("pi_ray");
    int nRecs = 0, nSweeps = 0, nRays = 0, nCpl = 0;
    for (auto& c : issues) {
      uint64_t f = c.frame;
      uint64_t tAddr = c.pre_regs().rcx;
      auto t = load<PerchTargeting>(c.pre_dump("t"));
      auto view = load<TargetingView>(c.pre_dump("view"));
      Vec3 origin = vec(c.pre_dump("origin"));
      uint32_t frame = ts::at<uint32_t>(c.pre_dump("frame"), 0);
      PerchRecord* ranked[10];
      std::memcpy(ranked, t.Ranked, sizeof ranked);
      uint32_t n = t.Count < 8 ? t.Count : 8;
      for (uint32_t k = 0; k < n; k++) {
        uint64_t off = (uint64_t)t.Ranked[k] - tAddr - offsetof(PerchTargeting, Records);
        if (off >= sizeof t.Records || off % sizeof(PerchRecord)) fail(f, "ranked pointer outside the records");
        t.Ranked[k] = &t.Records[off / sizeof(PerchRecord)];
        nRecs += t.Ranked[k]->Selected != 0;
      }
      IssueReplay q;
      q.chk = &chk, q.frame = f, q.base = base;
      q.comp = merged(inside(comp, c), inside(comp2, c));
      q.cplign = inside(cplign, c), q.ign = inside(ign, c), q.unign = inside(unign, c);
      q.cplact = inside(cplact, c), q.cplent = inside(cplent, c), q.sweep = inside(sweep, c), q.ray = inside(ray, c);
      IssueSweeps(t, view, origin, frame, q);
      if (!q.empty()) fail(f, "recorded issue calls left over");
      nSweeps += q.nSweeps, nRays += q.nRays, nCpl += q.nCpl;
      std::memcpy(t.Ranked, ranked, sizeof ranked);
      compare_words(chk, &t, c.post_dump("t"), sizeof t, "targeting", f);
    }
    std::printf("%s: %zu issue calls, %d records issued, %d sweeps, %d rays, %d custom launch sweeps\n", dir.c_str(),
                issues.size(), nRecs, nSweeps, nRays, nCpl);

    int nHelp = 0;
    for (auto& c : rec.calls("pi_origin")) {
      auto v = load<TargetingView>(c.pre_dump("view"));
      eq_vec(chk, SweepOrigin(v, c.pre_regs().xmm_f(2)), vec(c.post_dump("out")), "sweep origin", c.frame);
      nHelp++;
    }
    // The launch driver (caller 0x13aa066) shares the hook with its own c argument; only the issue's calls use 0.6.
    auto aims = rec.calls("pi_aim");
    for (auto& i : issues)
      for (const ts::Call* c : inside(aims, i)) {
        Vec3 got = AimSample(vec(c->pre_dump("o")), vec(c->pre_dump("p")), c->pre_regs().xmm_f(3), 0.6f);
        eq_vec(chk, got, vec(c->post_dump("out")), "aim sample", c->frame);
        nHelp++;
      }
    for (auto& c : rec.calls("pi_lift")) {
      Vec3 got = LiftSample(vec(c.pre_dump("o")), vec(c.pre_dump("p")), vec(c.pre_dump("n")), vec(c.pre_dump("v")));
      eq_vec(chk, got, vec(c.post_dump("out")), "lift sample", c.frame);
      nHelp++;
    }
    for (auto& c : rec.calls("pi_closest")) {
      float s, sc;
      Vec3 got = ledge::ClosestOnSegment(vec(c.pre_dump("a")), vec(c.pre_dump("b")), vec(c.pre_dump("p")), &s, &sc);
      eq_vec(chk, got, vec(c.post_dump("out")), "closest point", c.frame);
      nHelp++;
    }

    auto changes = rec.calls("pi_change");
    auto msgs = rec.calls("pi_msg");
    std::vector<ts::Call> pays[4] = {rec.calls("pi_pay1"), rec.calls("pi_pay2"), rec.calls("pi_pay3"),
                                     rec.calls("pi_pay4")};
    int nPosts = 0, nChanged = 0;
    for (auto& c : changes) {
      uint64_t f = c.frame;
      auto t = load<PerchTargeting>(c.pre_dump("t"));
      uint32_t lastBefore = t.LastTargetId;
      ChangeReplay q;
      q.chk = &chk, q.frame = f, q.base = base;
      q.msg = inside(msgs, c);
      for (int k = 0; k < 4; k++) q.pay[k] = inside(pays[k], c);
      UpdateTargetChange(t, c.pre_regs().xmm_f(1), q);
      if (!q.empty()) fail(f, "recorded messages left over");
      nPosts += q.nPosts, nChanged += t.LastTargetId != lastBefore;
      compare_words(chk, &t, c.post_dump("t"), sizeof t, "change targeting", f);
    }
    std::printf("%s: %d helper calls, %zu change updates (%d target changes, %d messages)\n", dir.c_str(), nHelp,
                changes.size(), nChanged, nPosts);

    auto setups = rec.calls("pi_setup");
    auto cfg = rec.calls("pi_cfg"), pos = rec.calls("pi_pos"), range = rec.calls("pi_range");
    auto angle = rec.calls("pi_angle"), flag = rec.calls("pi_flag22"), vel = rec.calls("pi_vel");
    auto lockent = rec.calls("pi_lockent"), hunter = rec.calls("pi_hunter");
    int nAlt = 0, nLock = 0;
    for (auto& c : setups) {
      uint64_t f = c.frame;
      auto t = load<PerchTargeting>(c.pre_dump("t"));
      auto view = load<TargetingView>(c.pre_dump("view"));
      SetupReplay q;
      q.chk = &chk, q.frame = f;
      q.cfg = inside(cfg, c), q.pos = inside(pos, c), q.range = inside(range, c), q.angle = inside(angle, c);
      q.flag = inside(flag, c), q.vel = inside(vel, c), q.lockent = inside(lockent, c), q.hunter = inside(hunter, c);
      SetupTargeting(t, view, c.pre_regs().xmm_f(1), q);
      if (!q.empty()) fail(f, "recorded setup calls left over");
      nAlt += t.AltBuilder, nLock += t.Lock;
      compare_words(chk, &t, c.post_dump("t"), sizeof t, "setup targeting", f);
    }
    std::printf("%s: %zu setup calls (%d alternate builder, %d locked)\n", dir.c_str(), setups.size(), nAlt, nLock);
    if (issues.empty() && changes.empty() && setups.empty()) continue;
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_issue: no issue calls in the test set\n");
    return 1;
  }
  return rc;
}
