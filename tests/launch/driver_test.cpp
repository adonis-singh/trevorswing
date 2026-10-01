// Differential test of the point launch driver exits: HeroStateZipToPointLaunchLocal::CheckTransitions 0x13a5ae0
// up to the launch jump block (CheckExits) with the path block flags 0x13aa810 (PathBlocked). Each recorded call
// (pl_check) is replayed from its driver dump; the processor, TM, collision result and component calls come from
// the hooks recorded inside it (launch_driver.spec) and their arguments are checked. Compared: the return value
// and the whole driver at return when an exit decides; the flag bytes the exits write when the launch block runs
// (tests/launch/velocity_test.cpp covers the block). Update also runs on HeroStateZipToWallLocal drivers, whose
// path clear aim offset reads the driver's +0x3b4 vector (pld_update `wall` dump); sessions recorded without
// that dump replay only the ZipToWallLocal Updates that issue no path sweep.
#include <cmath>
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

// Batch B / Update callees inside one recorded call: pld_sphere, pld_flying, pl_window, pl_target, pl_zipvel,
// and per path clear test pm_ent, pld_lpclose, pld_lptan, pi_sweep. The entity matrices are taken from the
// driver dump at return (launch_enter covers 0x13abe50). Without the LedgePath call the target's curve
// transform is given as a non-LedgePath one (the first recordings do not dump its type byte).
struct BatchReplay final : BatchQueries {
  ts::Checker* chk;
  uint64_t frame;
  Mat4 hero;
  std::span<const uint8_t> post;
  std::deque<const ts::Call*> sphere, flying, window, target, vel, ent, lpclose, lptan, sweep;
  ledge::CurveXform path{};
  int nPaths = 0, nLedge = 0, nDepthOfField = 0;

  const char* left() const {
    if (!sphere.empty()) return "dodge sphere";
    if (!flying.empty()) return "0x13a0090";
    if (!window.empty()) return "0x13a0000";
    if (!target.empty()) return "processor target";
    if (!vel.empty()) return "mover velocity";
    if (!ent.empty()) return "entity lookup";
    if (!lpclose.empty() || !lptan.empty()) return "LedgePath call";
    if (!sweep.empty()) return "path sweep";
    return nullptr;
  }
  Mat4 Hero() override { return hero; }
  uint32_t DodgeSphere(const Vec3& at, float) override {
    auto c = pop(sphere, frame, "no dodge sphere call");
    eq_vec(*chk, at, vec(c->pre_dump("at")), "dodge sphere centre", frame);
    return ts::at<uint32_t>(c->post_dump("h"), 0);
  }
  bool ProcFlying() override { return al(pop(flying, frame, "no 0x13a0090 call")); }
  bool Window0() override {
    auto c = pop(window, frame, "no 0x13a0000 call");
    chk->eq_u32(0, uint8_t(c->pre_regs().rdx), "window arg", frame);
    return al(c);
  }
  Mat4 ProcTarget() override {
    auto p = pop(target, frame, "no processor target call")->pre_dump("proc");
    Mat4 m;
    std::memcpy(&m, p.data() + 0x1f4, sizeof m);
    return m;
  }
  Vec3 MoverVelocity() override { return vec(pop(vel, frame, "no mover velocity call")->post_dump("v")); }
  const ledge::CurveXform* TargetPath() override {
    auto e = pop(ent, frame, "no entity lookup");
    if (!e->post_regs().rax) return nullptr;
    path = {};
    const size_t hi = ent.empty() ? SIZE_MAX : pre_ix(*ent.front());
    if (!lpclose.empty() && pre_ix(*lpclose.front()) < hi) {
      auto d = lpclose.front()->pre_dump("path");
      std::memcpy(&path, d.data(), 0x80);
    }
    return &path;
  }
  float PathClosestT(const ledge::CurveXform&, const Vec3& p) override {
    auto c = pop(lpclose, frame, "no 0x29e7250 call");
    eq_vec(*chk, p, vec(c->pre_dump("p")), "LedgePath closest point query", frame);
    nLedge++;
    return ts::at<float>(c->post_dump("d"), 0);
  }
  Vec3 PathTangent(const ledge::CurveXform&, float t) override {
    auto c = pop(lptan, frame, "no 0x310f410 call");
    chk->eq_f32(t, c->pre_regs().xmm_f(2), "LedgePath tangent t", frame);
    return vec(c->post_dump("out"));
  }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
    auto c = pop(sweep, frame, "no path sweep");
    eq_vec(*chk, from, vec(c->pre_dump("from")), "path sweep from", frame);
    eq_vec(*chk, to, vec(c->pre_dump("to")), "path sweep to", frame);
    chk->eq_f32(radius, ts::at<float>(c->pre_dump("rad"), 0), "path sweep radius", frame);
    nPaths++;
    return ts::at<uint32_t>(c->post_dump("h"), 0);
  }
  void EntityMatrices(ZipToPointLaunchLocal& d) override {
    std::memcpy(reinterpret_cast<uint8_t*>(&d) + 0x1dc, post.data() + 0x1dc, 0x2e0 - 0x1dc);
  }
  void DepthOfField(bool, float) override { nDepthOfField++; }
};

