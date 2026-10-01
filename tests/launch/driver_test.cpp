// Differential test of the point launch driver exits: HeroStateZipToPointLaunchLocal::CheckTransitions 0x13a5ae0
// up to the launch jump block (CheckExits) with the path block flags 0x13aa810 (PathBlocked). Each recorded call
// (pl_check) is replayed from its driver dump; the processor, TM, collision result and component calls come from
// the hooks recorded inside it (launch_driver.spec) and their arguments are checked. Compared: the return value
// and the whole driver at return when an exit decides; the flag bytes the exits write when the launch block runs
// (tests/launch/velocity_test.cpp covers the block).
#include <cstdio>

#include "issue_replay.h"
#include "msm2/launch_driver.h"

using namespace issue_replay;

namespace {

constexpr uint64_t kScaledAnimToLedge = 0xb238de0, kScaledAnimToGround = 0xb248ab0, kVaultDismount = 0xb24ba40;

uint8_t al(const ts::Call* c) { return uint8_t(c->post_regs().rax); }

std::deque<const ts::Call*> at_ret(std::deque<const ts::Call*> q, uint64_t base, uint64_t ret) {
  std::deque<const ts::Call*> r;
  for (auto c : q)
    if (ret_rva(*c, base) == ret) r.push_back(c);
  return r;
}

struct ExitReplay final : ExitQueries {
  ts::Checker* chk;
  uint64_t frame, base;
  const ZipToPointLaunchLocal* d;
  std::deque<const ts::Call*> done, e890, ffe0, ffc0, fd0, a0, flying, window, tm86e0, anim, tm478, tmb0, tm170,
      tme0, tm6d8, ent, dodge, path, frac, vel, p0500, custom, cplact, cplhs, landing, lpcomp, request;

  bool empty() const {
    for (auto* q : {&done, &e890, &ffe0, &ffc0, &fd0, &a0, &flying, &window, &tm86e0, &anim, &tm478, &tmb0, &tm170,
                    &tme0, &tm6d8, &ent, &dodge, &path, &frac, &vel, &p0500, &custom, &cplact, &cplhs, &landing,
                    &lpcomp, &request})
      if (!q->empty()) return false;
    return true;
  }
  const ts::Call* next(std::deque<const ts::Call*>& q, const char* what) { return pop(q, frame, what); }

