// Differential test of the point launch processor phases (port/launch/proc.cpp): play rate vf33 0x139c5c0,
// intro exit 0x13a1af0, arrival 0x139d2b0 / 0x139d570, StartFlying 0x13a12f0. Each recorded call is replayed
// from the processor (0x540 bytes) and hero matrix at entry; graph and engine calls are answered from the
// hooks at their call sites in call order, and the processor is compared byte for byte after the call.
// ZipSpeedSetup 0x139f910 and the warp init 0x32d1340 inside these calls are applied from their own post
// dumps after checking the processor they receive. Inputs taken from the result (not checked): the mover
// velocity of 0x13a1af0 (post IntroVel) and the fly clip duration of StartFlying (post ZipTime).
// Hold 0x13a4630: replayed from the processor and hero matrix; the tracker ledge point comes from the 0xfaa060
// hook inside it. Checked: the facing request (0x28c8f30 forward and request bytes +0..+0x1a), the mover up
// (0x3509be0), the mover set (0x3514690 velocity and basis) and that the processor is unchanged.
// Align 0x13a3e40: replayed from the processor, hero matrix, T, basis and window, LayerTime and the layer root
// rotation 0x28ccad0 from hooks inside it, the graph root pose (graph +0x5b4) at entry; checked as Hold.
// IntroFly 0x13a2330: probes and TimeInState replayed; checks the processor after it and the Move arguments.
// FollowRoot 0x13a4310: graph root velocity at entry, facing request result replayed; checks the request and
// the MoverStandard_Move 0x35145b0 arguments.
// vf32 0x139c090: replayed with all of the above answered from the hooks inside it; the sub-motion effects are
// checked against the calls inside the sub-motion, the processor after vf32 byte for byte (TargetSlow taken
// from the result when the flight runs).
// vf34 0x139c7c0: replayed with the phase handlers above inside it; checks the processor after it.
// Play rate also runs on HeroStateZipToWall's processor (derived, same vf33) from the generic batch step
// 0x13a2210 (return 0x13a226c); sessions recorded before 0x13a226c joined pr_setrate's callers check only
// its processor bytes, not the SetRate arguments.
#include "proc_replay.h"

#include <algorithm>
#include <fstream>
#include <sstream>