// Exit probe callees inside one recorded call: pl_target, sel_result with sel_hitpos, pi_sweep.
struct ProbeReplay final : ProbeQueries {
  ts::Checker* chk;
  uint64_t frame;
  std::deque<const ts::Call*> target, result, hitpos, sweep;
  int nHits = 0;

  Mat4 ProcTarget() override {
    auto p = pop(target, frame, "no processor target call")->pre_dump("proc");
    Mat4 m;
    std::memcpy(&m, p.data() + 0x1f4, sizeof m);
    return m;
  }
  bool HitPos(uint32_t h, Vec3* pos) override {
    auto c = pop(result, frame, "no exit probe result call");
    chk->eq_u32(h, ts::at<uint32_t>(c->pre_dump("h"), 0), "exit probe handle", frame);
    if (!c->post_regs().rax) return false;
    *pos = vec(pop(hitpos, frame, "no hit position call")->post_dump("pos"));
    nHits++;
    return true;
  }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
    auto c = pop(sweep, frame, "no exit probe sweep");
    eq_vec(*chk, from, vec(c->pre_dump("from")), "exit probe sweep from", frame);
    eq_vec(*chk, to, vec(c->pre_dump("to")), "exit probe sweep to", frame);
    chk->eq_f32(radius, ts::at<float>(c->pre_dump("rad"), 0), "exit probe sweep radius", frame);
    return ts::at<uint32_t>(c->post_dump("h"), 0);
  }
};

// Sounds and fade inside one recorded call: pld_flying, pi_msg (hash in rdx). The fade object is not hooked.
struct FxReplay final : DriverFx {
  ts::Checker* chk;
  uint64_t frame;
  std::deque<const ts::Call*> flying, msg;
  int nSounds = 0;

  bool ProcFlying() override { return al(pop(flying, frame, "no 0x13a0090 call")); }
  void Sound(uint32_t hash) override {
    chk->eq_u32(hash, uint32_t(pop(msg, frame, "no sound call")->pre_regs().rdx), "sound hash", frame);
    nSounds++;
  }
  void SoundParam(uint32_t hash, uint32_t) override { Sound(hash); }
  void Fade(uint32_t, float) override {}
};