  bool ProcDone() override { return al(next(done, "no 0x139ffd0 call")); }
  bool ProcE890() override { return al(next(e890, "no 0x139e890 call")); }
  uint8_t ProcFfe0() override { return al(next(ffe0, "no 0x139ffe0 call")); }
  bool TmToTarget(uint8_t arg) override {
    next(ent, "no entity lookup");
    auto c = next(tm478, "no TM +0x478 call");
    chk->eq_u32(arg, uint8_t(c->pre_regs().r8), "TM +0x478 arg", frame);
    return al(c);
  }
  bool TmFall(const Vec3& v) override {
    auto c = next(tmb0, "no TM +0xb0 call");
    eq_vec(*chk, v, vec(c->pre_dump("v")), "TM +0xb0 velocity", frame);
    return al(c);
  }
  bool DodgeResult() override {
    auto c = next(dodge, "no dodge result call");
    chk->eq_u32(ts::at<uint32_t>(c->pre_dump("h"), 0), *reinterpret_cast<const uint32_t*>(
                                                         reinterpret_cast<const uint8_t*>(d) + 0x1c4),
                "dodge handle", frame);
    return c->post_regs().rax != 0;
  }
  bool PathResult(int i) override {
    auto c = next(path, "no path result call");
    chk->eq_u32(ts::at<uint32_t>(c->pre_dump("h"), 0),
                *reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(d) + 0x1c8 + 4 * i),
                "path handle", frame);
    return c->post_regs().rax != 0;
  }
  float PathFrac0() override { return next(frac, "no 0x2bf1a80 call")->post_regs().xmm_f(0); }
  bool ProcFlying() override { return al(next(flying, "no 0x13a0090 call")); }
  float ProcA0() override { return next(a0, "no processor vf20 call")->post_regs().xmm_f(0); }
  bool Window(int k) override {
    auto c = next(window, "no 0x13a0000 call");
    chk->eq_u32(uint32_t(k), uint8_t(c->pre_regs().rdx), "window arg", frame);
    return al(c);
  }
  bool Tm86e0() override { return al(next(tm86e0, "no 0x11386e0 call")); }
  bool PlantedAnim() override { return al(next(anim, "no 0x11a0420 call")); }
  bool Proc0fd0() override { return al(next(fd0, "no 0x13a0fd0 call")); }
  bool Tm170(float t) override {
    auto c = next(tm170, "no TM +0x170 call");
    chk->eq_f32(t, c->pre_regs().xmm_f(1), "TM +0x170 time", frame);
    return al(c);
  }
  bool TmJump(uint32_t flag) override {
    auto c = next(tme0, "no TM +0xe0 call");
    chk->eq_u32(flag, ts::at<uint32_t>(c->pre_dump("flag"), 0), "TM +0xe0 flag", frame);
    return al(c);
  }
  uint8_t ProcFfc0() override { return al(next(ffc0, "no 0x139ffc0 call")); }
  bool TmLedgePerch(uint32_t mode, float dist) override {
    auto e = next(ent, "no entity lookup");
    auto c = next(tm6d8, "no TM +0x6d8 call");
    eq_u64(*chk, c->pre_regs().rdx, e->post_regs().rax, "TM +0x6d8 entity", frame);
    chk->eq_u32(mode, ts::at<uint32_t>(c->pre_dump("mode"), 0), "TM +0x6d8 mode", frame);
    chk->eq_f32(dist, c->pre_regs().xmm_f(2), "TM +0x6d8 distance", frame);
    return al(c);
  }
  bool TargetActive() override {
    auto c = next(ent, "no entity lookup");
    return c->post_regs().rax != 0 && (ts::at<uint8_t>(c->post_dump("act"), 0) & 1);
  }
  void TrackerFallMode0() override {}
  Vec3 MoverVelocity() override { return vec(next(vel, "no mover velocity call")->post_dump("v")); }
  bool Proc0500() override { return al(next(p0500, "no 0x13a0500 call")); }
  bool CustomLive() override { return next(custom, "no +0x1b8 resolve")->post_regs().rax != 0; }
  bool CustomActive() override { return al(next(cplact, "no 0xf98540 call")); }
  bool CustomHandspring() override { return al(next(cplhs, "no 0xf98530 call")); }
  bool LandingLive() override { return next(landing, "no +0x2e0 resolve")->post_regs().rax != 0; }
  bool LandingLedgePath() override { return next(lpcomp, "no LedgePath lookup")->post_regs().rax != 0; }
  bool requestState(uint64_t cls) {
    auto c = next(request, "no transition request");
    chk->eq_u32(uint32_t(c->pre_regs().rdx - base), uint32_t(cls), "requested state", frame);
    return al(c);
  }
  bool ToLedge(uint32_t anim) override {
    chk->eq_u32(anim, ts::at<uint32_t>(request.empty() ? std::span<const uint8_t>{} : request.front()->pre_dump("data"),
                                       0x54),
                "ScaledAnimToLedge anim", frame);
    return requestState(kScaledAnimToLedge);
  }
  bool ToGround() override { return requestState(kScaledAnimToGround); }
  bool ToVault() override { return requestState(kVaultDismount); }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("pld_0500")) {
      std::printf("%s: no launch driver hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_driver " + dir};
    const uint64_t base = rec.image_base;
    auto checks = rec.calls("pl_check");
    auto done = rec.calls("pld_done"), e890 = rec.calls("pld_e890"), ffe0 = rec.calls("pld_ffe0");
    auto ffc0 = rec.calls("pld_ffc0"), fd0 = rec.calls("pld_0fd0"), a0 = rec.calls("pld_pa0");
    auto flying = rec.calls("pld_flying"), window = rec.calls("pl_window"), tm86e0 = rec.calls("pld_tm86e0");
    auto anim = rec.calls("pld_anim"), tm478 = rec.calls("pld_tm478"), tmb0 = rec.calls("pld_tmb0");
    auto tm170 = rec.calls("pld_tm170"), tme0 = rec.calls("pld_tme0"), tm6d8 = rec.calls("pld_tm6d8");
    auto ent = rec.calls("pm_ent"), result = rec.calls("sel_result"), blocked = rec.calls("pld_blocked");
    auto frac = rec.calls("pld_frac"), vel = rec.calls("pl_zipvel"), p0500 = rec.calls("pld_0500");
    auto res = rec.calls("pld_res"), cplact = rec.calls("cpl_f98540"), cplhs = rec.calls("cpl_f98530");
    auto resolve = rec.calls("pld_resolve"), comp = rec.calls("pb_comp"), comp2 = rec.calls("pb_comp2");
    auto request = rec.calls("hero_request_transition");
    int count[3] = {}, nBlocked = 0;
    for (auto& c : checks) {
      const uint64_t f = c.frame;
      auto d = load<ZipToPointLaunchLocal>(c.pre_dump("drv"));
      ExitReplay q;
      q.chk = &chk, q.frame = f, q.base = base, q.d = &d;
      q.done = inside(done, c), q.e890 = inside(e890, c), q.ffe0 = inside(ffe0, c), q.ffc0 = inside(ffc0, c);
      q.fd0 = inside(fd0, c), q.a0 = inside(a0, c), q.flying = inside(flying, c), q.window = inside(window, c);
      q.tm86e0 = inside(tm86e0, c), q.anim = inside(anim, c), q.tm478 = inside(tm478, c), q.tmb0 = inside(tmb0, c);
      q.tm170 = inside(tm170, c), q.tme0 = inside(tme0, c), q.tm6d8 = inside(tm6d8, c), q.ent = inside(ent, c);
      q.frac = inside(frac, c), q.vel = inside(vel, c), q.p0500 = inside(p0500, c);
      q.custom = at_ret(inside(res, c), base, 0x13a5f9c), q.cplact = at_ret(inside(cplact, c), base, 0x13a5fbf);
      q.cplhs = at_ret(inside(cplhs, c), base, 0x13a6089);
      q.landing = merged(at_ret(inside(resolve, c), base, 0x13a5fe5), at_ret(inside(resolve, c), base, 0x13a6099));
      q.lpcomp = merged(at_ret(inside(comp, c), base, 0x13a6007), at_ret(inside(comp2, c), base, 0x13a6012));
      for (auto r : inside(request, c)) {
        uint64_t cls = r->pre_regs().rdx - base;
        if (cls == kScaledAnimToLedge || cls == kScaledAnimToGround || cls == kVaultDismount) q.request.push_back(r);
      }
      auto blk = inside(blocked, c);
      for (auto r : inside(result, c)) {
        bool inBlocked = false;
        for (auto b : blk) inBlocked |= pre_ix(*r) > pre_ix(*b) && pre_ix(*r) < post_ix(*b);
        (inBlocked ? q.path : q.dodge).push_back(r);
      }
      nBlocked += !blk.empty();
      Exit e = CheckExits(d, q);
      count[int(e)]++;
      auto post = c.post_dump("drv");
      if (e == Exit::Launch) {
        auto pd = load<ZipToPointLaunchLocal>(post);
        chk.eq_u32(d.Flags3a5 & 5, pd.Flags3a5 & 5, "+0x3a5 bits 0/2", f);
        chk.eq_u32(d.Flags3a6, pd.Flags3a6, "+0x3a6", f);
        chk.eq_u32(d.Flags3a8, pd.Flags3a8, "+0x3a8", f);
        continue;
      }
      chk.eq_u32(e == Exit::Taken, al(&c), "return", f);
      compare_words(chk, &d, post, sizeof d, "driver", f);
      if (!q.empty()) fail(f, "recorded calls left after the exits");
    }
    std::printf("%s: %zu CheckTransitions (%d stay, %d exit, %d launch block), %d with the path block flags\n",
                dir.c_str(), checks.size(), count[0], count[1], count[2], nBlocked);
    if (checks.empty()) continue;
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_driver: no point launch driver frames in the test set\n");
    return 1;
  }
  return rc;
}