// The `callers lo-hi ...` ranges of `hook <name>` in the session's spec.spec; empty when the hook has none.
std::vector<std::pair<uint64_t, uint64_t>> specCallers(const std::string& dir, const std::string& name) {
  std::ifstream f(dir + "/spec.spec");
  if (!f) fail(0, "no spec.spec in the session");
  std::vector<std::pair<uint64_t, uint64_t>> r;
  std::string line;
  bool in = false;
  while (std::getline(f, line)) {
    std::istringstream s(line);
    std::string w;
    s >> w;
    if (w == "hook") {
      std::string n;
      s >> n;
      in = n == name;
    } else if (in && w == "callers") {
      for (std::string range; s >> range;) {
        const size_t dash = range.find('-');
        r.emplace_back(std::stoull(range.substr(0, dash), nullptr, 16), std::stoull(range.substr(dash + 1), nullptr, 16));
      }
    }
  }
  return r;
}

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("pr_rate")) {
      std::printf("%s: no processor phase hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_proc " + dir};
    auto ldur = rec.calls("pr_ldur"), ttt = rec.calls("pr_ttt"), setrate = rec.calls("pr_setrate");
    auto setup = rec.calls("pr_setup"), request = rec.calls("pr_request"), iflag = rec.calls("pr_iflag");
    auto attach = rec.calls("pr_attach"), height = rec.calls("pr_height"), hash = rec.calls("pr_hash");
    auto warp = rec.calls("pr_warp"), comp = rec.calls("pb_comp"), comp2 = rec.calls("pb_comp2");
    const auto rateSites = specCallers(dir, "pr_setrate");
    // The clip setup 0x139ed80 tail-jumps to PlayRate, whose `ret` is then the harness stub ts_exit; the
    // filter uses 0x139ed80's own return address, the single caller range of pe_clips.
    const auto clips = rec.calls("pe_clips");
    const auto clipSites = specCallers(dir, "pe_clips");
    size_t n[5] = {}, nSetup = 0, nRateUnrecorded = 0;
    const char* names[5] = {"pr_rate", "pr_intro", "pr_plant", "pr_window", "pr_fly"};
    for (int kind = 0; kind < 5; kind++) {
      for (auto& c : rec.calls(names[kind])) {
        ZipToPointLaunch p = load(c.pre_dump("proc"), c.frame);
        const ZipToPointLaunch want = load(c.post_dump("proc"), c.frame);
        Replay q;
        q.frame = c.frame, q.chk = &chk, q.p = &p, q.want = &want;
        q.ldur.v = inside(ldur, c), q.ttt.v = inside(ttt, c), q.setup.v = inside(setup, c);
        q.request.v = inside(request, c), q.iflag.v = inside(iflag, c), q.attach.v = inside(attach, c);
        q.height.v = inside(height, c), q.hash.v = inside(hash, c), q.warp.v = inside(warp, c);
        q.setrate.v = inside(setrate, c);
        nSetup += q.setup.v.size();
        switch (kind) {
          case 0: {
            uint64_t site = ts::at<uint64_t>(c.pre_dump("ret"), 0) - rec.image_base;
            if (std::any_of(clips.begin(), clips.end(), [&](const ts::Call& o) {
                  return o.pre->tid == c.pre->tid && pre_ix(c) > pre_ix(o) && pre_ix(c) < post_ix(o);
                })) {
              if (clipSites.size() != 1) fail(c.frame, "play rate inside pe_clips without one pe_clips caller range");
              site = clipSites[0].first;
            }
            q.rateUnrecorded = !rateSites.empty() && std::none_of(rateSites.begin(), rateSites.end(), [&](auto& r) {
              return site >= r.first && site < r.second;
            });
            PlayRate(p, q, q);
            nRateUnrecorded += q.nRateUnrecorded;
            break;
          }
          case 1:
            q.trk = &raw(c, 0, "trk");
            q.mover = c.pre_dump("mover");
            q.instance = !q.iflag.v.empty();
            IntroNext(p, heroAt(c), q, q);
            break;
          case 2:
            ArrivePlanted(p, heroAt(c), q, q);
            break;
          case 3:
            ArriveWindow(p, q, q);
            break;
          case 4:
            q.instance = !q.warp.v.empty();
            q.kind.v = kindCalls(comp, comp2, c, rec.image_base);
            StartFlying(p, heroAt(c), q, q);
            break;
        }
        if (!q.done()) fail(c.frame, (std::string(names[kind]) + ": recorded calls left over: " + q.left()).c_str());
        const uint8_t* got = reinterpret_cast<const uint8_t*>(&p);
        const uint8_t* w = reinterpret_cast<const uint8_t*>(&want);
        for (size_t o = 0; o < sizeof p; o++) {
          char what[48];
          std::snprintf(what, sizeof what, "%s: processor +0x%zx", names[kind], o);
          chk.eq_u32(got[o], w[o], what, c.frame);
        }
        n[kind]++;
      }
    }
    size_t nHold = 0, nFace = 0, nTrk = 0, nAlign = 0, nIfly = 0, nRoot = 0, nMotion = 0, nChange = 0;
    size_t nMotionMissing = 0;
    if (rec.hook_by_name("pr_hold")) {
      auto face = rec.calls("pr_face"), up = rec.calls("pr_up"), mset = rec.calls("pr_mset"), tpt = rec.calls("pr_tpt");
      for (auto& c : rec.calls("pr_hold")) {
        const ZipToPointLaunch p = load(c.pre_dump("proc"), c.frame);
        Replay q;
        q.frame = c.frame, q.chk = &chk, q.tpt.v = inside(tpt, c), q.face.v = inside(face, c);
        nTrk += q.tpt.v.size();
        HoldStep h = Hold(p, heroAt(c), q);
        if (!q.done()) fail(c.frame, "hold calls left over");
        checkHoldCalls(chk, h, c, up, mset, "hold");
        nFace += q.nFace;
        checkProc(chk, p, c.post_dump("proc"), "hold processor", c.frame);
        nHold++;
      }
      if (rec.hook_by_name("pr_motion")) {
      auto ltime = rec.calls("pr_ltime"), lroot = rec.calls("pr_lroot");
      for (auto& c : rec.calls("pr_align")) {
        const ZipToPointLaunch p = load(c.pre_dump("proc"), c.frame);
        Replay q;
        q.frame = c.frame, q.chk = &chk, q.align = &c, q.ltime.v = inside(ltime, c), q.lroot.v = inside(lroot, c);
        Mat4 T;
        Mat3 basis;
        std::memcpy(&T, c.pre_dump("t").data(), sizeof T);
        std::memcpy(&basis, c.pre_dump("basis").data(), sizeof basis);
        auto stk = c.pre_dump("stk");
        HoldStep h = Align(heroAt(c), T, basis, ts::at<float>(stk, 0x28), ts::at<float>(stk, 0x30), q, q);
        if (!q.done()) fail(c.frame, "align calls left over");
        checkHoldCalls(chk, h, c, up, mset, "align");
        checkProc(chk, p, c.post_dump("proc"), "align processor", c.frame);
        nAlign++;
      }
      auto tis = rec.calls("pr_tis"), pready = rec.calls("sel_ready"), pres = rec.calls("sel_result");
      auto moves = rec.calls("hero_state_move");
      for (auto& c : rec.calls("pr_ifly")) {
        ZipToPointLaunch p = load(c.pre_dump("proc"), c.frame);
        Replay q;
        q.frame = c.frame, q.chk = &chk, q.tis.v = inside(tis, c), q.pready.v = inside(pready, c);
        q.pres.v = inside(pres, c);
        FlightStep s = IntroFly(p, heroAt(c), c.pre_regs().xmm_f(1), q);
        if (!q.done()) fail(c.frame, "intro fly calls left over");
        auto mv = inside(moves, c);
        if (mv.size() != 1) fail(c.frame, "intro fly without one Move");
        checkMove(chk, s, *mv[0], "intro fly");
        checkProc(chk, p, c.post_dump("proc"), "intro fly processor", c.frame);
        nIfly++;
      }
      auto mmove = rec.calls("pr_mmove");
      for (auto& c : rec.calls("pr_froot")) {
        const ZipToPointLaunch p = load(c.pre_dump("proc"), c.frame);
        Replay q;
        q.frame = c.frame, q.chk = &chk, q.froot = &c, q.face.v = inside(face, c);
        RootStep s = FollowRoot(p, heroAt(c), c.pre_regs().r8 & 0xff, q);
        if (!q.done()) fail(c.frame, "follow root calls left over");
        auto mv = inside(mmove, c);
        if (mv.size() != 1) fail(c.frame, "follow root without one Move");
        checkMoverMove(chk, s, *mv[0], "follow root");
        nRoot++;
      }
      auto holds = rec.calls("pr_hold"), aligns = rec.calls("pr_align"), froots = rec.calls("pr_froot");
      auto flights = rec.calls("pl_flight"), tscale = rec.calls("pr_tscale"), tip = rec.calls("pr_tip");
      auto wupd = rec.calls("wp_upd"), went = rec.calls("wp_ent"), wroot = rec.calls("wp_root");
      for (auto& c : rec.calls("pr_motion")) {
        ZipToPointLaunch p = load(c.pre_dump("proc"), c.frame);
        const ZipToPointLaunch want = load(c.post_dump("proc"), c.frame);
        Replay q;
        q.frame = c.frame, q.chk = &chk, q.hero = heroAt(c), q.upAll = &up, q.msetAll = &mset;
        auto h = inside(holds, c), a = inside(aligns, c), r = inside(froots, c);
        q.hold.v = h.empty() ? a : h;
        if (!h.empty() && !a.empty()) fail(c.frame, "hold and align in one motion");
        q.align = a.empty() ? nullptr : a[0];
        q.froot = r.empty() ? nullptr : r[0];
        // Fly13a29a0 reads graph+54c directly and does not call FollowRoot13a4310.
        q.motionRootVelocity = optionalRaw(c, 0, "gvel");
        q.face.v = inside(face, c);
        q.tpt.v = inside(tpt, c), q.ltime.v = inside(ltime, c), q.lroot.v = inside(lroot, c);
        q.tis.v = inside(tis, c), q.pready.v = inside(pready, c), q.pres.v = inside(pres, c);
        q.hmove.v = inside(moves, c), q.mmove.v = inside(mmove, c);
        if (p.F500) q.tscale.v = inside(tscale, c);
        if (!inside(flights, c).empty()) p.TargetSlow = want.TargetSlow;
        q.tip.v = inside(tip, c);
        auto upd = inside(wupd, c);
        if (upd.size() > 1) fail(c.frame, "more than one warp update in a motion");
        if (upd.size() == 1) {
          auto en = inside(went, *upd[0]);
          q.warpSet = true, q.warpq.frame = c.frame, q.warpq.chk = &chk, q.warpq.root = inside(wroot, *upd[0]);
          q.warpq.alive = en.size() == 1;
          if (q.warpq.alive) q.warpq.hero = &raw(*en[0], 0, "hero"), q.warpq.instance = en[0]->post_regs().rax != 0;
        }
        try {
          PhaseMotion(p, q.hero, c.pre_regs().xmm_f(1), q, q);
        } catch (const MissingLaunchInput& missing) {
          chk.eq_u32(0, 1, missing.detail, c.frame);
          ++nMotionMissing;
          continue;
        }
        if (!q.done()) fail(c.frame, (std::string("motion calls left over: ") + q.left()).c_str());
        checkProc(chk, p, c.post_dump("proc"), "motion processor", c.frame);
        nMotion++;
      }
      auto intros = rec.calls("pr_intro"), ghash = rec.calls("pr_ghash"), wclip = rec.calls("pr_wclip");
      auto wrange = rec.calls("pr_wrange");
      auto fdone = rec.calls("pr_fdone");
      for (auto& c : rec.calls("pr_change")) {
        ZipToPointLaunch p = load(c.pre_dump("proc"), c.frame);
        const ZipToPointLaunch want = load(c.post_dump("proc"), c.frame);
        Replay q;
        q.frame = c.frame, q.chk = &chk, q.p = &p, q.want = &want, q.change = &c, q.wrangeAll = &wrange;
        q.ttt.v = inside(ttt, c), q.setup.v = inside(setup, c), q.request.v = inside(request, c);
        q.iflag.v = inside(iflag, c), q.attach.v = inside(attach, c), q.height.v = inside(height, c);
        q.hash.v = inside(hash, c), q.warp.v = inside(warp, c), q.setrate.v = inside(setrate, c);
        q.ltime.v = inside(ltime, c), q.ghash.v = inside(ghash, c), q.wclip.v = inside(wclip, c);
        q.fdone.v = inside(fdone, c);
        auto in = inside(intros, c);
        if (!in.empty()) q.trk = &raw(*in[0], 0, "trk"), q.mover = in[0]->pre_dump("mover");
        q.instance = !q.iflag.v.empty() || !q.warp.v.empty();
        q.kind.v = kindCalls(comp, comp2, c, rec.image_base);
        PhaseChange(p, heroAt(c), q, q);
        if (!q.done()) fail(c.frame, "phase change calls left over");
        checkProc(chk, p, c.post_dump("proc"), "phase change processor", c.frame);
        nChange++;
      }
      }
    }
    std::printf("%s: %zu play rate (%zu SetRate not in the spec's pr_setrate callers, unchecked), %zu intro exit, "
                "%zu planted, %zu window, %zu start flying calls; %zu speed setups; "
                "%zu holds (%zu facing, %zu tracker), %zu aligns, %zu intro fly, %zu follow root; %zu motions, "
                "%zu motions missing inputs, %zu phase changes\n",
                dir.c_str(), n[0], nRateUnrecorded, n[1], n[2], n[3], n[4], nSetup, nHold, nFace, nTrk, nAlign, nIfly,
                nRoot, nMotion, nMotionMissing, nChange);
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_proc: no processor phase calls in the test set\n");
    return 1;
  }
  return rc;
}