Mat4 hero_of(const ts::Call& c) {
  Mat4 m{{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}}};
  if (dump_ok(c, 0, "xform")) m = load<Mat4>(c.pre_dump("xform"));
  return m;
}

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

    auto batches = rec.calls("pld_batch"), updates = rec.calls("pld_update"), sphere = rec.calls("pld_sphere");
    auto target = rec.calls("pl_target"), sweep = rec.calls("pi_sweep");
    auto lpclose = rec.calls("pld_lpclose"), lptan = rec.calls("pld_lptan");
    auto replay = [&](const ts::Call& c, BatchReplay& q) {
      q.chk = &chk, q.frame = c.frame, q.hero = hero_of(c), q.post = c.post_dump("drv");
      q.sphere = inside(sphere, c), q.flying = inside(flying, c), q.window = inside(window, c);
      q.target = inside(target, c), q.vel = inside(vel, c), q.ent = inside(ent, c);
      q.lpclose = inside(lpclose, c), q.lptan = inside(lptan, c), q.sweep = inside(sweep, c);
    };
    int nPaths = 0, nLedge = 0, nDepthOfField = 0, nWall = 0, nWallUnreplayable = 0;
    bool wallDump = false;
    for (auto& dd : rec.hook_by_name("pld_update")->dumps) wallDump |= dd.phase == 0 && dd.label == "wall";
    for (auto& c : updates) {
      auto d = load<ZipToPointLaunchLocal>(c.pre_dump("drv"));
      BatchReplay q;
      replay(c, q);
      // HeroStateZipToWallLocal (vtable 0x54650f0) runs Update with its own aim offset over its +0x3b4 vector.
      const uint64_t vt = ts::at<uint64_t>(c.pre_dump("drv"), 0) - base;
      Vec3 wallVec;
      const Vec3* wall = nullptr;
      if (vt == 0x54650f0) {
        nWall++;
        if (!wallDump) {
          if (!q.sweep.empty()) {
            nWallUnreplayable++;
            continue;
          }
          wallVec = {NAN, NAN, NAN};
        } else {
          wallVec = vec(c.pre_dump("wall"));
        }
        wall = &wallVec;
      } else if (vt != 0x5464838) {
        fail(c.frame, "Update on an unknown driver class");
      }
      Update(d, c.pre_regs().xmm_f(1), q, wall);
      compare_words(chk, &d, q.post, sizeof d, "driver after Update", c.frame);
      if (q.left()) fail(c.frame, (std::string("recorded calls left after Update: ") + q.left()).c_str());
      nPaths += q.nPaths, nLedge += q.nLedge;
    }
    for (auto& c : batches) {
      if (c.pre_regs().rdx != 1) fail(c.frame, "batch B with more than one driver");
      auto d = load<ZipToPointLaunchLocal>(c.pre_dump("drv"));
      BatchReplay q;
      replay(c, q);
      BatchB(d, c.pre_regs().xmm_f(2), q);
      compare_words(chk, &d, q.post, sizeof d, "driver after batch B", c.frame);
      if (q.left()) fail(c.frame, (std::string("recorded calls left after batch B: ") + q.left()).c_str());
      nDepthOfField += q.nDepthOfField;
    }
    std::printf("%s: %zu Update (%d path clear sweeps, %d with the LedgePath side; %d on HeroStateZipToWallLocal, "
                "%d of them with path sweeps not replayable: the session has no pld_update wall dump), %zu batch B "
                "(%d depth of field requests)\n", dir.c_str(), updates.size(), nPaths, nLedge, nWall, nWallUnreplayable,
                batches.size(), nDepthOfField);
    auto probes = rec.calls("pld_exitprobe"), hitpos = rec.calls("sel_hitpos");
    int nHits = 0;
    for (auto& c : probes) {
      auto d = load<ZipToPointLaunchLocal>(c.pre_dump("drv"));
      ProbeReplay q;
      q.chk = &chk, q.frame = c.frame;
      q.target = inside(target, c), q.result = inside(result, c), q.hitpos = inside(hitpos, c);
      q.sweep = inside(sweep, c);
      ExitProbe(d, q);
      compare_words(chk, &d, c.post_dump("drv"), sizeof d, "driver after the exit probe", c.frame);
      if (!q.target.empty() || !q.result.empty() || !q.hitpos.empty() || !q.sweep.empty())
        fail(c.frame, "recorded calls left after the exit probe");
      nHits += q.nHits;
    }
    std::printf("%s: %zu exit probes (%d hits read)\n", dir.c_str(), probes.size(), nHits);

    auto flags = rec.calls("pld_flags"), fades = rec.calls("pld_380"), msg = rec.calls("pi_msg");
    int nSounds = 0;
    for (auto& c : flags) {
      auto d = load<ZipToPointLaunchLocal>(c.pre_dump("drv"));
      FxReplay q;
      q.chk = &chk, q.frame = c.frame, q.flying = inside(flying, c), q.msg = inside(msg, c);
      UpdateSounds(d, q);
      compare_words(chk, &d, c.post_dump("drv"), sizeof d, "driver after the sounds", c.frame);
      if (!q.flying.empty() || !q.msg.empty()) fail(c.frame, "recorded calls left after the sounds");
      nSounds += q.nSounds;
    }
    for (auto& c : fades) {
      auto d = load<ZipToPointLaunchLocal>(c.pre_dump("drv"));
      FxReplay q;
      q.chk = &chk, q.frame = c.frame;
      UpdateFade(d, c.pre_regs().xmm_f(1), q);
      compare_words(chk, &d, c.post_dump("drv"), sizeof d, "driver after the fade", c.frame);
    }
    std::printf("%s: %zu sound updates (%d sounds), %zu fade updates\n", dir.c_str(), flags.size(), nSounds,
                fades.size());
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
